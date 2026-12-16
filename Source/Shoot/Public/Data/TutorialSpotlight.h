#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "TutorialSpotlight.generated.h"

/** Row name is the dialogue cue (MenuSign, Welcome, EggBox, Discover, ListDish, Inn). */
USTRUCT(BlueprintType)
struct SHOOT_API FTutorialSpotlight : public FTableRowBase
{
	GENERATED_BODY()

	/** 留空跟随任务。也可填写场景物体名、大纲标签或 Actor Tag。打包建议使用唯一的 Actor Tag。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spotlight", meta=(DisplayName="目标物体名或标签"))
	FName TargetName;

	/** 可选。填写组件名时跟随组件中心，例如 GateMesh。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spotlight", meta=(DisplayName="组件名"))
	FName ComponentName;

	/** 世界空间偏移，单位厘米。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spotlight", meta=(DisplayName="中心偏移（厘米）"))
	FVector Offset = FVector::ZeroVector;

	/** 按 1280 x 720 的画面设定，随屏幕等比缩放。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spotlight", meta=(DisplayName="圆圈半径", ClampMin="24", ClampMax="220"))
	float Radius = 80.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spotlight", meta=(DisplayName="用途说明"))
	FString Note;

	AActor* FindNamedActor(UWorld* World, const FVector& Reference) const;
	USceneComponent* FindAnchor(AActor* Actor) const;
	FVector GetCenter(const USceneComponent& Anchor) const;
};
