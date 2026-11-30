#include "WorkshopEventDirector.h"

#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "PlayerBase.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "WorkshopFlickerComponent.h"

AWorkshopEventDirector::AWorkshopEventDirector()
{
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.15f;
}

void AWorkshopEventDirector::BeginPlay()
{
	Super::BeginPlay();
	GetWorldTimerManager().SetTimer(InitializationTimerHandle, this, &AWorkshopEventDirector::InitializeDirector, 0.2f, false);
}

void AWorkshopEventDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Player)
	{
		Player->OnWorkshopAreaTransitionStarted.RemoveDynamic(this, &AWorkshopEventDirector::HandleWorkshopAreaTransitionStarted);
	}
	Super::EndPlay(EndPlayReason);
}

void AWorkshopEventDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bInitialized)
	{
		UpdateWindowState();
		if (bEnableRandomEvents && IsValid(Player) && Player->CanRunWorkshopAmbientEvents())
		{
			ActiveGameplayElapsed += DeltaSeconds;
			if (ActiveGameplayElapsed >= NextEventAtActiveTime)
			{
				TryRunRandomEvent();
				ScheduleNextEvent(false);
			}
		}
	}
}

void AWorkshopEventDirector::InitializeDirector()
{
	Player = Cast<APlayerBase>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		GetWorldTimerManager().SetTimer(InitializationTimerHandle, this, &AWorkshopEventDirector::InitializeDirector, 0.5f, false);
		return;
	}

	FindLevelReferences();
	DiscoverFlickerComponents();
	Player->OnWorkshopAreaTransitionStarted.AddUniqueDynamic(this, &AWorkshopEventDirector::HandleWorkshopAreaTransitionStarted);
	LastStableArea = Player->CurrentAreaActor;
	bInitialized = true;

	if (WindowHumanoid)
	{
		WindowHumanoid->SetActorEnableCollision(false);
		WindowHumanoid->SetActorHiddenInGame(true);
	}

	if (bEnableRandomEvents)
	{
		ScheduleNextEvent(true);
	}


}

void AWorkshopEventDirector::FindLevelReferences()
{
	if (!WindowArea)
	{
		WindowArea = FindActorWithTag(TEXT("WorkshopWindowPosition"));
		if (!WindowArea) WindowArea = FindActorNamed(TEXT("Pos_Janela"));
	}
	if (!WorkshopStartArea)
	{
		WorkshopStartArea = FindActorWithTag(TEXT("WorkshopStartPosition"));
	}
	if (!WindowHumanoid)
	{
		WindowHumanoid = FindActorWithTag(TEXT("WindowHumanoid"));
	}
	if (!EntranceKnockPoint)
	{
		EntranceKnockPoint = FindActorWithTag(TEXT("WorkshopEntrance"));
	}
}

void AWorkshopEventDirector::DiscoverFlickerComponents()
{
	TArray<AActor*> Actors;
	UGameplayStatics::GetAllActorsOfClass(this, AActor::StaticClass(), Actors);
	for (AActor* Actor : Actors)
	{
		if (!IsValid(Actor)) continue;
		TArray<UWorkshopFlickerComponent*> ActorFlickers;
		Actor->GetComponents<UWorkshopFlickerComponent>(ActorFlickers);
		for (UWorkshopFlickerComponent* Flicker : ActorFlickers)
		{
			if (!IsValid(Flicker)) continue;
			FlickerLights.AddUnique(Flicker);
		}
	}

}

AActor* AWorkshopEventDirector::FindActorWithTag(FName Tag) const
{
	if (Tag.IsNone() || !GetWorld()) return nullptr;
	TArray<AActor*> Actors;
	UGameplayStatics::GetAllActorsWithTag(this, Tag, Actors);
	return Actors.IsEmpty() ? nullptr : Actors[0];
}

AActor* AWorkshopEventDirector::FindActorNamed(const FString& NameFragment) const
{
	if (NameFragment.IsEmpty() || !GetWorld()) return nullptr;
	TArray<AActor*> Actors;
	UGameplayStatics::GetAllActorsOfClass(this, AActor::StaticClass(), Actors);
	for (AActor* Actor : Actors)
	{
		if (IsValid(Actor) && Actor->GetName().Contains(NameFragment, ESearchCase::IgnoreCase))
		{
			return Actor;
		}
	}
	return nullptr;
}

