// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Game/TutorialTaskManager.h"
#include "TutorialGuideWidget.generated.h"

class ATutorialTaskManager;
class APlayerController;
class UBorder;
class UVerticalBox;
class UTextBlock;
class UImage;
class UScrollBox;
class USizeBox;
class UTexture2D;

/**
 * 每日任务引导 HUD（C++ 构建，无需单独 WBP）：
 *  - 屏幕左侧任务清单（标题 + 每步完成状态与进度）；
 *  - 可见目标上方显示向下浮动的箭头，画面外目标使用方向引导；
 *  - 整局只保留一份实例，独立挂在玩家屏幕最上层（EWidgetZOrder::TaskList）；分屏时不复制给每个本地玩家。
 */
UCLASS()
class SHOOT_API UTutorialGuideWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** 兜底入口：HUD 尚未创建时（如自动化 UI 夹具）为主本地玩家创建唯一实例 */
	static void EnsureForPlayer(APlayerController* PC, ATutorialTaskManager* InManager);

	/** 由 HUD 调用：绑定任务管理器；已存在时只更新绑定，不重建清单 */
	void SetManager(ATutorialTaskManager* InManager);

	ATutorialTaskManager* GetManager() const { return Manager.Get(); }

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UPROPERTY()
	TObjectPtr<ATutorialTaskManager> Manager;

	UPROPERTY()
	TObjectPtr<UTextBlock> ObjectiveText;
	UPROPERTY() TObjectPtr<UTextBlock> HintText;
	UPROPERTY() TObjectPtr<class UBorder> GuidePanel;
	UPROPERTY() TObjectPtr<class UImage> GuidePortrait;
	UPROPERTY() TObjectPtr<UTextBlock> GuideSpeaker;
	UPROPERTY() TObjectPtr<UTextBlock> GuideSpeech;
	UPROPERTY() TObjectPtr<USizeBox> ChecklistSize;
	float TextRefreshRemaining = 0.f;
	float CachedChecklistWidth = 0.f;

	UPROPERTY() TObjectPtr<class UCanvasPanel> Waypoint;
	UPROPERTY() TObjectPtr<UTextBlock> DistanceLabel;
	UPROPERTY() TObjectPtr<UTextBlock> DirectionTip;
	int32 DisplayedMeters = INDEX_NONE;
	TWeakObjectPtr<APlayerController> OwnerController;
};
