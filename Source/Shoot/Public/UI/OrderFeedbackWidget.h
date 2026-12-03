// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "OrderFeedbackWidget.generated.h"

class UCanvasPanel;
class UCanvasPanelSlot;
class UHUDWidget;
class UImage;
class USoundBase;
class UTextBlock;
class UTexture2D;

/**
 * 订单结算即时反馈层：全屏透明画布，按玩家各一份（AddToPlayerScreen）。
 *
 * 上菜成功时在桌上菜品位置弹出 "+¥收益" 飘字（准时/连击分色）、可选的小费金色飘字，
 * 并从菜品位置飞出金币汇入 HUD 的金币图标（找不到图标时落到可配置的屏幕锚点）。
 * 本控件不依赖 WBP_HUD 的布局，可在任意 HUD 结构下工作；音效资源可用 EditDefaultsOnly 覆盖。
 */
UCLASS()
class SHOOT_API UOrderFeedbackWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UOrderFeedbackWidget(const FObjectInitializer& ObjectInitializer);

	/** 指定常驻 HUD，用于把金币终点对齐到 HUD 上的金币图标（同屏玩家不同时自动退回屏幕锚点） */
	void SetTargetHud(UHUDWidget* InHud);

	/** 播放一次订单结算反馈。WorldLocation 为菜品/桌面位置；bHasWorldLocation=false 时飘字落在屏幕中上部 */
	void PlaySettlement(int32 Gain, int32 Tip, int32 Streak, bool bOnTime, const FVector& WorldLocation, bool bHasWorldLocation, int32 WindowBonus = 0);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;

	/** 成功音效（默认取 StackOBot 的拾取金币音） */
	UPROPERTY(EditDefaultsOnly, Category = "Shoot|Feedback")
	TObjectPtr<USoundBase> SuccessSound;

	/** 小费音效（默认取 StackOBot 的金币生成音） */
	UPROPERTY(EditDefaultsOnly, Category = "Shoot|Feedback")
	TObjectPtr<USoundBase> TipSound;

	/** 金币飞行动画的图标（默认 T_UI_Coin） */
	UPROPERTY(EditDefaultsOnly, Category = "Shoot|Feedback")
	TObjectPtr<UTexture2D> CoinTexture;

	/** 找不到 HUD 金币图标时，金币飞行的终点（相对本控件的归一化坐标） */
	UPROPERTY(EditDefaultsOnly, Category = "Shoot|Feedback")
	FVector2D CoinTargetAnchor = FVector2D(0.86f, 0.07f);

private:
	struct FFxItem
	{
		TObjectPtr<UWidget> Widget = nullptr;
		TObjectPtr<UCanvasPanelSlot> Slot = nullptr;
		FVector2D From = FVector2D::ZeroVector;
		FVector2D To = FVector2D::ZeroVector;
		float Delay = 0.f;
		float Age = 0.f;
		float Duration = 1.f;
		float StartScale = 1.f;
		float EndScale = 1.f;
		float ArcHeight = 0.f;
		bool bFade = true;
		bool bPop = true;
	};

	FVector2D WorldToLocal(const FVector& WorldLocation, bool& bOutOk) const;
	FVector2D ResolveCoinTarget() const;

	void SpawnText(const FString& Text, const FLinearColor& Color, int32 FontSize, const FVector2D& Start, float Delay, float Duration, float Rise);
	void SpawnCoin(const FVector2D& From, float Delay, float Duration);

	UPROPERTY()
	TObjectPtr<UCanvasPanel> FxCanvas;

	UPROPERTY()
	TObjectPtr<UHUDWidget> TargetHud;

	FTimerHandle TipSoundTimer;

	TArray<FFxItem> Items;
};