void AWorkshopEventDirector::ScheduleNextEvent(bool bFirstEvent)
{
	if (!bEnableRandomEvents) return;

	const float MinDelay = bFirstEvent ? FirstEventDelayMin : EventIntervalMin;
	const float MaxDelay = bFirstEvent ? FirstEventDelayMax : EventIntervalMax;
	const float Delay = FMath::FRandRange(FMath::Min(MinDelay, MaxDelay), FMath::Max(MinDelay, MaxDelay));
	NextEventAtActiveTime = ActiveGameplayElapsed + Delay;
}

float AWorkshopEventDirector::GetEventRepeatWeightMultiplier(ERandomWorkshopEvent Event) const
{
	int32 PenaltyLevel = 0;
	switch (Event)
	{
	case ERandomWorkshopEvent::AmbientSound:
		PenaltyLevel = AmbientSoundRepeatPenalty;
		break;
	case ERandomWorkshopEvent::EntranceKnock:
		PenaltyLevel = EntranceKnockRepeatPenalty;
		break;
	case ERandomWorkshopEvent::LightFlicker:
		PenaltyLevel = LightFlickerRepeatPenalty;
		break;
	}

	if (PenaltyLevel >= 2)
	{
		return 0.0f;
	}
	return PenaltyLevel == 1 ? FMath::Clamp(RepeatedEventWeightMultiplier, 0.0f, 1.0f) : 1.0f;
}

void AWorkshopEventDirector::RegisterRandomEventOccurrence(ERandomWorkshopEvent Event)
{
	int32* SelectedPenalty = nullptr;
	switch (Event)
	{
	case ERandomWorkshopEvent::AmbientSound:
		SelectedPenalty = &AmbientSoundRepeatPenalty;
		break;
	case ERandomWorkshopEvent::EntranceKnock:
		SelectedPenalty = &EntranceKnockRepeatPenalty;
		break;
	case ERandomWorkshopEvent::LightFlicker:
		SelectedPenalty = &LightFlickerRepeatPenalty;
		break;
	}
	if (!SelectedPenalty) return;

	// A different event restores one penalty step; the selected event gains one,
	// up to level 2 (zero lottery weight).
	if (Event != ERandomWorkshopEvent::AmbientSound)
	{
		AmbientSoundRepeatPenalty = FMath::Max(0, AmbientSoundRepeatPenalty - 1);
	}
	if (Event != ERandomWorkshopEvent::EntranceKnock)
	{
		EntranceKnockRepeatPenalty = FMath::Max(0, EntranceKnockRepeatPenalty - 1);
	}
	if (Event != ERandomWorkshopEvent::LightFlicker)
	{
		LightFlickerRepeatPenalty = FMath::Max(0, LightFlickerRepeatPenalty - 1);
	}
	*SelectedPenalty = FMath::Min(2, *SelectedPenalty + 1);
}

