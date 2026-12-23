// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Components/Button.h"
#include "UI/TrialKitchenWidget.h"
#include "Machine/ResearchStove.h"
#include "RecipeBookWidget.generated.h"

class APlayerController;
class UButton;
class UTextBlock;
class UScrollBox;
class USizeBox;
class UVerticalBox;
class UWidget;

class URecipeBookWidget;
struct FMenuData;

/** Select a recipe without changing the restaurant menu. */
UCLASS()
class SHOOT_API URecipeTileButton : public UButton
{
	GENERATED_BODY()
public:
	void Configure(URecipeBookWidget* OwnerBook, int32 ID);
private:
	UFUNCTION() void Select();
	TWeakObjectPtr<URecipeBookWidget> Book;
	int32 FoodID = INDEX_NONE;
};

/** Runtime buttons bind the ingredient or tray slot they represent. */
UCLASS()
class SHOOT_API URecipeChoiceButton : public UButton
{
	GENERATED_BODY()
public:
	URecipeChoiceButton();
	void Bind(FSimpleDelegate InAction);
private:
	UFUNCTION() void Activate();
	FSimpleDelegate Action;
};

/**
 * 菜谱图鉴（C++ 构建，无需 WBP）：
 * - 已解锁菜品显示成品图标 / 菜名 / 做法 / 所需食材；
 * - 未解锁菜品显示剪影 + 菜品表的 ResearchHint 线索，让玩家知道"还有菜可研究、大概要什么"；
 * - 站在研究炉旁空手按 E 打开，再按 E / Esc 关闭。
 * 每个本地玩家一份实例，打开时切到 UI 输入模式（可滚动、可点关闭），关闭时还原游戏输入。
 */
UCLASS()
class SHOOT_API URecipeBookWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	/** 为指定本地玩家开关图鉴：已打开则关闭；未打开则创建并刷新 */
	UFUNCTION(BlueprintCallable, Category = "Shoot|UI")
	static void ToggleForPlayer(APlayerController* PC);
	URecipeBookWidget(const FObjectInitializer& Initializer);
	static void OpenAtStove(APlayerController* PC);

	/** 按当前解锁状态重建卡片列表（打开时调用；研究解锁后再打开即可看到新增菜谱） */
	UFUNCTION(BlueprintCallable, Category = "Shoot|UI")
	void Refresh();
	void SelectDish(int32 ID);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry,float DeltaTime) override;

private:
	void RefreshDetail();
	UFUNCTION() void OpenExploration();
	UFUNCTION() void SwitchMethod();
	UFUNCTION() void StartCooking();
	void DrawExploration();
	void ChooseIngredient(int32 ID);
	void RemoveIngredient(int32 Index);
	void FilterIngredients(int32 Source);
	UFUNCTION() void ShowRecipes();
	UFUNCTION() void HandleCloseButtonClicked();
	void CloseSelf();
	void SetUIInputEnabled(bool bEnabled);

	int32 SelectedID = INDEX_NONE;
	bool bExploring = false;
	ETrialMethod Method = ETrialMethod::Roast;
	enum class EPresentation { Browse, Cooking, Result };
	EPresentation Presentation = EPresentation::Browse;
	FTransform BrowseView;
	int32 ResultDish = INDEX_NONE;
	UPROPERTY() TObjectPtr<class UResearchCartVisual> PreviewCart;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> ResultModel;
	UPROPERTY() TObjectPtr<UStaticMesh> CharredDishMesh;
	void ShowResultModel();
	void PositionResultModel(float DeltaTime);
	void ClearResultModel();
	void OnTrialResult(int32 Dish,const FString& Detail);
	void DrawPresentation();
	UFUNCTION() void DismissResult();
	int32 SourceFilter = 0; // All, basket, fridge
	int32 FocusItem = INDEX_NONE;
	TArray<TrialKitchen::FChoice> Tray;
	TArray<int32> LoadedTray;
	TWeakObjectPtr<class AResearchStove> Station;
	TWeakObjectPtr<class AStorageWarehouse> Fridge;
	UPROPERTY() TObjectPtr<class UCanvasPanel> Catalog;
	UPROPERTY() TObjectPtr<class UCanvasPanel> Exploration;
	UPROPERTY() TObjectPtr<UScrollBox> ScrollBox;
	UPROPERTY() TObjectPtr<class UUniformGridPanel> Grid;
	UPROPERTY() TObjectPtr<class UCanvasPanel> DetailLayer;
	UPROPERTY() TObjectPtr<UTextBlock> ProgressText;
	UPROPERTY() TObjectPtr<class UProgressBar> MasteryBar;
	FString Feedback;
	TWeakObjectPtr<APlayerController> OwnerController;
	TWeakObjectPtr<class ACameraActor> ResearchCamera;
	TWeakObjectPtr<AActor> PreviousView;
	TArray<TWeakObjectPtr<AActor>> HiddenForResearch;
	TSharedPtr<struct FFridgeHudMask> HudMask;
	void FrameStation();
	void RestoreView();
};
