#include "UI/PlayerMenuWidget.h"
#include "UI/MenuNavigation.h"
#include "UI/MenuNavigationLibrary.h"
#include "Components/ButtonSlot.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "ShootCharacter.h"
#include "Styling/CoreStyle.h"
#include "UI/ShopGrowthWidget.h"
#include "UI/ShopScreenWidget.h"
#include "UI/FieldCatalogWidget.h"

namespace
{
	FLinearColor MenuColor(const TCHAR* Hex)
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	}

	const int32 MenuTabCount = static_cast<int32>(EPlayerMenuTab::Count);
	// Match the guide dialogue's eased camera move, and the research shot's lens.
	constexpr float ShopCameraBlendTime = .32f;
	constexpr float ShopCameraFOV = 53.f;

	FButtonStyle MenuButtonStyle(FLinearColor Fill, FLinearColor Outline, float Radius)
	{
		FButtonStyle Style;
		Style.SetNormal(FSlateRoundedBoxBrush(Fill, Radius, Outline, 3.f));
		Style.SetHovered(FSlateRoundedBoxBrush(FMath::Lerp(Fill, FLinearColor::White, 0.25f), Radius, MenuColor(TEXT("FFF8DC")), 4.f));
		Style.SetPressed(FSlateRoundedBoxBrush(Fill * 0.88f, Radius, Outline, 3.f));
		Style.SetNormalPadding(FMargin(6.f));
		Style.SetPressedPadding(FMargin(6.f, 8.f, 6.f, 4.f));
		return Style;
	}

	UTextBlock* MenuText(UWidgetTree* Tree, const FString& Text, int32 Size, FLinearColor TextColor, bool bBold = true)
	{
		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>();
		Block->SetText(FText::FromString(Text));
		Block->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size));
		Block->SetColorAndOpacity(FSlateColor(TextColor));
		Block->SetJustification(ETextJustify::Center);
		Block->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Block;
	}

	void MenuPlace(UCanvasPanel* Canvas, UWidget* Widget, FVector2D Position, FVector2D Size)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetPosition(Position);
		Slot->SetSize(Size);
	}

	/** 每位本地玩家一份统一界面（与商店 / 成长簿同一套多人隔离方式） */
	TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<UPlayerMenuWidget>> PlayerMenus;

	UPlayerMenuWidget* FindMenu(const APlayerController* PC)
	{
		const TWeakObjectPtr<UPlayerMenuWidget>* Found = PlayerMenus.Find(TWeakObjectPtr<APlayerController>(const_cast<APlayerController*>(PC)));
		return Found ? Found->Get() : nullptr;
	}
}

// ============================ UPlayerMenuButton ============================

UPlayerMenuButton::UPlayerMenuButton()
{
	InitIsFocusable(false);
}

void UPlayerMenuButton::InitMenuButton(UPlayerMenuWidget* InOwner, int32 InTabIndex, int32 InStep)
{
	OwnerMenu = InOwner;
	TabIndex = InTabIndex;
	Step = InStep;
	OnClicked.AddDynamic(this, &UPlayerMenuButton::HandleClicked);
}

void UPlayerMenuButton::HandleClicked()
{
	UPlayerMenuWidget* Owner = OwnerMenu.Get();
	if (!Owner)
	{
		return;
	}
	if (Step != 0)
	{
		Owner->CycleTab(Step);
	}
	else if (TabIndex != INDEX_NONE)
	{
		Owner->SelectTab(TabIndex);
	}
}

// ============================ UPlayerMenuWidget ============================

const TCHAR* UPlayerMenuWidget::GetTabLabel(int32 TabIndex)
{
	switch (static_cast<EPlayerMenuTab>(TabIndex))
	{
	case EPlayerMenuTab::Shop:   return TEXT("商城");
	case EPlayerMenuTab::Growth: return TEXT("小店成长铺");
	case EPlayerMenuTab::Ingredients: return TEXT("食材图鉴");
	case EPlayerMenuTab::Recipes: return TEXT("食谱图鉴");
	case EPlayerMenuTab::Roles: return TEXT("角色");
	default:                     return TEXT("");
	}
}