void AWorkshopEventDirector::TryRunRandomEvent()
{
	if (!bEnableRandomEvents)
	{
		return;
	}
	if (!IsValid(Player) || !Player->CanRunWorkshopAmbientEvents()) return;

	// Re-scan at each event roll so late-spawned or newly registered bulb actors are included too.
	DiscoverFlickerComponents();

	TArray<int32> ValidAmbientIndices;
	for (int32 Index = 0; Index < AmbientSounds.Num(); ++Index)
	{
		const FWorkshopAmbientSoundEvent& Entry = AmbientSounds[Index];
		if (Entry.Sound && Entry.SoundPoint && Entry.Weight > 0.0f
			&& !IsPointInPlayerView(Entry.SoundPoint->GetActorLocation(), Entry.SoundPoint))
		{
			ValidAmbientIndices.Add(Index);
		}
	}

	TArray<TObjectPtr<UWorkshopFlickerComponent>> ValidFlickerLights;
	for (UWorkshopFlickerComponent* Flicker : FlickerLights)
	{
		if (IsValid(Flicker) && Flicker->CanBeTriggeredByRandomEvent() && !Flicker->IsFlickering())
		{
			ValidFlickerLights.Add(Flicker);
		}
	}

	TArray<ERandomWorkshopEvent> Options;
	TArray<float> Weights;
	const float EffectiveAmbientWeight = AmbientSoundWeight * GetEventRepeatWeightMultiplier(ERandomWorkshopEvent::AmbientSound);
	const float EffectiveDoorKnockWeight = DoorKnockWeight * GetEventRepeatWeightMultiplier(ERandomWorkshopEvent::EntranceKnock);
	const float EffectiveLightFlickerWeight = LightFlickerWeight * GetEventRepeatWeightMultiplier(ERandomWorkshopEvent::LightFlicker);
	if (!ValidAmbientIndices.IsEmpty() && EffectiveAmbientWeight > 0.0f)
	{
		Options.Add(ERandomWorkshopEvent::AmbientSound);
		Weights.Add(EffectiveAmbientWeight);
	}
	if (EntranceKnockPoint && EntranceKnockSound && EffectiveDoorKnockWeight > 0.0f)
	{
		Options.Add(ERandomWorkshopEvent::EntranceKnock);
		Weights.Add(EffectiveDoorKnockWeight);
	}
	if (!ValidFlickerLights.IsEmpty() && EffectiveLightFlickerWeight > 0.0f)
	{
		Options.Add(ERandomWorkshopEvent::LightFlicker);
		Weights.Add(EffectiveLightFlickerWeight);
	}


	float TotalWeight = 0.0f;
	for (float Weight : Weights) TotalWeight += Weight;
	if (TotalWeight <= 0.0f)
	{

		return;
	}

	float Roll = FMath::FRandRange(0.0f, TotalWeight);
	int32 ChosenIndex = 0;
	for (; ChosenIndex < Weights.Num() - 1; ++ChosenIndex)
	{
		Roll -= Weights[ChosenIndex];
		if (Roll <= 0.0f) break;
	}

	const ERandomWorkshopEvent ChosenEvent = Options[ChosenIndex];
	switch (ChosenEvent)
	{
	case ERandomWorkshopEvent::AmbientSound:
		RunAmbientSoundEvent();
		break;
	case ERandomWorkshopEvent::EntranceKnock:
		RunEntranceKnockEvent();
		break;
	case ERandomWorkshopEvent::LightFlicker:
		RunLightFlickerEvent();
		break;
	default:
		break;
	}
	RegisterRandomEventOccurrence(ChosenEvent);


	ScheduleNextEvent(false);
}

void AWorkshopEventDirector::RunAmbientSoundEvent()
{
	TArray<int32> Candidates;
	float TotalWeight = 0.0f;
	for (int32 Index = 0; Index < AmbientSounds.Num(); ++Index)
	{
		const FWorkshopAmbientSoundEvent& Entry = AmbientSounds[Index];
		if (Entry.Sound && Entry.SoundPoint && Entry.Weight > 0.0f
			&& !IsPointInPlayerView(Entry.SoundPoint->GetActorLocation(), Entry.SoundPoint))
		{
			Candidates.Add(Index);
			TotalWeight += Entry.Weight;
		}
	}
	if (Candidates.IsEmpty() || TotalWeight <= 0.0f) return;

	float Roll = FMath::FRandRange(0.0f, TotalWeight);
	int32 ChosenIndex = Candidates.Last();
	for (int32 CandidateIndex : Candidates)
	{
		Roll -= AmbientSounds[CandidateIndex].Weight;
		if (Roll <= 0.0f)
		{
			ChosenIndex = CandidateIndex;
			break;
		}
	}

	const FWorkshopAmbientSoundEvent& Entry = AmbientSounds[ChosenIndex];
	UGameplayStatics::PlaySoundAtLocation(this, Entry.Sound, Entry.SoundPoint->GetActorLocation(), 1.0f, 1.0f, 0.0f, AmbientSoundAttenuation);

}

void AWorkshopEventDirector::RunEntranceKnockEvent()
{
	if (!EntranceKnockPoint || !EntranceKnockSound) return;
	UGameplayStatics::PlaySoundAtLocation(this, EntranceKnockSound, EntranceKnockPoint->GetActorLocation(), 1.0f, 1.0f, 0.0f, EntranceKnockAttenuation);

}

void AWorkshopEventDirector::RunLightFlickerEvent()
{
	TArray<UWorkshopFlickerComponent*> Candidates;
	for (UWorkshopFlickerComponent* Flicker : FlickerLights)
	{
		if (IsValid(Flicker) && Flicker->CanBeTriggeredByRandomEvent() && !Flicker->IsFlickering())
		{
			Candidates.Add(Flicker);
		}
	}
	if (Candidates.IsEmpty()) return;

	const int32 Count = FMath::RandRange(1, Candidates.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 ChosenIndex = FMath::RandRange(0, Candidates.Num() - 1);
		UWorkshopFlickerComponent* Chosen = Candidates[ChosenIndex];
		Candidates.RemoveAtSwap(ChosenIndex);
		Chosen->StartFlicker(FMath::FRandRange(EventFlickerDurationMin, FMath::Max(EventFlickerDurationMin, EventFlickerDurationMax)));

	}

}

