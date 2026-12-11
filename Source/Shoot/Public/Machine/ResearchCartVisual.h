#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Machine/ResearchStove.h"
#include "ResearchCartVisual.generated.h"

/** One dressing of the cart, either in the world or private to a research camera. */
UCLASS()
class UResearchCartVisual : public UObject
{
	GENERATED_BODY()
public:
	void Setup(AActor* Host, const FTransform& Frame, bool bPrivate);
	void Display(ETrialMethod Method,const TArray<int32>& Items);
	void Animate(float Progress);
private:
	UStaticMeshComponent* Part(UStaticMesh* Mesh, FVector Position, float Scale=1.f);
	FTransform CartFrame;
	bool bPreview = false;
	bool bInitialized = false;
	ETrialMethod LastMethod = ETrialMethod::Roast;
	TArray<int32> LastItems;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Tools;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Food;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Steam;
	TArray<FVector> Rest;
};
