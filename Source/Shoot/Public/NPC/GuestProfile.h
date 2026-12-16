#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GuestProfile.generated.h"

UENUM(BlueprintType)
enum class EGuestType : uint8
{
	Normal  UMETA(DisplayName = "普通客人"),
	Special UMETA(DisplayName = "特殊客人"),
};

UENUM(BlueprintType)
enum class EGuestGender : uint8
{
	Unspecified UMETA(DisplayName = "未指定"),
	Male UMETA(DisplayName = "男"),
	Female UMETA(DisplayName = "女"),
};

UENUM(BlueprintType)
enum class EGuestAge : uint8
{
	Child UMETA(DisplayName = "儿童"),
	Youth UMETA(DisplayName = "少年"),
	Adult UMETA(DisplayName = "成年"),
	Elder UMETA(DisplayName = "老年"),
};

/** 行名是排程和蓝图使用的固定 ID。所有外观共用 BP_Guest 的动画。 */
USTRUCT(BlueprintType)
struct SHOOT_API FGuestProfileRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guest")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guest")
	EGuestType GuestType = EGuestType::Normal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guest")
	EGuestGender Gender = EGuestGender::Unspecified;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guest")
	EGuestAge Age = EGuestAge::Adult;

	/** 同一类型内相对权重。0 表示仅在指定 ID 时出现。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guest", meta=(ClampMin="0"))
	float Weight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	/** 相对动画源模型的变换，调整朝向、脚底高度和身高。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance")
	FTransform MeshTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance")
	TArray<FName> HiddenMaterialSlots;

	/** 源骨骼名 -> 目标骨骼名。相同骨架留空即可。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Retarget")
	TMap<FName, FName> BoneMap;

	/** 入座后额外高度修正（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Retarget")
	float SeatedHeightOffset = 0.f;
};
