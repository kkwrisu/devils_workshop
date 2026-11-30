#include "BatteryCharger.h"

#include "Components/StaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "InventoryComponent.h"
#include "ItemData.h"
#include "PlayerBase.h"
#include "Monster/MonsterBase.h"
#include "WorkshopFlickerComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/TargetPoint.h"

ABatteryCharger::ABatteryCharger()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);

	// So responde ao clique do mouse (trace de Visibility)
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	BatteryMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BatteryMesh"));
	BatteryMesh->SetupAttachment(Mesh);
	BatteryMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BatteryMesh->SetVisibility(false);
}

void ABatteryCharger::BeginPlay()
{
	Super::BeginPlay();

	// O mesh pode ficar visivel como guia no editor do Blueprint para posicionar a bateria.
	// Em runtime, ela so aparece quando uma bateria e inserida.
	BatteryMesh->SetVisibility(false);
}

bool ABatteryCharger::CanUseItem_Implementation(const FInventoryItem& Item)
{
	if (State != EChargerState::Empty) return false;
	if (!Item.Data || !Item.Data->HasTag(RequiredItemTag)) return false;

	// Bateria que ja esta carregada nao precisa voltar ao carregador
	if (Item.Flags.Contains(ChargedFlag)) return false;

	return true;
}

bool ABatteryCharger::UseItem_Implementation(const FInventoryItem& Item, AActor* User)
{
	if (State != EChargerState::Empty || !Item.Data) return false;

	StoredItemData = Item.Data;
	ChargeElapsed = 0.0f;
	NextChargingNoiseTime = FMath::Max(ChargingNoiseInterval, 0.1f);
	ChargeInstigator = User;
	EncounterPlayer = Cast<APlayerBase>(User);
	bMonsterSpawnedForCurrentBattery = false;
	State = EChargerState::Charging;

	if (UStaticMesh* Visual = Item.Data->InspectMesh)
	{
		BatteryMesh->SetStaticMesh(Visual);
		BatteryMesh->SetVisibility(true);
	}

	if (InsertSound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this, InsertSound, GetActorLocation(), 1.0f, 1.0f, 0.0f, AudioAttenuation);
	}

	if (ChargingLoopSound)
	{
		LoopAudio = UGameplayStatics::SpawnSoundAttached(
			ChargingLoopSound, GetRootComponent(), NAME_None, FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset, true, 1.0f, 1.0f, 0.0f,
			AudioAttenuation, nullptr, false);
		if (LoopAudio)
		{
			LoopAudio->bAllowSpatialization = true;
			// Loop even when the assigned asset is a one-shot Sound Wave.
			LoopAudio->OnAudioFinishedNative.AddUObject(this, &ABatteryCharger::HandleChargingAudioFinished);

		}
	}

	SetActorTickEnabled(true);
	OnChargeStarted.Broadcast();
	ReportHearingNoise(FName("BatteryCharging"), ChargingNoiseLoudness, ChargingNoiseRange);



	// true = o jogador perde a bateria do inventario (ela fica dentro do carregador)
	return true;
}

void ABatteryCharger::HandlePlayerCorridorChanged(APlayerBase* Player, bool bEnteredCorridor)
{
	if (!Player || Player != EncounterPlayer.Get()) return;

	if (!bEnteredCorridor)
	{
		SetCorridorLightsFlickering(false);
		if (AMonsterBase* Monster = CorridorMonster.Get())
		{
			Monster->Destroy();

		}
		CorridorMonster.Reset();
	}
}

void ABatteryCharger::HandlePlayerCorridorChaseStarted(APlayerBase* Player, AMonsterBase* Monster)
{
	if (!Player || Player != EncounterPlayer.Get() || !IsValid(Monster) || Monster != CorridorMonster.Get()) return;
	if (!Monster->IsCorridorChasing()) return;

	SetCorridorLightsFlickering(true);

}

void ABatteryCharger::SetCorridorLightsFlickering(bool bEnabled)
{
	if (!GetWorld() || CorridorFlickerLightTag.IsNone()) return;

	TArray<AActor*> TaggedLights;
	UGameplayStatics::GetAllActorsWithTag(this, CorridorFlickerLightTag, TaggedLights);
	for (AActor* LightActor : TaggedLights)
	{
		if (!IsValid(LightActor)) continue;
		if (UWorkshopFlickerComponent* Flicker = LightActor->FindComponentByClass<UWorkshopFlickerComponent>())
		{
			if (bEnabled) Flicker->StartFlickerUntilStoppedWithInterval(0.38f, 0.85f);
			else Flicker->StopFlicker();
		}
	}


}

bool ABatteryCharger::IsPursuingPlayer(const APlayerBase* Player) const
{
	const AMonsterBase* Monster = CorridorMonster.Get();
	return Player && EncounterPlayer.Get() == Player && IsValid(Monster) && Monster->IsCorridorChasing();
}

