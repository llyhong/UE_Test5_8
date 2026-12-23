#pragma once

#include "CommonActivatableWidget.h"
#include "ShopGrowthWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;
class UEditableTextBox;
class UProgressBar;
class UScrollBox;
class USizeBox;
class UTexture2D;

UCLASS()
class UShopGrowthWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()
public:
	static void Stamp(UWorld* World, const FText& Title);
	static void Toggle(APlayerController* Player);
	static void CloseForPlayer(APlayerController* Player);
	static bool IsOpenForPlayer(const APlayerController* Player);
	static bool CanOpen(const UObject* Context);

	/** 找到该玩家当前存在的小店成长簿实例（由关卡 HUD 创建），没有则返回 nullptr */
	static UShopGrowthWidget* FindForPlayer(const APlayerController* Player);

	/** 托管给统一菜单（PlayerMenuWidget）：隐藏自带背景/关闭按钮，输入模式与显隐都由菜单管 */
	void SetHostedMode(bool bInHosted);
	bool IsHostedMode() const { return bHosted; }

	/** 托管模式下的关闭请求回调 */
	void SetHostCloseHandler(TFunction<void()> InHandler) { HostCloseHandler = MoveTemp(InHandler); }

	/** 托管模式下由菜单切换本页显隐（不动输入模式） */
	void SetHostedVisible(bool bVisible);

protected:
	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& Event) override;

private:
	void Refresh();
	void MoveRoute(int32 Direction);

	/** 面板固定为商城同款位置 / 尺寸（1600x900 设计坐标系里的 100,170 / 1400x656） */
	void ApplyPanelAnchors();

	/** 按 bHosted 切换自带背景 / 关闭按钮的可见性 */
	void ApplyHostedChrome();
	UFUNCTION()
	void ShowRoute();
	UFUNCTION()
	void ShowJournal();
	UFUNCTION()
	void PreviousChapter();
	UFUNCTION()
	void NextChapter();
	UFUNCTION()
	void OnRouteScrolled(float Offset);
	UFUNCTION()
	void ToggleBook();
	UFUNCTION()
	void CommitName(const FText& Value, ETextCommit::Type Method);

	UPROPERTY()
	TObjectPtr<UBorder> Panel;
	UPROPERTY()
	TObjectPtr<UBorder> Backdrop;
	UPROPERTY()
	TObjectPtr<UBorder> StampPanel;
	UPROPERTY()
	TObjectPtr<UTextBlock> StampText;
	UPROPERTY()
	TObjectPtr<UTextBlock> Summary;
	UPROPERTY()
	TObjectPtr<UTextBlock> ChapterCount;
	UPROPERTY()
	TObjectPtr<UScrollBox> Route;
	UPROPERTY()
	TObjectPtr<UWidget> RouteControls;
	UPROPERTY()
	TObjectPtr<UWidget> Journal;
	UPROPERTY()
	TArray<TObjectPtr<UBorder>> ChapterCards;
	UPROPERTY()
	TArray<TObjectPtr<UBorder>> ChapterNodes;
	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> ChapterSymbols;
	UPROPERTY()
	TArray<TObjectPtr<UWidget>> ChapterLocks;
	UPROPERTY()
	TArray<TObjectPtr<USizeBox>> RouteSegments;
	UPROPERTY()
	TArray<TObjectPtr<USizeBox>> RouteCardSizes;
	UPROPERTY()
	TArray<TObjectPtr<UWidget>> ChapterTrails;
	UPROPERTY()
	TArray<TObjectPtr<UWidget>> ChapterMarkers;
	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> Chapters;
	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> ChapterStatus;
	UPROPERTY()
	TArray<TObjectPtr<UProgressBar>> ChapterBars;
	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> Achievements;
	UPROPERTY()
	TObjectPtr<UTexture2D> StarTexture;
	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> RewardIcons;
	UPROPERTY()
	TArray<TObjectPtr<UBorder>> ChapterHalos;
	UPROPERTY()
	TArray<TObjectPtr<UImage>> ChapterStars;
	UPROPERTY()
	TArray<TObjectPtr<UBorder>> ChapterNumPills;
	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> ChapterNums;
	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> ChapterNameTexts;
	UPROPERTY()
	TArray<TObjectPtr<UBorder>> ChapterRewardChips;
	UPROPERTY()
	TArray<TObjectPtr<UImage>> ChapterRewardIcons;
	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> ChapterRewardTexts;
	UPROPERTY()
	TObjectPtr<UEditableTextBox> NameBox;
	UPROPERTY()
	TObjectPtr<UButton> CloseButton;
	TArray<FText> PendingStamps;
	float StampSeconds = 0;
	float RefreshSeconds = 0;
	bool bOpen = false;
	/** 是否由统一菜单（PlayerMenuWidget）托管 */
	bool bHosted = false;
	/** 托管模式下的关闭请求回调 */
	TFunction<void()> HostCloseHandler;
	bool bPreviousCursor = false;
	bool bLocateChapter = false;
	bool bDragging = false;
	float ScrollTarget = 0.f;
	float RouteStep = 0.f;
	bool bAnimateScroll = false;
};
