// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Styling/SlateBrush.h"
#include "Game/SeasonSystem.h"
#include "SeasonDailyCardWidget.generated.h"

class UBorder;
class UTextBlock;
class UButton;
class UImage;
class USizeBox;
class USoundBase;
class UTexture2D;
class APlayerController;

/**
 * 星级日结卡（默认由 C++ 构建，无需 WBP）：每天打烊结算时弹出。
 * 版面：金色 Banner + 五颗星级贴图 + 综合评分徽章 + 一句定性文案 + 营收/利润 + 2~3 条理由。
 * 星级阈值 / 档位文案 / 理由规则来自 DT_StarTiers 与 DT_StarReasons（可在编辑器里调平衡）。
 *
 * 蓝图扩展：可以建一个继承本类的 WBP（默认路径 /Game/_Demo/UI/WBP_SeasonDailyCard）。
 * - 只要该 WBP 存在，ShowForPlayer 就会用它来创建结算卡；
 * - WBP 的设计器里留空控件树时，运行时仍用 C++ 建好的默认版面；
 * - 若在 WBP 里自己搭控件树，请沿用这些控件名，C++ 会按名字绑定：
 *   Card / CardWidth / Banner / Day / Phrase / Gap / MetricValue0 / MetricValue2 /
 *   Star0~Star4 / ScoreText / Reason0~Reason2 / ReasonPass0~2 / ReasonFail0~2 /
 *   NextDayButton / NextDayLabel。
 *
 * 营业结束触发的卡显示在屏幕正中间，隐藏其它 HUD，并显示“进入下一天”按钮；
 * 其它日结卡仍从右侧滑出、7 秒后淡出。
 */
UCLASS()
class SHOOT_API USeasonDailyCardWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	USeasonDailyCardWidget(const FObjectInitializer& ObjectInitializer);

	/** 向指定本地玩家弹出一张星级日结卡（数据取自 SeasonSystem 的 Last* 快照）
	 *  @param bAwaitNextDay true = 营业结束的结算卡：不自动淡出，显示“进入下一天”按钮 */
	static void ShowForPlayer(APlayerController* PC, const USeasonSystem* Season, bool bAwaitNextDay = false);

	/** 收起所有本地玩家的日结卡（双人分屏两张卡一起消失） */
	static void DismissAll();

	/** 是否正在等“进入下一天”（此时卡片居中，其它 HUD 全部隐藏） */
	bool IsAwaitingNextDay() const { return bShowing && bInteractive; }

	/** 默认 WBP 子类路径：存在时优先用蓝图创建，方便在编辑器里改版面 */
	static const TCHAR* BlueprintCardPath();

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	/** C++ 默认版面（WBP 控件树为空时使用） */
	void BuildDefaultLayout();
	/** WBP 自己搭了控件树时，按控件名把控件绑回成员变量 */
	void BindDesignerWidgets();
	void BindNextDayButton();

	static UClass* ResolveCardClass();

	void Apply(const USeasonSystem* Season);
	void SetUIInputEnabled(bool bEnabled);
	void Dismiss();

	// ---- 结算演出：Banner 弹入 → 五星依次弹出 → 达标星依次点亮 → 文案 → 理由 ----
	void StartReveal(const USeasonSystem* Season);
	void UpdateReveal(float DeltaTime);
	void FinishReveal();
	void ApplyFinalVisual(const USeasonSystem* Season);
	void PlayRevealCue(USoundBase* Sound, float Volume, float Pitch = 1.f) const;

	/** 星星贴图与姿态（缩放 / 转角） */
	void SetStarLit(int32 Index, bool bLit);
	void ApplyStarPose(int32 Index, float Scale, float AngleDegrees);
	/** 理由行：✓ 徽章 / 感叹号图标二选一 */
	void ApplyReasonRow(int32 Index, bool bPassed, const FText& Text);

	bool bRevealActive = false;
	bool bRevealFinished = false;
	float RevealTime = 0.f;
	int32 RevealStarCount = 0;
	int32 RevealStarsShown = 0;
	int32 RevealReasonsShown = 0;
	TWeakObjectPtr<USeasonSystem> RevealSeason;

	/** 摆放卡片：营业结束结算卡居中放大，其它日结卡仍贴右侧 */
	void ApplyLayout(bool bCentered);

	/** 入场 / 退场动画的位移 */
	FVector2D GetSlideOffset(float Alpha) const;

	UFUNCTION()
	void HandleNextDayClicked();

	UPROPERTY()
	UBorder* CardBorder = nullptr;

	/** 奶油纸卡与蜂蜜金描边。 */
	UPROPERTY()
	FSlateBrush CardBrush;

	/** 标题 Banner（蓝图里可用同名控件替换） */
	UPROPERTY()
	UBorder* BannerBorder = nullptr;

	UPROPERTY()
	UTextBlock* DayText = nullptr;

	/** 五颗星（贴图，默认灰色，达标后换金色） */
	UPROPERTY()
	TArray<TObjectPtr<UImage>> StarIcons;

	/** 综合评分数字（取 LastGradeScore） */
	UPROPERTY()
	UTextBlock* ScoreText = nullptr;

	/** 评分徽章整体（仅居中结算卡显示） */
	UPROPERTY()
	USizeBox* ScoreBadgeBox = nullptr;

	/** 档位 + 定性文案，如“出色 · 干得漂亮！” */
	UPROPERTY()
	UTextBlock* PhraseText = nullptr;

	/** 差距提示，如“再得 12 分升到 4 星” */
	UPROPERTY()
	UTextBlock* GapText = nullptr;

	/** 营收（保留 Widget 名 MetricValue0，自动化渲染测试据此断言） */
	UPROPERTY()
	UTextBlock* RevenueText = nullptr;

	/** 营业利润（保留 Widget 名 MetricValue2） */
	UPROPERTY()
	UTextBlock* ProfitText = nullptr;

	/** 2~3 条理由（整行容器，用于滑入动画） */
	UPROPERTY()
	TArray<TObjectPtr<UBorder>> ReasonRows;

	/** 2~3 条理由 */
	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> ReasonTexts;

	/** 达标行的绿色勾徽章 */
	UPROPERTY()
	TArray<TObjectPtr<UBorder>> ReasonPassChips;

	/** 未达标行的感叹号图标 */
	UPROPERTY()
	TArray<TObjectPtr<UImage>> ReasonFailIcons;

	UPROPERTY()
	UTexture2D* GoldStarTexture = nullptr;

	UPROPERTY()
	UTexture2D* GreyStarTexture = nullptr;

	UPROPERTY()
	UTexture2D* CoinTexture = nullptr;

	UPROPERTY()
	UTexture2D* WarningTexture = nullptr;

	/** 结算演出音效：逐星点亮 / 达标庆祝 */
	UPROPERTY()
	USoundBase* RowTickSound = nullptr;

	UPROPERTY()
	USoundBase* WinSound = nullptr;

	UPROPERTY()
	UButton* NextDayButton = nullptr;

	UPROPERTY()
	UTextBlock* NextDayButtonText = nullptr;

	TWeakObjectPtr<APlayerController> OwnerController;

	bool bShowing = false;
	bool bInteractive = false;
	float Elapsed = 0.f;

	/** 结算期间重新隐藏其它 HUD 的计时 */
	float HudSuppressAccum = 0.f;

	FVector2D LastLayoutSize = FVector2D::ZeroVector;
};