void UPlayerMenuWidget::ToggleForPlayer(APlayerController* PC, AShootCharacter* Character, int32 DesiredTab)
{
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	UPlayerMenuWidget* Menu = FindMenu(PC);
	if (Menu && Menu->IsMenuOpen() && (DesiredTab == INDEX_NONE || DesiredTab == Menu->GetCurrentTab()))
	{
		Menu->Close();
		return;
	}
	OpenForPlayer(PC, Character, DesiredTab);
}

void UPlayerMenuWidget::OpenForPlayer(APlayerController* PC, AShootCharacter* Character, int32 DesiredTab, AActor* InShopkeeper)
{
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	UPlayerMenuWidget* Menu = FindMenu(PC);
	if (Menu && Menu->IsMenuOpen())
	{
		if (IsValid(InShopkeeper) && Menu->Shopkeeper.Get() != InShopkeeper)
		{
			Menu->RestoreShopCamera();
			Menu->Shopkeeper = InShopkeeper;
		}
		if (DesiredTab != INDEX_NONE && DesiredTab != Menu->GetCurrentTab())
		{
			Menu->SelectTab(DesiredTab);
		}
		else if (InShopkeeper)
		{
			Menu->UpdateShopCamera();
		}
		return;
	}

	if (!Menu)
	{
		Menu = CreateWidget<UPlayerMenuWidget>(PC, UPlayerMenuWidget::StaticClass());
		if (!Menu)
		{
			return;
		}
		PlayerMenus.Add(TWeakObjectPtr<APlayerController>(PC), Menu);
	}
	Menu->OwnerController = PC;
	Menu->OwnerPawn = Character;
	Menu->Shopkeeper = InShopkeeper;
	Menu->Open(DesiredTab);
}

void UPlayerMenuWidget::CloseForPlayer(APlayerController* PC)
{
	if (UPlayerMenuWidget* Menu = FindMenu(PC))
	{
		Menu->Close();
	}
}

bool UPlayerMenuWidget::IsOpenForPlayer(const APlayerController* PC)
{
	const UPlayerMenuWidget* Menu = FindMenu(PC);
	return Menu && Menu->IsMenuOpen();
}

void UPlayerMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
}

void UPlayerMenuWidget::NativeDestruct()
{
	RestoreShopCamera();
	Shopkeeper.Reset();
	// 注意：不要在这里清空页面的关闭回调——回调可能正在执行（页面关闭按钮 → 菜单关闭 → 析构）
	if (UShopScreenWidget* Shop = ShopPage)
	{
		Shop->DeactivateWidget();
		Shop->RemoveFromParent();
	}
	if (UShopGrowthWidget* Growth = GrowthPage)
	{
		Growth->SetHostedVisible(false);
	}
	if (Guide) Guide->DeactivateWidget();
	if (bOpen)
	{
		bOpen = false;
		SetMenuInputEnabled(false);
	}
	Super::NativeDestruct();
}

