#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Components/Button.h"
#include "PlayerMenuWidget.generated.h"

class ACameraActor;
class APlayerController;
class AShootCharacter;
class UBorder;
class UTextBlock;
class UShopScreenWidget;
class UShopGrowthWidget;
class UPlayerMenuWidget;

/** 统一界面的页签：以后要加新界面，在这里加枚举 + GetPlayerMenuTabLabel + ShowCurrentPage 里加一行 */
UENUM(BlueprintType)
enum class EPlayerMenuTab : uint8
{
	Shop = 0 UMETA(DisplayName = "商城"),
	Growth = 1 UMETA(DisplayName = "小店成长簿"),
	Ingredients UMETA(DisplayName = "食材图鉴"),
	Recipes UMETA(DisplayName = "食谱图鉴"),
	Roles UMETA(DisplayName = "角色"),
	Count UMETA(Hidden)
};

/** 菜单上的按钮：页签按钮（TabIndex>=0）与左右切换按钮（Step != 0）共用 */
UCLASS()
class SHOOT_API UPlayerMenuButton : public UButton
{
	GENERATED_BODY()

public:
	UPlayerMenuButton();

	void InitMenuButton(UPlayerMenuWidget* InOwner, int32 InTabIndex, int32 InStep);

	/** >=0 表示直接跳到该页签；INDEX_NONE 表示按 Step 左右切换 */
	int32 TabIndex = INDEX_NONE;

	/** -1 上一个页签 / +1 下一个页签 / 0 不使用 */
	int32 Step = 0;

	TWeakObjectPtr<UPlayerMenuWidget> OwnerMenu;

private:
	UFUNCTION()
	void HandleClicked();
};

/**
 * 统一界面外壳（纯 C++，无需 WBP）：
 * - Tab 键开关，Esc 也可关闭；
 * - 顶部页签并列每个界面（商城 / 小店成长簿），内容由各自原界面作为“托管页”显示；
 * - 屏幕左右各一个箭头按钮，鼠标点击即可左右切换页签；
 * - 输入模式（UIOnly + 鼠标）由本控件统一管理，被托管的页面不再自己抢输入。
 */
UCLASS()
class SHOOT_API UPlayerMenuWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	/**
	 * 开关某位本地玩家的统一界面。
	 * @param DesiredTab 打开时定位到哪个页签；INDEX_NONE 表示沿用上次停留的页签
	 */
	static void ToggleForPlayer(APlayerController* PC, AShootCharacter* Character, int32 DesiredTab = INDEX_NONE);
	/** NPC 等明确指定页面的入口，重复打开同一页不会关闭菜单。 */
	static void OpenForPlayer(APlayerController* PC, AShootCharacter* Character, int32 DesiredTab, AActor* InShopkeeper = nullptr);
	static const TCHAR* GetTabLabel(int32 TabIndex);

	static void CloseForPlayer(APlayerController* PC);
	static bool IsOpenForPlayer(const APlayerController* PC);

	void Open(int32 TabIndex);
	void Close();

	/** 跳到指定页签 */
	void SelectTab(int32 TabIndex);

	/** 左右切换页签（Direction = -1 / +1） */
	void CycleTab(int32 Direction);

	bool IsMenuOpen() const { return bOpen; }
	int32 GetCurrentTab() const { return CurrentTab; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void EnsurePages();
	void ShowCurrentPage();
	void RefreshTabVisuals();
	void SetMenuInputEnabled(bool bEnabled);
	void UpdateShopCamera();
	void RestoreShopCamera();

	UShopScreenWidget* GetShopPage();
	UShopGrowthWidget* GetGrowthPage();

	UFUNCTION()
	void OnCloseClicked();
	UPROPERTY() TObjectPtr<class UFieldCatalogWidget> Guide;
	UPROPERTY() TObjectPtr<UWidget> GuidePaper;
	UPROPERTY()
	TArray<TObjectPtr<UPlayerMenuButton>> TabButtons;

	UPROPERTY()
	TArray<TObjectPtr<class UImage>> TabIcons;
	UPROPERTY()
	TArray<TObjectPtr<class UCanvasPanel>> TabRules;
	float TabPopTime = .16f;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

	UPROPERTY()
	TObjectPtr<UPlayerMenuButton> PrevButton = nullptr;

	UPROPERTY()
	TObjectPtr<UPlayerMenuButton> NextButton = nullptr;

	UPROPERTY()
	TObjectPtr<UButton> CloseButton = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> HintText = nullptr;

	UPROPERTY()
	TObjectPtr<UShopScreenWidget> ShopPage = nullptr;

	UPROPERTY()
	TObjectPtr<UShopGrowthWidget> GrowthPage = nullptr;

	TWeakObjectPtr<APlayerController> OwnerController;
	TWeakObjectPtr<AShootCharacter> OwnerPawn;
	TWeakObjectPtr<AActor> Shopkeeper;
	TWeakObjectPtr<AActor> PreviousShopView;
	TWeakObjectPtr<ACameraActor> ShopCamera;

	int32 CurrentTab = (int32)EPlayerMenuTab::Shop;
	bool bOpen = false;
	bool bPreviousCursor = false;
};
