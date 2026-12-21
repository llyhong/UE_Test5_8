#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GladeBuildingUnlockComponent.generated.h"

class AKitchenGladeRegion;
class ULightComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

USTRUCT()
struct FGladeBuildingMeshState
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Materials;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Overrides;
	UPROPERTY() TObjectPtr<UMaterialInterface> Overlay;
	ECollisionEnabled::Type Collision = ECollisionEnabled::NoCollision;
	bool bCastShadow = false;
	bool bDisallowNanite = false;
};

UCLASS(ClassGroup=(Shoot), meta=(BlueprintSpawnableComponent))
class SHOOT_API UGladeBuildingUnlockComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGladeBuildingUnlockComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Shoot|Building Unlock")
	TObjectPtr<AKitchenGladeRegion> LinkedRegion;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shoot|Building Unlock")
	TObjectPtr<UMaterialInterface> LockedMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shoot|Building Unlock")
	TObjectPtr<UMaterialInterface> RingMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shoot|Building Unlock")
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInterface>> RevealMaterials;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shoot|Building Unlock", meta=(ClampMin="0.1"))
	float UnlockDuration = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shoot|Building Unlock", meta=(ClampMin="1"))
	float EdgeWidth = 22.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shoot|Building Unlock")
	FLinearColor EffectColor = FLinearColor(0.08f, 0.8f, 1.f);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Shoot|Building Unlock")
	bool bUnlocked = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Shoot|Building Unlock")
	bool bUnlocking = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Shoot|Building Unlock")
	float UnlockProgress = 0.f;

	UFUNCTION(BlueprintCallable, Category="Shoot|Building Unlock")
	void RefreshUnlockState();

	void NotifyPowerConnected();

private:
	UFUNCTION() void HandleRegionOpened();
	void InitializePresentation();
	void ApplyLockedPresentation();
	void RestorePresentation();
	void UpdateScan();

	UPROPERTY(Transient) TArray<FGladeBuildingMeshState> MeshStates;
	UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> RevealInstances;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LockedInstance;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ScanRing;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RingInstance;
	UPROPERTY(Transient) TArray<TObjectPtr<ULightComponent>> Lights;
	TArray<bool> LightVisibility;
	TWeakObjectPtr<AKitchenGladeRegion> BoundRegion;
	FBox BuildingBounds = FBox(ForceInit);
	FTimerHandle InitializeTimer;
	bool bInitialized = false;
	bool bInitialStateResolved = false;
	bool bPowerConnected = false;
};