TSharedRef<SWidget> UPlayerMenuWidget::RebuildWidget()
{
	SetIsFocusable(true);

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MenuRoot"));
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = Root;

	// 背景模糊 / 薄纱由各托管页面自带（它们本身就是整屏界面）：
	// 菜单只保留页签条、左右切换、关闭、提示这些浮在最上层的小件，
	// 否则菜单自己铺满整屏就会挡住下面页面的按钮。

	// 1600x900 设计尺寸，与各界面自身的设计尺寸一致，缩放后位置一一对应
	UScaleBox* ScreenFit = WidgetTree->ConstructWidget<UScaleBox>();
	ScreenFit->SetStretch(EStretch::ScaleToFit);
	ScreenFit->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	// 统一界面外壳（页签条 / 箭头 / 关闭 / 图鉴）收进居中窗口，不再铺满整屏
	UCanvasPanelSlot* FitSlot = Root->AddChildToCanvas(ScreenFit);
	MenuNavigation::SetMenuWindow(FitSlot);
	USizeBox* DesignSize = WidgetTree->ConstructWidget<USizeBox>();
	DesignSize->SetWidthOverride(FieldCatalog::PageSize.X);
	DesignSize->SetHeightOverride(FieldCatalog::PageSize.Y);
	DesignSize->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ScreenFit->SetContent(DesignSize);
	UCanvasPanel* Design = WidgetTree->ConstructWidget<UCanvasPanel>();
	// 空白区域不参与命中：点击能落到下方页面的按钮上
	Design->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	DesignSize->SetContent(Design);

	GuidePaper = FieldCatalog::Paper(WidgetTree);
	// 图鉴页的纸背景与外壳同尺寸、同居中窗口，窗口外仍是关卡与 HUD 任务列表
	auto* PaperSlot = Root->AddChildToCanvas(GuidePaper);
	MenuNavigation::SetMenuWindow(PaperSlot);
	PaperSlot->SetZOrder(-1);
	GuidePaper->SetVisibility(ESlateVisibility::Collapsed);
	Guide = CreateWidget<UFieldCatalogWidget>(GetOwningPlayer());
	Guide->UseShopGrid();
	MenuPlace(Design,Guide,FieldCatalog::ShopContentOrigin,FieldCatalog::ShopContentSize);
	Guide->SetVisibility(ESlateVisibility::Collapsed);

	// 顶部页签
	const float TabWidth = 242.f;
	const float TabGap = 0.f;
	const float TabTotal = TabWidth * MenuTabCount + TabGap * (MenuTabCount - 1);
	const float TabStartX = (1600.f - TabTotal) * 0.5f;

	TabButtons.Reset();
	TabIcons.Reset();
	TabRules.Reset();
	const TCHAR* Art[] = {TEXT("Store"), TEXT("Growth"), TEXT("Ingredients"), TEXT("Recipes"),
		TEXT("/Game/_Demo/Textures/ICON/T_UI_ChefHat.T_UI_ChefHat")};
	static_assert(UE_ARRAY_COUNT(Art) == static_cast<int32>(EPlayerMenuTab::Count));
	auto* Strip = WidgetTree->ConstructWidget<UBorder>();
	Strip->SetBrush(FSlateRoundedBoxBrush(MenuColor(TEXT("F7EFD8")), 18.f));
	Strip->SetVisibility(ESlateVisibility::HitTestInvisible);
	MenuPlace(Design, Strip, FVector2D(TabStartX-12,12), FVector2D(TabTotal+24,79));
	for (int32 Index = 0; Index < MenuTabCount; ++Index)
	{
		UPlayerMenuButton* TabButton = WidgetTree->ConstructWidget<UPlayerMenuButton>(UPlayerMenuButton::StaticClass(),
			*FString::Printf(TEXT("MenuTab_%d"), Index));
		TabButton->InitMenuButton(this, Index, 0);

		auto* Face = WidgetTree->ConstructWidget<UCanvasPanel>();
		Face->SetVisibility(ESlateVisibility::HitTestInvisible);
		TabButton->SetContent(Face);
		auto* ContentSlot = CastChecked<UButtonSlot>(Face->Slot);
		ContentSlot->SetHorizontalAlignment(HAlign_Fill);
		ContentSlot->SetVerticalAlignment(VAlign_Fill);
		ContentSlot->SetPadding(FMargin(0));
		auto* Icon = MenuNavigation::Image(WidgetTree, Art[Index], 40);
		MenuPlace(Face, Icon, FVector2D(15,4), FVector2D(40,40));
		TabIcons.Add(Icon);
		auto* Caption = MenuText(WidgetTree, GetTabLabel(Index), 22, FLinearColor::White);
		Caption->SetJustification(ETextJustify::Left);
		Caption->SetColorAndOpacity(FSlateColor::UseForeground());
		MenuPlace(Face, Caption, FVector2D(66,4), FVector2D(TabWidth-70,44));
		auto Mark = [&](float X,float Y,float W,float H,FLinearColor Ink){
			auto* Shape = WidgetTree->ConstructWidget<UBorder>();
			Shape->SetBrush(FSlateRoundedBoxBrush(Ink,H*.5f));
			MenuPlace(Face,Shape,FVector2D(X,Y),FVector2D(W,H));
			return Shape;
		};
		for (float X=4; X<TabWidth; X+=8)
			Mark(X,53,3,3,MenuColor(TEXT("C4B8A0")));
		auto* Rule = WidgetTree->ConstructWidget<UCanvasPanel>();
		MenuPlace(Face,Rule,FVector2D(0,0),FVector2D(TabWidth,66));
		auto* Bar = WidgetTree->ConstructWidget<UBorder>();
		Bar->SetBrush(FSlateRoundedBoxBrush(MenuColor(TEXT("503E30")),5.f));
		MenuPlace(Rule,Bar,FVector2D(1,50),FVector2D(TabWidth-2,9));
		auto* Dot = WidgetTree->ConstructWidget<UBorder>();
		Dot->SetBrush(FSlateRoundedBoxBrush(MenuColor(TEXT("503E30")),11.f));
		MenuPlace(Rule,Dot,FVector2D(25,44),FVector2D(20,20));
		TabRules.Add(Rule);
		MenuPlace(Design, TabButton, FVector2D(TabStartX + Index * (TabWidth + TabGap), 20.f), FVector2D(TabWidth, 66.f));
		TabButtons.Add(TabButton);
	}

	// 左右切换页签按钮（鼠标点击切换）
	PrevButton = WidgetTree->ConstructWidget<UPlayerMenuButton>(UPlayerMenuButton::StaticClass(), TEXT("MenuPrev"));
	PrevButton->SetStyle(MenuButtonStyle(MenuColor(TEXT("F4E4C2")), MenuColor(TEXT("E3CFA5")), 26.f));
	PrevButton->InitMenuButton(this, INDEX_NONE, -1);
	PrevButton->SetContent(MenuText(WidgetTree, TEXT("‹"), 30, MenuColor(TEXT("8D5817"))));
	MenuPlace(Design, PrevButton, FVector2D(17.f, 419.f), FVector2D(60.f, 64.f));

	NextButton = WidgetTree->ConstructWidget<UPlayerMenuButton>(UPlayerMenuButton::StaticClass(), TEXT("MenuNext"));
	NextButton->SetStyle(MenuButtonStyle(MenuColor(TEXT("F4E4C2")), MenuColor(TEXT("E3CFA5")), 26.f));
	NextButton->InitMenuButton(this, INDEX_NONE, 1);
	NextButton->SetContent(MenuText(WidgetTree, TEXT("›"), 30, MenuColor(TEXT("8D5817"))));
	MenuPlace(Design, NextButton, FVector2D(1523.f, 419.f), FVector2D(60.f, 64.f));

	// 关闭
	CloseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("MenuClose"));
	MenuNavigation::Back(WidgetTree,CloseButton);
	CloseButton->OnClicked.AddDynamic(this, &UPlayerMenuWidget::OnCloseClicked);
	MenuPlace(Design, CloseButton, FVector2D(1502,20), FVector2D(58,58));

	// 操作提示
	HintText = MenuText(WidgetTree, TEXT(""), 16, MenuColor(TEXT("8B6B3F")), false);
	MenuPlace(Design, HintText, FVector2D(400.f, 92.f), FVector2D(800.f, 26.f));

	// 第一次构建时没有开着的页签，等 Open 再刷新
	RefreshTabVisuals();

	return Super::RebuildWidget();
}

