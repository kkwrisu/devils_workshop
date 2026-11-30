#include "WorkshopFlickerComponent.h"

#include "Components/AudioComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SpotLight.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

UWorkshopFlickerComponent::UWorkshopFlickerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	ActivePulseIntervalMin = PulseIntervalMin;
	ActivePulseIntervalMax = PulseIntervalMax;
}

void UWorkshopFlickerComponent::BeginPlay()
{
	Super::BeginPlay();
	CacheOriginalLighting();
}

void UWorkshopFlickerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopFlicker();
	Super::EndPlay(EndPlayReason);
}

USpotLightComponent* UWorkshopFlickerComponent::GetSpotlightComponent() const
{
	return IsValid(SpotlightActor) ? Cast<USpotLightComponent>(SpotlightActor->GetLightComponent()) : nullptr;
}

void UWorkshopFlickerComponent::CacheOriginalLighting()
{
	if (!BulbMesh && GetOwner())
	{
		BulbMesh = GetOwner()->FindComponentByClass<UStaticMeshComponent>();
	}

	DynamicMaterials.Reset();
	OriginalEmissiveScalars.Reset();
	OriginalEmissiveVectors.Reset();
	HasEmissiveScalar.Reset();
	HasEmissiveVector.Reset();
	bAllBulbMaterialsHaveEmissiveParameter = false;

	if (USpotLightComponent* SpotlightComponent = GetSpotlightComponent())
	{
		OriginalSpotlightIntensity = SpotlightComponent->Intensity;
		bOriginalSpotlightVisible = SpotlightComponent->IsVisible();
	}
	if (!BulbMesh)
	{

		return;
	}
	bOriginalBulbMeshVisible = BulbMesh->IsVisible();
	bAllBulbMaterialsHaveEmissiveParameter = BulbMesh->GetNumMaterials() > 0;

	for (int32 MaterialIndex = 0; MaterialIndex < BulbMesh->GetNumMaterials(); ++MaterialIndex)
	{
		UMaterialInstanceDynamic* DynamicMaterial = BulbMesh->CreateAndSetMaterialInstanceDynamic(MaterialIndex);
		DynamicMaterials.Add(DynamicMaterial);

		float ScalarValue = 1.0f;
		const bool bHasScalar = DynamicMaterial && !EmissiveScalarParameter.IsNone()
			&& DynamicMaterial->GetScalarParameterValue(FMaterialParameterInfo(EmissiveScalarParameter), ScalarValue);
		OriginalEmissiveScalars.Add(ScalarValue);
		HasEmissiveScalar.Add(bHasScalar);

		FLinearColor VectorValue = FLinearColor::White;
		const bool bHasVector = DynamicMaterial && !EmissiveVectorParameter.IsNone()
			&& DynamicMaterial->GetVectorParameterValue(FMaterialParameterInfo(EmissiveVectorParameter), VectorValue);
		OriginalEmissiveVectors.Add(VectorValue);
		HasEmissiveVector.Add(bHasVector);
		if (!bHasScalar && !bHasVector)
		{
			bAllBulbMaterialsHaveEmissiveParameter = false;
		}
	}

}

void UWorkshopFlickerComponent::StartFlicker(float Duration)
{
	if (!GetWorld() || Duration <= 0.0f)
	{
		return;
	}
	BeginFlicker(Duration, false);
}

void UWorkshopFlickerComponent::StartFlickerUntilStopped()
{
	if (!GetWorld())
	{
		return;
	}
	BeginFlicker(0.0f, true);
}

void UWorkshopFlickerComponent::StartFlickerUntilStoppedWithInterval(float MinPulseInterval, float MaxPulseInterval)
{
	if (!GetWorld())
	{
		return;
	}
	BeginFlicker(0.0f, true, MinPulseInterval, MaxPulseInterval);
}

void UWorkshopFlickerComponent::BeginFlicker(float Duration, bool bUntilStopped, float MinPulseInterval, float MaxPulseInterval)
{
	if (DynamicMaterials.IsEmpty())
	{
		CacheOriginalLighting();
	}

	GetWorld()->GetTimerManager().ClearTimer(PulseTimerHandle);
	GetWorld()->GetTimerManager().ClearTimer(EndTimerHandle);
	bIsFlickering = true;
	bFlickerRunsUntilStopped = bUntilStopped;
	ActivePulseIntervalMin = MinPulseInterval > 0.0f ? MinPulseInterval : PulseIntervalMin;
	ActivePulseIntervalMax = MaxPulseInterval > 0.0f
		? FMath::Max(ActivePulseIntervalMin, MaxPulseInterval)
		: FMath::Max(ActivePulseIntervalMin, PulseIntervalMax);
	bFlickerCurrentlyLit = true;
	FlickerEndTime = GetWorld()->GetTimeSeconds() + Duration;
	ApplyFlickerState(true);
	PlayFlickerSound();
	if (!bUntilStopped)
	{
		GetWorld()->GetTimerManager().SetTimer(EndTimerHandle, this, &UWorkshopFlickerComponent::FinishFlicker, Duration, false);
	}
	ToggleFlicker();
}

