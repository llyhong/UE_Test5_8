#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ChoppableTree.generated.h"

class AItemActor;
class AWeapon;
class UCapsuleComponent;
class UStaticMesh;
class UStaticMeshComponent;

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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tree", meta = (ClampMin = "1"))
	float MaxHealth = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tree", meta = (ClampMin = "1"))
	int32 WoodDropCount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tree")
	TSubclassOf<AItemActor> WoodDropClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tree")
	int32 GenerationSeed = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Tree")
	float RemainingHealth = 60.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Tree")
	bool bFelled = false;

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Shoot|Tree")
	void RestoreTreeState();

	UFUNCTION(BlueprintPure, Category = "Shoot|Tree")
	FString GetTreeSaveKey() const;

	void TakeAxeHit(AWeapon* Weapon);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Shoot|Tree")
	TObjectPtr<UStaticMeshComponent> TreeVisual;

	UPROPERTY(VisibleAnywhere, Category = "Shoot|Tree")
	TObjectPtr<UStaticMeshComponent> StumpVisual;

	UPROPERTY(VisibleAnywhere, Category = "Shoot|Tree")
	TObjectPtr<UCapsuleComponent> TrunkCollision;

	float FallElapsed = 0.f;
	FVector FallAxis = FVector::RightVector;
	void ApplyTreeState();
	void DropWood(const FVector& AwayDirection);
};