void UPlayerMenuWidget::Open(int32 TabIndex)
{
	CurrentTab = FMath::Clamp(TabIndex == INDEX_NONE ? CurrentTab : TabIndex, 0, MenuTabCount - 1);

	EnsurePages();

	if (!IsInViewport())
	{
		// 菜单自身只有页签条 / 箭头 / 关闭（空白处不拦点击），放在最上层保证这些按钮永远可点，
		// 下面的点击继续落到托管页面的控件上
		AddToViewport(120);
	}
	if (!IsInViewport()) return;
	// 自身不参与命中测试：菜单只提供页签条 / 箭头 / 关闭这几个按钮，
	// 空白处的点击必须能落到下面托管页面的控件上（商城里的设备 / 食材页签等）
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	bOpen = true;

	APlayerController* PC = OwnerController.Get();
	if (PC)
	{
		bPreviousCursor = PC->bShowMouseCursor;
	}
	ActivateWidget();
	ShowCurrentPage();
	RefreshTabVisuals();
	SetMenuInputEnabled(true);
	UpdateShopCamera();
}

void UPlayerMenuWidget::Close()
{
	if (!bOpen)
	{
		return;
	}
	bOpen = false;
	RestoreShopCamera();
	Shopkeeper.Reset();

	if (UShopScreenWidget* Shop = ShopPage)
	{
		Shop->DeactivateWidget();
		Shop->SetVisibility(ESlateVisibility::Collapsed);
		Shop->RemoveFromParent();
	}
	if (UShopGrowthWidget* Growth = GrowthPage)
	{
		Growth->SetHostedVisible(false);
	}
	if (Guide) Guide->DeactivateWidget();

	SetMenuInputEnabled(false);
	RemoveFromParent();
}

