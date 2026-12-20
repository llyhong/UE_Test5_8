#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ClearableRock.generated.h"

class AWeapon;
class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class SHOOT_API AClearableRock : public AActor
{
	GENERATED_BODY()

public:
	AClearableRock();
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Rock")
	TObjectPtr<UStaticMesh> RockMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Rock", meta = (ClampMin = "1"))
	float MaxHealth = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Rock")
	int32 GenerationSeed = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Rock")
	float RemainingHealth = 60.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Rock")
	bool bCleared = false;

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Shoot|Rock")
	void RestoreRockState();

	UFUNCTION(BlueprintPure, Category = "Shoot|Rock")
	FString GetRockSaveKey() const;

	void TakePickaxeHit(AWeapon* Weapon);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Shoot|Rock")
	TObjectPtr<UStaticMeshComponent> RockVisual;

	UPROPERTY(VisibleAnywhere, Category = "Shoot|Rock")
	TObjectPtr<UBoxComponent> RockCollision;

	void ApplyRockState();
};
