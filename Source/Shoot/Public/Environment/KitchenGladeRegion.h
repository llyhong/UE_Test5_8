#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KitchenGladeRegion.generated.h"

class UStaticMesh;

USTRUCT(BlueprintType)
struct FGladeDevelopmentProgress
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) int32 TotalTrees = 0;
	UPROPERTY(BlueprintReadOnly) int32 FelledTrees = 0;
	UPROPERTY(BlueprintReadOnly) int32 TotalRocks = 0;
	UPROPERTY(BlueprintReadOnly) int32 ClearedRocks = 0;
	UPROPERTY(BlueprintReadOnly) bool bGenerationReady = false;
	UPROPERTY(BlueprintReadOnly) bool bIsOpen = false;
	UPROPERTY(BlueprintReadOnly) float Completion = 0.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnGladeOpened);

UCLASS(Blueprintable)
class SHOOT_API AKitchenGladeRegion : public AActor
{
	GENERATED_BODY()

public:
	AKitchenGladeRegion();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Glade")
	FText RegionName = FText::FromString(TEXT("林地区域"));

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category = "Shoot|Glade")
	FGladeDevelopmentProgress DevelopmentProgress;

	UPROPERTY(BlueprintAssignable, Category = "Shoot|Glade")
	FOnGladeOpened OnRegionOpened;

	UFUNCTION(BlueprintPure, Category = "Shoot|Glade")
	bool IsRegionOpen() const { return DevelopmentProgress.bIsOpen; }

	UFUNCTION(BlueprintPure, Category = "Shoot|Glade")
	FString GetRegionSaveKey() const;

	UFUNCTION(BlueprintPure, Category = "Shoot|Glade")
	bool ContainsLocation(const FVector& Location, float Margin = 0.f) const;

	UFUNCTION(BlueprintCallable, Category = "Shoot|Glade")
	void RefreshDevelopmentProgress();

	static FString BuildResourceSaveKey(const AActor& Resource, const UStaticMesh* Mesh, int32 Seed);
};
