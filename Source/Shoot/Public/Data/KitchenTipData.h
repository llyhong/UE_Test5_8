#pragma once

#include "Engine/DataTable.h"
#include "KitchenTipData.generated.h"

UENUM(BlueprintType)
enum class EKitchenTipWhen : uint8
{
	FrozenPreparation UMETA(DisplayName="开门前，备菜时间静止"),
	PlateUsed UMETA(DisplayName="营业中，首次消耗餐盘"),
	PlateBalance UMETA(DisplayName="营业中，可用餐盘达到指定数量")
};

USTRUCT(BlueprintType)
struct SHOOT_API FKitchenTipRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="提示") bool bEnabled = true;
	UPROPERTY(EditAnywhere, Category="提示") EKitchenTipWhen Trigger = EKitchenTipWhen::FrozenPreparation;
	UPROPERTY(EditAnywhere, Category="提示", meta=(MultiLine=true)) FText Message;
	UPROPERTY(EditAnywhere, Category="时机", meta=(ClampMin="1")) int32 FirstDay = 1;
	/** 0 表示一直有效。 */
	UPROPERTY(EditAnywhere, Category="时机", meta=(ClampMin="0")) int32 LastDay = 0;
	/** 消耗教学：至少还剩几只才显示。余量提醒：恰好剩几只时显示。 */
	UPROPERTY(EditAnywhere, Category="时机", meta=(ClampMin="0")) int32 PlateThreshold = 1;
	/** 条件连续满足多少秒后才可显示。 */
	UPROPERTY(EditAnywhere, Category="时机", meta=(ClampMin="0")) float DelaySeconds = 1.f;
	UPROPERTY(EditAnywhere, Category="显示", meta=(ClampMin="1")) float DurationSeconds = 5.f;
	/** 距上一条提示收起至少多少秒。紧急提示可设为 0。 */
	UPROPERTY(EditAnywhere, Category="显示", meta=(ClampMin="0")) float QuietSeconds = 8.f;
	UPROPERTY(EditAnywhere, Category="显示") int32 Priority = 0;
	/** 同一个条件持续成立时只提示一次，再次进入该状态才可能重播。 */
	UPROPERTY(EditAnywhere, Category="重复", meta=(ClampMin="1")) int32 MaxPerDay = 1;
	UPROPERTY(EditAnywhere, Category="重复", meta=(ClampMin="0")) float RepeatCooldownSeconds = 60.f;
};