void UWorkshopFlickerComponent::StopFlicker()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(PulseTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(EndTimerHandle);
	}

	if (bIsFlickering)
	{
		bIsFlickering = false;
		bFlickerRunsUntilStopped = false;
		ApplyFlickerState(true);
	}
	for (UAudioComponent* AudioComponent : ActiveFlickerSounds)
	{
		if (IsValid(AudioComponent))
		{
			AudioComponent->Stop();
		}
	}
	ActiveFlickerSounds.Reset();
}

void UWorkshopFlickerComponent::SetRandomEventEnabled(bool bEnabled)
{
	bAllowRandomEvents = bEnabled;
}

void UWorkshopFlickerComponent::ToggleFlicker()
{
	if (!bIsFlickering || !GetWorld())
	{
		return;
	}

	if (!bFlickerRunsUntilStopped && GetWorld()->GetTimeSeconds() >= FlickerEndTime)
	{
		FinishFlicker();
		return;
	}

	bFlickerCurrentlyLit = !bFlickerCurrentlyLit;
	ApplyFlickerState(bFlickerCurrentlyLit);
	if (!bFlickerCurrentlyLit)
	{
		PlayFlickerSound();
	}

	const float Interval = FMath::FRandRange(ActivePulseIntervalMin, FMath::Max(ActivePulseIntervalMin, ActivePulseIntervalMax));
	GetWorld()->GetTimerManager().SetTimer(PulseTimerHandle, this, &UWorkshopFlickerComponent::ToggleFlicker, Interval, false);
}

void UWorkshopFlickerComponent::FinishFlicker()
{
	if (!bIsFlickering)
	{
		return;
	}

	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(PulseTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(EndTimerHandle);
	}
	bIsFlickering = false;
	bFlickerRunsUntilStopped = false;
	bFlickerCurrentlyLit = true;
	ApplyFlickerState(true);
	for (UAudioComponent* AudioComponent : ActiveFlickerSounds)
	{
		if (IsValid(AudioComponent))
		{
			AudioComponent->Stop();
		}
	}
	ActiveFlickerSounds.Reset();
}

void UWorkshopFlickerComponent::ApplyFlickerState(bool bLit)
{
	const float EmissiveScale = bLit ? 1.0f : EmissiveIntensityWhenOff;
	if (USpotLightComponent* SpotlightComponent = GetSpotlightComponent())
	{
		SpotlightComponent->SetVisibility(bLit ? bOriginalSpotlightVisible : false);
		SpotlightComponent->SetIntensity(bLit ? OriginalSpotlightIntensity : 0.0f);
	}
	if (BulbMesh && !bAllBulbMaterialsHaveEmissiveParameter)
	{
		BulbMesh->SetVisibility(bLit ? bOriginalBulbMeshVisible : false, true);
	}

	for (int32 Index = 0; Index < DynamicMaterials.Num(); ++Index)
	{
		UMaterialInstanceDynamic* Material = DynamicMaterials[Index];
		if (!Material)
		{
			continue;
		}
		if (HasEmissiveScalar.IsValidIndex(Index) && HasEmissiveScalar[Index])
		{
			Material->SetScalarParameterValue(EmissiveScalarParameter, OriginalEmissiveScalars[Index] * EmissiveScale);
		}
		else if (HasEmissiveVector.IsValidIndex(Index) && HasEmissiveVector[Index])
		{
			Material->SetVectorParameterValue(EmissiveVectorParameter, OriginalEmissiveVectors[Index] * EmissiveScale);
		}
	}
}

void UWorkshopFlickerComponent::PlayFlickerSound()
{
	if (!FlickerSound || !GetWorld() || !GetOwner())
	{
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastFlickerSoundTime < FlickerSoundCooldown)
	{
		return;
	}
	LastFlickerSoundTime = Now;
	UAudioComponent* AudioComponent = UGameplayStatics::SpawnSoundAtLocation(
		this, FlickerSound, GetOwner()->GetActorLocation(), FRotator::ZeroRotator,
		FlickerSoundVolume, 1.0f, 0.0f, FlickerAttenuation, nullptr, true);
	if (AudioComponent)
	{
		ActiveFlickerSounds.Add(AudioComponent);
	}
}
