#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Microwave.generated.h"

class AItemActor;
class AShootCharacter;
class UTextRenderComponent;

UCLASS()
class SHOOT_API AMicrowave : public AActor
{
	GENERATED_BODY()
public:
	AMicrowave();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shoot|Microwave", meta=(ClampMin="0.1", DisplayName="加热时间（秒）"))
	float HeatSeconds = 4.f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Shoot|Microwave")
	TObjectPtr<AItemActor> Meal;
	AItemActor* GetReadyMeal() const;
	bool Interact(AShootCharacter& Player);
	FString GetHint(const AShootCharacter& Player) const;
	float GetRemainingHeatTime() const;
	void LoadMeal(AItemActor& Dish, float Remaining);
protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	void FinishHeating();
	void PutOnServingShelf(AItemActor& Dish);
	TWeakObjectPtr<AItemActor> PlateOnShelf;
	UPROPERTY()
	TObjectPtr<USceneComponent> ServingPoint;
	UPROPERTY()
	TObjectPtr<class UWidgetComponent> Progress;
	UPROPERTY()
	TObjectPtr<USceneComponent> Tray;
	UPROPERTY()
	TObjectPtr<UTextRenderComponent> Display;
	FTimerHandle Heating;
};
