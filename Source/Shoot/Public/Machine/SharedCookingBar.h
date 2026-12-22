#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SharedCookingBar.generated.h"

class UArrowComponent;
class UStaticMeshComponent;

/** One shared, pickable output row for all automatic cooking machines in a level. */
UCLASS(Blueprintable)
class SHOOT_API ASharedCookingBar : public AActor
{
	GENERATED_BODY()
public:
	ASharedCookingBar();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shared Output")
	TObjectPtr<UStaticMeshComponent> CounterMesh;

	/** Arrow origin is the first dish's bottom; its forward direction is the row. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shared Output")
	TObjectPtr<UArrowComponent> OutputStart;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shared Output")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shared Output", meta = (ClampMin = "1", UIMin = "1"))
	int32 Capacity = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shared Output", meta = (ClampMin = "1", Units = "cm"))
	float SlotSpacing = 58.f;

	/** Optional original building mesh replaced by this independent counter actor. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Shared Output|Replacement")
	TObjectPtr<AActor> ReplacedCounterActor;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Shared Output|Replacement")
	FName ReplacedCounterComponentName;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Shared Output")
	TArray<TObjectPtr<AActor>> WaitingDishes;

	UFUNCTION(BlueprintCallable, Category = "Shared Output")
	bool HasSpace();

	UFUNCTION(BlueprintCallable, Category = "Shared Output")
	bool TryPlaceDish(AActor* Dish);

	/** Removes collected/destroyed dishes and closes gaps, preserving arrival order. */
	UFUNCTION(BlueprintCallable, Category = "Shared Output")
	void RefreshDishes();

	UFUNCTION(BlueprintPure, Category = "Shared Output")
	FVector GetSlotLocation(int32 Index) const;

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Shared Output|Replacement")
	void ApplyCounterReplacement();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

private:
	void PositionDish(AActor* Dish, int32 Index);
};
