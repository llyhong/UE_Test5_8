// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ResearchProgressWidget.generated.h"

class UProgressBar;
class UTextBlock;
class UBorder;
class UHorizontalBox;
class USizeBox;
class UWidget;

/**
 * 设备头顶的世界空间进度卡片（C++ 构建，无需 WBP），研究炉与烹饪锅共用。
 * 由上层的 WidgetComponent 创建，炉内有食材或设备工作期间可见：
 * 标题（"研究中"/"烹饪中"/备料提示）+ 剩余秒数、投入食材的图标行、进度条。
 */
UCLASS()
class SHOOT_API UResearchProgressWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Remaining/Total 单位为秒；Total<=0 时按 0% 显示。InVerb 为标题动词 */
	void SetProgress(float Remaining, float Total, const FString& InVerb = TEXT("研究中"), bool bConfirmed = false);

	/** Emphasize the short attention window with a high contrast alert. */
	void SetAttentionAlert(bool bEnabled);

	/** 备料阶段（还没开始计时）：显示"已投入 N 份 · InHint"，进度条归零 */
	void SetPending(int32 IngredientCount, const FString& InHint = TEXT("凑齐后开始研究"));

	/** One circular slot per ingredient unit, in the order it was added. */
	void SetIngredientList(const TArray<int32>& ItemIDs, int32 Capacity);

	FVector2D GetCardDrawSize() const;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void SetConfirmedStyle(bool bConfirmed);
	UWidget* MakeIconSlot(int32 ItemID, int32 Overflow);

	UPROPERTY()
	TObjectPtr<USizeBox> Root = nullptr;

	UPROPERTY()
	TObjectPtr<UBorder> CardBorder = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> Label = nullptr;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> IconRow = nullptr;

	UPROPERTY()
	TObjectPtr<UProgressBar> Bar = nullptr;

	FString Verb = TEXT("研究中");

	int32 SlotCapacity = INDEX_NONE;
	TArray<int32> CachedIDs;
	bool bConfirmedStyle = false;
	bool bAttentionAlert = false;
	float AttentionPulseTime = 0.f;
};