bool AWorkshopEventDirector::IsPointInPlayerView(const FVector& Point, AActor* PointActor) const
{
	if (!IsValid(Player) || !Player->Camera) return false;

	const FVector CameraLocation = Player->Camera->GetComponentLocation();
	const FVector ToPoint = Point - CameraLocation;
	if (FVector::DotProduct(Player->Camera->GetForwardVector(), ToPoint.GetSafeNormal()) <= 0.0f)
	{
		return false;
	}

	APlayerController* PlayerController = Cast<APlayerController>(Player->GetController());
	if (!PlayerController) return false;

	FVector2D ScreenPosition;
	if (!PlayerController->ProjectWorldLocationToScreen(Point, ScreenPosition)) return false;

	int32 ViewportX = 0;
	int32 ViewportY = 0;
	PlayerController->GetViewportSize(ViewportX, ViewportY);
	if (ScreenPosition.X < 0.0f || ScreenPosition.Y < 0.0f
		|| ScreenPosition.X > ViewportX || ScreenPosition.Y > ViewportY)
	{
		return false;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WorkshopEventVisibility), true);
	QueryParams.AddIgnoredActor(Player);
	if (PointActor) QueryParams.AddIgnoredActor(PointActor);
	FHitResult Hit;
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, CameraLocation, Point, ECC_Visibility, QueryParams);
	return !bBlocked;
}

void AWorkshopEventDirector::HandleWorkshopAreaTransitionStarted(AActor* DestinationArea)
{
	if (!IsValid(Player) || Player->IsInCorridor() || !IsValid(DestinationArea)) return;

	const bool bIsWindowDestination = DestinationArea == WindowArea
		|| DestinationArea->GetName().Contains(TEXT("Pos_Janela"), ESearchCase::IgnoreCase);
	if (!bIsWindowDestination) return;

	// Roll and reveal the apparition at transition start; the stable-area poll below
	// only commits the visit and will not perform a second roll for this same arrival.
	bVisitedWindowSinceStart = true;
	if (!bWindowHumanoidPresent && !bWindowAppearanceRolledThisCycle)
	{
		bWindowAppearanceRolledThisCycle = true;
		SetWindowHumanoidPresent(FMath::FRand() <= WindowAppearanceChance);
	}
}

void AWorkshopEventDirector::UpdateWindowState()
{
	if (!IsValid(Player) || Player->IsTransitioning) return;
	AActor* StableArea = Player->CurrentAreaActor;
	if (!IsValid(StableArea) || StableArea == LastStableArea) return;

	LastStableArea = StableArea;
	if (StableArea == WindowArea || StableArea->GetName().Contains(TEXT("Pos_Janela"), ESearchCase::IgnoreCase))
	{
		bVisitedWindowSinceStart = true;
		if (!bWindowHumanoidPresent && !bWindowAppearanceRolledThisCycle)
		{
			bWindowAppearanceRolledThisCycle = true;
			SetWindowHumanoidPresent(FMath::FRand() <= WindowAppearanceChance);
		}
		return;
	}

	const bool bIsStartArea = StableArea == WorkshopStartArea || StableArea->ActorHasTag(TEXT("WorkshopStartPosition"));
	if (bIsStartArea && bVisitedWindowSinceStart)
	{
		if (bWindowHumanoidPresent)
		{
			SetWindowHumanoidPresent(FMath::FRand() <= WindowStayChanceAfterReturn);
		}
		bVisitedWindowSinceStart = false;
		bWindowAppearanceRolledThisCycle = false;

	}
}

void AWorkshopEventDirector::SetWindowHumanoidPresent(bool bPresent)
{
	if (!WindowHumanoid)
	{

		bWindowHumanoidPresent = false;
		return;
	}

	bWindowHumanoidPresent = bPresent;
	WindowHumanoid->SetActorEnableCollision(false);
	WindowHumanoid->SetActorHiddenInGame(!bPresent);

}

void AWorkshopEventDirector::StartManualLightFlicker(int32 LightIndex, float Duration)
{
	if (FlickerLights.IsValidIndex(LightIndex) && IsValid(FlickerLights[LightIndex]))
	{
		FlickerLights[LightIndex]->StartFlicker(Duration);
	}
}

void AWorkshopEventDirector::StopManualLightFlicker(int32 LightIndex)
{
	if (FlickerLights.IsValidIndex(LightIndex) && IsValid(FlickerLights[LightIndex]))
	{
		FlickerLights[LightIndex]->StopFlicker();
	}
}
