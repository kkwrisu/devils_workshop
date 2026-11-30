#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemUseTarget.h"
#include "BatteryCharger.generated.h"

class UStaticMeshComponent;
class UAudioComponent;
class USoundBase;
class USoundAttenuation;
class UItemData;
class APlayerBase;
class AMonsterBase;

UENUM(BlueprintType)
enum class EChargerState : uint8
{
	Empty,
	Charging,
	Done
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnChargeStarted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnChargeCompleted);

// Carregador de bateria.
// - Com a bateria equipada, clicar no carregador insere a bateria e comeca a carregar (som em loop).
// - Ao terminar, toca um som de "pronto". Clicar no carregador de novo devolve a bateria
//   carregada ao inventario (com a flag "Carregada").
UCLASS(Blueprintable)
class ABatteryCharger : public AActor, public IItemUseTarget
{
	GENERATED_BODY()

public:
	ABatteryCharger();
	virtual void Tick(float DeltaTime) override;

	virtual bool CanUseItem_Implementation(const FInventoryItem& Item) override;
	virtual bool UseItem_Implementation(const FInventoryItem& Item, AActor* User) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Chamado pelo PlayerBase ao concluir entrada/saída do corredor.
	void HandlePlayerCorridorChanged(APlayerBase* Player, bool bEnteredCorridor);
	void HandlePlayerCorridorChaseStarted(APlayerBase* Player, AMonsterBase* Monster);
	void HandlePlayerExitingThroughDoor(APlayerBase* Player, AActor* DoorActor);
	bool IsPursuingPlayer(const APlayerBase* Player) const;

	// Devolve a bateria carregada ao jogador. Retorna true se entregou.
	UFUNCTION(BlueprintCallable, Category = "Carregador")
	bool TryCollect(APlayerBase* Player);

	UFUNCTION(BlueprintPure, Category = "Carregador")
	EChargerState GetState() const { return State; }

	// 0 = vazio, 1 = carga completa
	UFUNCTION(BlueprintPure, Category = "Carregador")
	float GetChargeProgress() const;

	UPROPERTY(BlueprintAssignable, Category = "Carregador")
	FOnChargeStarted OnChargeStarted;

	UPROPERTY(BlueprintAssignable, Category = "Carregador")
	FOnChargeCompleted OnChargeCompleted;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Componentes")
	TObjectPtr<UStaticMeshComponent> Mesh;

	// Mostra a bateria "dentro" do carregador enquanto carrega (posicione no Blueprint)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Componentes")
	TObjectPtr<UStaticMeshComponent> BatteryMesh;

	// Tag que o item precisa ter para ser aceito (no ItemData)
	UPROPERTY(EditAnywhere, Category = "Carregador")
	FName RequiredItemTag = "Bateria";

	// Flag colocada no item quando ele volta carregado
	UPROPERTY(EditAnywhere, Category = "Carregador")
	FName ChargedFlag = "Carregada";

	// Segundos para carregar
	UPROPERTY(EditAnywhere, Category = "Carregador", meta = (ClampMin = "1"))
	float ChargeDuration = 20.0f;

	UPROPERTY(EditAnywhere, Category = "Carregador|Audio")
	TObjectPtr<USoundBase> InsertSound;

	// Precisa estar com Looping marcado no asset de som
	UPROPERTY(EditAnywhere, Category = "Carregador|Audio")
	TObjectPtr<USoundBase> ChargingLoopSound;

	UPROPERTY(EditAnywhere, Category = "Carregador|Audio")
	TObjectPtr<USoundBase> ChargeCompleteSound;

	// Asset opcional de atenuacao espacial aplicado aos sons emitidos pelo carregador.
	UPROPERTY(EditAnywhere, Category = "Carregador|Audio")
	TObjectPtr<USoundAttenuation> AudioAttenuation;

	UPROPERTY(EditAnywhere, Category = "Carregador|Encontro|Audio")
	TObjectPtr<USoundBase> MonsterArrivalSound;

	UPROPERTY(EditAnywhere, Category = "Carregador|Encontro|Audio")
	TObjectPtr<USoundBase> PursuitDoorCloseSound;

	UPROPERTY(EditAnywhere, Category = "Carregador|Encontro|Audio")
	TObjectPtr<USoundBase> PursuitDoorOpenSound;

	UPROPERTY(EditAnywhere, Category = "Carregador|Audio|Ruido", meta = (ClampMin = "0.1"))
	float ChargingNoiseInterval = 2.0f;

	UPROPERTY(EditAnywhere, Category = "Carregador|Audio|Ruido", meta = (ClampMin = "0.0"))
	float ChargingNoiseLoudness = 0.35f;

	UPROPERTY(EditAnywhere, Category = "Carregador|Audio|Ruido", meta = (ClampMin = "0.0"))
	float ChargingNoiseRange = 1400.0f;

	UPROPERTY(EditAnywhere, Category = "Carregador|Audio|Ruido", meta = (ClampMin = "0.0"))
	float ChargeCompleteNoiseLoudness = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Carregador|Audio|Ruido", meta = (ClampMin = "0.0"))
	float ChargeCompleteNoiseRange = 2400.0f;

	UPROPERTY(EditAnywhere, Category = "Carregador|Encontro")
	TSubclassOf<AMonsterBase> CorridorMonsterClass;

	UPROPERTY(EditAnywhere, Category = "Carregador|Encontro")
	FName MonsterSpawnPointTag = FName(TEXT("CorridorMonsterSpawnPoint"));

	UPROPERTY(EditAnywhere, Category = "Carregador|Encontro|Luzes")
	FName CorridorFlickerLightTag = FName(TEXT("CorridorFlickerLight"));

private:
	void FinishCharging();
	void HandleChargingAudioFinished(UAudioComponent* FinishedComponent);
	void SpawnCorridorMonster(APlayerBase* Player);
	void SetCorridorLightsFlickering(bool bEnabled);
	void ReportHearingNoise(FName EventTag, float Loudness, float MaxRange);

	EChargerState State = EChargerState::Empty;
	float ChargeElapsed = 0.0f;
	float NextChargingNoiseTime = 0.0f;
	TWeakObjectPtr<AActor> ChargeInstigator;
	TWeakObjectPtr<APlayerBase> EncounterPlayer;
	TWeakObjectPtr<AMonsterBase> CorridorMonster;
	bool bMonsterSpawnedForCurrentBattery = false;

	UPROPERTY()
	TObjectPtr<UItemData> StoredItemData;

	UPROPERTY()
	TObjectPtr<UAudioComponent> LoopAudio;
};