void UPlayerMenuWidget::SelectTab(int32 TabIndex)
{
	if (!bOpen)
	{
		Open(TabIndex);
		return;
	}
	const int32 NewTab = FMath::Clamp(TabIndex, 0, MenuTabCount - 1);
	if (NewTab == CurrentTab)
	{
		return;
	}
	CurrentTab = NewTab;
	TabPopTime = 0.f;
	ShowCurrentPage();
	RefreshTabVisuals();
	UpdateShopCamera();
}

void UPlayerMenuWidget::UpdateShopCamera()
{
	if (CurrentTab != static_cast<int32>(EPlayerMenuTab::Shop))
	{
		RestoreShopCamera();
		return;
	}
	auto* PC = OwnerController.Get();
	const auto* Seller = Shopkeeper.Get();
	const auto* Pawn = OwnerPawn.Get();
	auto* World = GetWorld();
	const auto* GI = GetGameInstance();
	if (!bOpen || ShopCamera.IsValid() || !PC || !PC->PlayerCameraManager || !Seller || !Pawn || PC->GetPawn() != Pawn
		|| !World || World->bIsTearingDown || !GI || GI->GetNumLocalPlayers() != 1) return;

	// Look from the customer's side of the counter, with the seller in the clear strip beside the shop UI.
	const FVector Origin = Seller->GetActorLocation();
	const FVector Focus = Origin + FVector(0, 0, 25);
	FVector Approach = (Pawn->GetActorLocation() - Origin).GetSafeNormal2D();
	if (Approach.IsNearlyZero()) Approach = Seller->GetActorForwardVector().GetSafeNormal2D();
	// A three-quarter view keeps the camera from looking right through the customer.
	const FVector Eye = Focus + Approach.RotateAngleAxis(25.0, FVector::UpVector) * 550.0 + FVector(0, 0, 205);
	const FVector ToFocus = Focus - Eye;
	const double ScreenAngle = FMath::Atan(MenuNavigation::MenuWindowRight * FMath::Tan(FMath::DegreesToRadians(ShopCameraFOV * .5f)));
	// Offset the look horizontally, without rolling the horizon.
	const double YawOffset = FMath::Asin(FMath::Sin(ScreenAngle) / ToFocus.GetSafeNormal().Size2D());
	FRotator Facing = ToFocus.Rotation();
	Facing.Yaw -= FMath::RadiansToDegrees(YawOffset);
	Facing.Pitch = FMath::RadiansToDegrees(FMath::Atan2(ToFocus.Z, ToFocus.Size2D() * FMath::Cos(YawOffset)));
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Owner = PC;
	auto* Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, Facing, Params);
	if (!Camera) return;

	auto* Lens = Camera->GetCameraComponent();
	Lens->SetConstraintAspectRatio(false);
	Lens->SetFieldOfView(ShopCameraFOV);
	Lens->bOverrideAspectRatioAxisConstraint = true;
	Lens->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
	ShopCamera = Camera;
	PreviousShopView = PC->GetViewTarget();
	PC->SetViewTargetWithBlend(Camera, ShopCameraBlendTime, VTBlend_Cubic, 0.f, true);
}

void UPlayerMenuWidget::RestoreShopCamera()
{
	auto* Camera = ShopCamera.Get();
	auto* Previous = PreviousShopView.Get();
	ShopCamera.Reset();
	PreviousShopView.Reset();
	if (!Camera) return;

	if (auto* PC = OwnerController.Get(); PC && PC->GetViewTarget() == Camera && !Camera->GetWorld()->bIsTearingDown)
	{
		if (!Previous || PC->GetPawn() != OwnerPawn.Get()) Previous = PC->GetPawn();
		PC->SetViewTargetWithBlend(Previous, ShopCameraBlendTime, VTBlend_Cubic, 0.f, true);
		// The camera manager may still be blending away from this actor.
		Camera->SetLifeSpan(ShopCameraBlendTime + .1f);
		return;
	}
	Camera->Destroy();
}

