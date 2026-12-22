#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "ChoppableTree.generated.h"

class AItemActor;
class AWeapon;
class AShootCharacter;
class UDecalComponent;
class UCapsuleComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UNiagaraSystem;
class UMaterialInterface;
class UMaterialInstanceDynamic;

USTRUCT(BlueprintType)
struct SHOOT_API FTreeChoppingDrop
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TSubclassOf<AItemActor> ItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0"))
	int32 Count = 3;
};

USTRUCT(BlueprintType)
struct SHOOT_API FTreeChoppingRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1"))
	int32 HitsRequired = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FTreeChoppingDrop> Drops;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UNiagaraSystem> HitLeafEffect;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UNiagaraSystem> FellingEffect;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.01"))
	float ShakeDuration = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0"))
	float ShakeAngle = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.01"))
	float FallDuration = 1.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0"))
	float FallenHoldDuration = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.01"))
	float FadeDuration = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<TObjectPtr<UMaterialInterface>> FadeMaterials;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UMaterialInterface> ChopMarkMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector ChopMarkSize = FVector(45.f, 32.f, 22.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0", ClampMax = "1"))
	float ChopMarkDepthStrength = 0.8f;
};

UCLASS()
class SHOOT_API AChoppableTree : public AActor
{
	GENERATED_BODY()

public:
	AChoppableTree();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tree")
	TObjectPtr<UStaticMesh> StandingMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tree")
	TObjectPtr<UStaticMesh> StumpMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tree", meta = (RowType = "/Script/Shoot.TreeChoppingRow"))
	FDataTableRowHandle ChoppingConfig;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tree")
	int32 GenerationSeed = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Tree")
	int32 HitsReceived = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Tree")
	bool bFelled = false;

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Shoot|Tree")
	void RestoreTreeState();

	UFUNCTION(BlueprintPure, Category = "Shoot|Tree")
	FString GetTreeSaveKey() const;

	UFUNCTION(BlueprintPure, Category = "Shoot|Tree")
	int32 GetRequiredHits() const;

	void TakeAxeHit(AWeapon* Weapon, const FHitResult& Hit = FHitResult());

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Shoot|Tree")
	TObjectPtr<UStaticMeshComponent> TreeVisual;

	UPROPERTY(VisibleAnywhere, Category = "Shoot|Tree")
	TObjectPtr<UStaticMeshComponent> StumpVisual;

	UPROPERTY(VisibleAnywhere, Category = "Shoot|Tree")
	TObjectPtr<UCapsuleComponent> TrunkCollision;

	UPROPERTY(VisibleAnywhere, Category = "Shoot|Tree")
	TObjectPtr<UDecalComponent> ChopMark;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ChopMarkInstance;

	UPROPERTY()
	FTreeChoppingRow Settings;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> FadeMaterials;

	float ShakeElapsed = 0.f;
	float FallElapsed = 0.f;
	FVector FallAxis = FVector::RightVector;
	void LoadSettings();
	void ApplyTreeState();
	void ClearTreeVisuals();
	void UpdateChopMark(const FHitResult& Hit, const AShootCharacter* Character);
	void DropItems(const FVector& AwayDirection);
};