void ABatteryCharger::HandlePlayerExitingThroughDoor(APlayerBase* Player, AActor* DoorActor)
{
	if (!IsValid(Player) || !IsValid(DoorActor)) return;
	const bool bPursuitActive = IsPursuingPlayer(Player);

	if (!bPursuitActive) return;
	if (AMonsterBase* Monster = CorridorMonster.Get())
	{
		// Match the 0.7s door animation so the music fades out as the door shuts.
		Monster->FadeOutCorridorChaseMusic(0.7f);
	}

	AActor* PhysicalDoor = DoorActor;
	if (!DoorActor->GetActorNameOrLabel().Contains(TEXT("porta_corredor"), ESearchCase::IgnoreCase))
	{
		TArray<AActor*> WorldActors;
		UGameplayStatics::GetAllActorsOfClass(this, AActor::StaticClass(), WorldActors);
		for (AActor* Candidate : WorldActors)
		{
			if (IsValid(Candidate)
				&& Candidate->GetActorNameOrLabel().Contains(TEXT("porta_corredor"), ESearchCase::IgnoreCase))
			{
				PhysicalDoor = Candidate;
				break;
			}
		}
	}

	Player->ClosePursuitDoor(PhysicalDoor, PursuitDoorCloseSound, PursuitDoorOpenSound);
}

void ABatteryCharger::SpawnCorridorMonster(APlayerBase* Player)
{
	if (!IsValid(Player) || !Player->IsInCorridor())
	{

		return;
	}
	if (!CorridorMonsterClass)
	{

		return;
	}

	TArray<AActor*> SpawnPoints;
	UGameplayStatics::GetAllActorsWithTag(this, MonsterSpawnPointTag, SpawnPoints);
	if (SpawnPoints.IsEmpty())
	{

		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AMonsterBase* SpawnedMonster = GetWorld()->SpawnActor<AMonsterBase>(
		CorridorMonsterClass, SpawnPoints[0]->GetActorTransform(), SpawnParams);
	if (!SpawnedMonster)
	{

		return;
	}

	CorridorMonster = SpawnedMonster;
	bMonsterSpawnedForCurrentBattery = true;
	EncounterPlayer = Player;
	SpawnedMonster->PrepareCorridorReveal();
	if (MonsterArrivalSound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this, MonsterArrivalSound, SpawnedMonster->GetActorLocation(), 1.0f, 1.0f, 0.0f, AudioAttenuation);
	}
	Player->StartMonsterReveal(SpawnedMonster);

}
void ABatteryCharger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetCorridorLightsFlickering(false);
	if (AMonsterBase* Monster = CorridorMonster.Get())
	{
		Monster->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

void ABatteryCharger::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (State != EChargerState::Charging)
	{
		SetActorTickEnabled(false);
		return;
	}

	ChargeElapsed += DeltaTime;
	if (ChargeElapsed >= NextChargingNoiseTime)
	{
		ReportHearingNoise(FName("BatteryCharging"), ChargingNoiseLoudness, ChargingNoiseRange);
		NextChargingNoiseTime += FMath::Max(ChargingNoiseInterval, 0.1f);
	}

	if (ChargeElapsed >= ChargeDuration)
	{
		FinishCharging();
	}
}

void ABatteryCharger::FinishCharging()
{
	State = EChargerState::Done;
	SetActorTickEnabled(false);

	if (LoopAudio)
	{
		LoopAudio->Stop();
		LoopAudio = nullptr;
	}

	if (ChargeCompleteSound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this, ChargeCompleteSound, GetActorLocation(), 1.0f, 1.0f, 0.0f, AudioAttenuation);
	}
	ReportHearingNoise(FName("BatteryCharged"), ChargeCompleteNoiseLoudness, ChargeCompleteNoiseRange);

	OnChargeCompleted.Broadcast();


}

void ABatteryCharger::HandleChargingAudioFinished(UAudioComponent* FinishedComponent)
{
	// OnAudioFinishedNative also fires when Stop() is called. State changes to Done
	// before FinishCharging stops this component, so that stop will not restart it.
	if (State == EChargerState::Charging && IsValid(LoopAudio) && FinishedComponent == LoopAudio)
	{
		LoopAudio->Play();
	}
}

bool ABatteryCharger::TryCollect(APlayerBase* Player)
{
	if (State != EChargerState::Done || !StoredItemData || !Player || !Player->Inventory) return false;

	const int32 NewId = Player->Inventory->AddItem(StoredItemData);
	if (NewId == INDEX_NONE) return false;

	Player->Inventory->SetItemFlag(NewId, ChargedFlag, true);
	Player->PlayPickupSound(nullptr, GetActorLocation());
	EncounterPlayer = Player;

	StoredItemData = nullptr;
	ChargeInstigator.Reset();
	BatteryMesh->SetVisibility(false);
	State = EChargerState::Empty;
	if (!bMonsterSpawnedForCurrentBattery)
	{
		SpawnCorridorMonster(Player);
	}


	return true;
}

void ABatteryCharger::ReportHearingNoise(FName EventTag, float Loudness, float MaxRange)
{
	if (!GetWorld()) return;

	AActor* InstigatorActor = ChargeInstigator.Get();
	UAISense_Hearing::ReportNoiseEvent(
		this,
		GetActorLocation(),
		Loudness,
		InstigatorActor ? InstigatorActor : this,
		MaxRange,
		EventTag);
}

float ABatteryCharger::GetChargeProgress() const
{
	switch (State)
	{
	case EChargerState::Charging:
		return FMath::Clamp(ChargeElapsed / ChargeDuration, 0.0f, 1.0f);
	case EChargerState::Done:
		return 1.0f;
	default:
		return 0.0f;
	}
}