void UPlayerMenuWidget::CycleTab(int32 Direction)
{
	if (Direction == 0)
	{
		return;
	}
	SelectTab((CurrentTab + (Direction > 0 ? 1 : MenuTabCount - 1)) % MenuTabCount);
}

void UPlayerMenuWidget::EnsurePages()
{
	APlayerController* PC = OwnerController.Get();
	if (!PC)
	{
		return;
	}

	if (!IsValid(ShopPage))
	{
		ShopPage = UShopScreenWidget::GetOrCreateForPlayer(PC, OwnerPawn.Get());
		if (ShopPage)
		{
			ShopPage->SetHostedMode(true);
			ShopPage->AddToViewport(20);
			ShopPage->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	if (ShopPage)
	{
		TWeakObjectPtr<UPlayerMenuWidget> WeakThis(this);
		ShopPage->SetHostCloseHandler([WeakThis]()
		{
			if (UPlayerMenuWidget* Menu = WeakThis.Get())
			{
				Menu->Close();
			}
		});
	}

	if (!IsValid(GrowthPage))
	{
		GrowthPage = UShopGrowthWidget::FindForPlayer(PC);
		if (!GrowthPage)
		{
			GrowthPage = CreateWidget<UShopGrowthWidget>(PC, UShopGrowthWidget::StaticClass());
			if (GrowthPage)
			{
				GrowthPage->AddToViewport(20);
			}
		}
		if (GrowthPage)
		{
			// 两个页签必须同一层级：成长簿原来由关卡蓝图挂在 100，
			// 会把旧的 HUD 内每日任务卡片（ZOrder 60）盖住，而商城页在 20 时卡片浮在上面，
			// 切页签就出现"任务卡片不一样"。这里统一压到和商城同一个层级；
			// 清单现在独立挂 EWidgetZOrder::TaskList(3000)，始终在最上面。
			if (GrowthPage->IsInViewport())
			{
				GrowthPage->RemoveFromParent();
				GrowthPage->AddToViewport(20);
			}
			GrowthPage->SetHostedMode(true);
			GrowthPage->SetHostedVisible(false);
		}
	}
	if (GrowthPage)
	{
		TWeakObjectPtr<UPlayerMenuWidget> WeakThis(this);
		GrowthPage->SetHostCloseHandler([WeakThis]()
		{
			if (UPlayerMenuWidget* Menu = WeakThis.Get())
			{
				Menu->Close();
			}
		});
	}
}

void UPlayerMenuWidget::ShowCurrentPage()
{
	const bool bShopTab = CurrentTab == static_cast<int32>(EPlayerMenuTab::Shop);

	if (IsValid(ShopPage))
	{
		if (!ShopPage->IsInViewport())
		{
			ShopPage->AddToViewport(20);
		}
		ShopPage->SetVisibility(bShopTab ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (bShopTab && ShopPage->IsInViewport())
		{
			ShopPage->Refresh();
			ShopPage->ActivateWidget();
		}
		else
		{
			ShopPage->DeactivateWidget();
		}
	}
	if (IsValid(GrowthPage))
	{
		GrowthPage->SetHostedVisible(CurrentTab == static_cast<int32>(EPlayerMenuTab::Growth));
	}

	const bool bRecipes = CurrentTab == static_cast<int32>(EPlayerMenuTab::Recipes);
	const bool bRoles = CurrentTab == static_cast<int32>(EPlayerMenuTab::Roles);
	const bool bGuide = bRoles || bRecipes || CurrentTab == static_cast<int32>(EPlayerMenuTab::Ingredients);
	if (Guide && GuidePaper)
	{
		GuidePaper->SetVisibility(bGuide ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		Guide->SetVisibility(bGuide ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (bGuide)
		{
			if (bRoles) Guide->LoadRoles();
			else Guide->LoadGuide(bRecipes);
			Guide->ActivateWidget();
		}
		else
		{
			Guide->DeactivateWidget();
		}
	}

	// 切页后把键盘焦点收回菜单：托管页面自己也是 Focusable，焦点若跑到页面上，
	// Tab / Esc / 左右键就会被页面吃掉，菜单收不到关闭与翻页
	if (bOpen)
	{
		if (APlayerController* PC = OwnerController.Get())
		{
			SetUserFocus(PC);
		}
	}
}

void UPlayerMenuWidget::RefreshTabVisuals()
{
	for (int32 Index = 0; Index < TabButtons.Num(); ++Index)
	{
		if (!TabButtons[Index])
		{
			continue;
		}
		const bool bActive = Index == CurrentTab;
		TabButtons[Index]->SetStyle(MenuNavigation::TabStyle(bActive));
		TabRules[Index]->SetVisibility(bActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		TabIcons[Index]->SetRenderScale(FVector2D(bActive ? 1.15f : .90f));
		TabIcons[Index]->SetRenderTranslation(FVector2D::ZeroVector);
		TabIcons[Index]->SetRenderOpacity(1.f);
	}
	if (HintText)
	{
		HintText->SetText(FText::FromString(TEXT("点击上方页签或两侧 ‹ › 切换界面 · Tab / Esc 关闭")));
	}
}

void UPlayerMenuWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (ShopCamera.IsValid() && (!Shopkeeper.IsValid() || !OwnerController.IsValid()
		|| !OwnerPawn.IsValid() || OwnerController->GetPawn() != OwnerPawn.Get()))
	{
		RestoreShopCamera();
	}
	constexpr float Duration = .16f;
	if (TabPopTime >= Duration || !TabIcons.IsValidIndex(CurrentTab)) return;
	TabPopTime = FMath::Min(TabPopTime + DeltaTime, Duration);
	const float T = TabPopTime / Duration;
	auto* Icon = TabIcons[CurrentTab].Get();
	Icon->SetRenderTranslation(FVector2D(0, (1.f-T)*(1.f-T)*16.f - 4.f*FMath::Sin(PI*T)));
	Icon->SetRenderOpacity(FMath::Min(1.f, .25f + 2.f*T));
}

void UPlayerMenuWidget::SetMenuInputEnabled(bool bEnabled)
{
	APlayerController* PC = OwnerController.Get();
	if (!PC)
	{
		return;
	}
	if (bEnabled)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
		SetUserFocus(PC);
	}
	else
	{
		MenuNavigation::RestoreGameInput(*this, bPreviousCursor);
	}
}

FReply UPlayerMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Tab || Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		Close();
		return FReply::Handled();
	}
	// 方向键也能翻页（页面里需要方向键的地方会先吃掉事件，比如成长簿的路线滚动）
	if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right)
	{
		CycleTab(1);
		return FReply::Handled();
	}
	if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left)
	{
		CycleTab(-1);
		return FReply::Handled();
	}
	// 手柄 A：焦点在菜单根（默认）时，把焦点交给当前页签按钮——SButton 获得焦点后
	// 原生响应手柄 A 完成点击；其余控件（购买按钮等）用上下方向键导航即可到达。
	// 若焦点已在其它控件上但没被消费，兜底广播焦点按钮的 OnClicked。
	if (Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		if (APlayerController* PC = OwnerController.Get())
		{
			if (HasKeyboardFocus())
			{
				const int32 Index = (TabButtons.IsValidIndex(CurrentTab) && TabButtons[CurrentTab])
					? CurrentTab
					: (TabButtons.Num() > 0 ? 0 : INDEX_NONE);
				if (Index != INDEX_NONE)
				{
					TabButtons[Index]->SetUserFocus(PC);
					return FReply::Handled();
				}
			}
		}
		if (UMenuNavigationLibrary::PressFocusedButton(this))
		{
			return FReply::Handled();
		}
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UPlayerMenuWidget::OnCloseClicked()
{
	Close();
}

UShopScreenWidget* UPlayerMenuWidget::GetShopPage()
{
	if (IsValid(ShopPage))
	{
		return ShopPage;
	}
	APlayerController* PC = OwnerController.Get();
	return PC ? UShopScreenWidget::GetOrCreateForPlayer(PC, OwnerPawn.Get()) : nullptr;
}

UShopGrowthWidget* UPlayerMenuWidget::GetGrowthPage()
{
	APlayerController* PC = OwnerController.Get();
	if (IsValid(GrowthPage) || !PC)
	{
		return GrowthPage;
	}
	GrowthPage = UShopGrowthWidget::FindForPlayer(PC);
	return GrowthPage;
}
