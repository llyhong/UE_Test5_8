#include "UI/ShopGrowthWidget.h"
#include "Game/ShopGrowth.h"
#include "Game/BaseGameInstance.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "MySaveGame.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"

namespace
{
	const FLinearColor Paper = FLinearColor(FColor::FromHex(TEXT("FFF9E7")));
	const FLinearColor InnerPaper = FLinearColor(FColor::FromHex(TEXT("FFF6E5")));
	const FLinearColor CardPaper = FLinearColor(FColor::FromHex(TEXT("FFFAEE")));
	const FLinearColor Ink = FLinearColor(FColor::FromHex(TEXT("6B4A28")));
	const FLinearColor TitleInk = FLinearColor(FColor::FromHex(TEXT("75512C")));
	const FLinearColor SubInk = FLinearColor(FColor::FromHex(TEXT("966C43")));
	const FLinearColor Green = FLinearColor(FColor::FromHex(TEXT("527C32")));
	const FLinearColor Clay = FLinearColor(FColor::FromHex(TEXT("AF6B1B")));
	const FLinearColor Gold = FLinearColor(FColor::FromHex(TEXT("D4AA60")));
	const FLinearColor GoldDeep = FLinearColor(FColor::FromHex(TEXT("C6862A")));
	const FLinearColor Amber = FLinearColor(FColor::FromHex(TEXT("F6C74E")));
	const FLinearColor GoldLight = FLinearColor(FColor::FromHex(TEXT("FFE7A6")));
	const FLinearColor GoldSoft = FLinearColor(FColor::FromHex(TEXT("FFF0CE")));
	const FLinearColor Muted = FLinearColor(FColor::FromHex(TEXT("988D7C")));
	const FLinearColor FadedGold = FLinearColor(FColor::FromHex(TEXT("E3DACB")));
	const FLinearColor LockedFill = FLinearColor(FColor::FromHex(TEXT("F7F3EA")));
	const FLinearColor LockedRim = FLinearColor(FColor::FromHex(TEXT("E6DFD2")));
	const FLinearColor InnerRim = FLinearColor(FColor::FromHex(TEXT("E4C68A")));
	constexpr float ChapterWidth = 402.f;
	constexpr float NodeSize = 132.f;

	UCanvasPanelSlot* Place(UCanvasPanel* Canvas, UWidget* Widget, FAnchors Anchors,
		FVector2D Position, FVector2D Size, FVector2D Alignment = FVector2D::ZeroVector)
	{
		auto* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetAnchors(Anchors);
		Slot->SetAlignment(Alignment);
		Slot->SetPosition(Position);
		Slot->SetSize(Size);
		return Slot;
	}

	UTextBlock* Line(UWidgetTree* Tree, const FString& Text, int32 Size, FLinearColor Color, bool bBold = false)
	{
		auto* Block = Tree->ConstructWidget<UTextBlock>();
		Block->SetText(FText::FromString(Text));
		Block->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size));
		Block->SetColorAndOpacity(FSlateColor(Color));
		return Block;
	}

	void StyleButton(UButton* Button, FLinearColor Face, FMargin Padding)
	{
		FButtonStyle Style = Button->GetStyle();
		Style.SetNormal(FSlateRoundedBoxBrush(Face, 9, Gold, 1));
		Style.SetHovered(FSlateRoundedBoxBrush(GoldSoft, 9, GoldDeep, 1));
		Style.SetPressed(FSlateRoundedBoxBrush(Amber, 9));
		Style.SetNormalPadding(Padding);
		Style.SetPressedPadding(Padding);
		Button->SetStyle(Style);
	}

	FSlateBrush TextureBrush(UTexture2D* Texture, float Size)
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture);
		Brush.ImageSize = FVector2D(Size, Size);
		return Brush;
	}

	TMap<TWeakObjectPtr<const APlayerController>, TWeakObjectPtr<UShopGrowthWidget>> PlayerBooks;

	UShopGrowthWidget* ForPlayer(const APlayerController* Player)
	{
		const auto* Book = PlayerBooks.Find(Player);
		return Book ? Book->Get() : nullptr;
	}
}

void UShopGrowthWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (const auto* Player = GetOwningPlayer()) PlayerBooks.Add(Player, this);
}

void UShopGrowthWidget::NativeDestruct()
{
	if (const auto* Player = GetOwningPlayer(); ForPlayer(Player) == this) PlayerBooks.Remove(Player);
	Super::NativeDestruct();
}

void UShopGrowthWidget::Toggle(APlayerController* Player)
{
	if (Player && ShopGrowth::Read(Player))
		if (auto* Book = ForPlayer(Player)) Book->ToggleBook();
}

void UShopGrowthWidget::CloseForPlayer(APlayerController* Player)
{
	if (auto* Book = ForPlayer(Player); Book && Book->bOpen)
	{
		// 托管时连同统一菜单一起关掉
		if (Book->bHosted)
		{
			if (Book->HostCloseHandler) Book->HostCloseHandler();
		}
		else
		{
			Book->ToggleBook();
		}
	}
}

bool UShopGrowthWidget::IsOpenForPlayer(const APlayerController* Player)
{
	const auto* Book = ForPlayer(Player);
	return Book && Book->bOpen;
}

UShopGrowthWidget* UShopGrowthWidget::FindForPlayer(const APlayerController* Player)
{
	return ForPlayer(Player);
}

void UShopGrowthWidget::SetHostedMode(bool bInHosted)
{
	if (bHosted == bInHosted) return;
	bHosted = bInHosted;
	ApplyPanelAnchors();
	ApplyHostedChrome();
}

void UShopGrowthWidget::ApplyHostedChrome()
{
	// 背景模糊 / 薄纱 / 面板投影都只在界面真正打开时出现（本控件在关卡开始就被挂进视口）
	const ESlateVisibility BgVisibility = bOpen ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (WidgetTree)
	{
		// 模糊层 / 投影不单独存成员（避免动头文件反射布局），按名字在 WidgetTree 里取
		if (UBackgroundBlur* Blur = Cast<UBackgroundBlur>(WidgetTree->FindWidget(TEXT("GrowthBackdropBlur"))))
		{
			Blur->SetVisibility(BgVisibility);
		}
		if (UBorder* Shadow = Cast<UBorder>(WidgetTree->FindWidget(TEXT("GrowthPanelShadow"))))
		{
			Shadow->SetVisibility(BgVisibility);
		}
	}
	if (Backdrop) Backdrop->SetVisibility(BgVisibility);
	if (Panel) Panel->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	// 纪念章提示面板由打章流程自己控制显隐，关界面时统一收掉即可
	if (StampPanel && !bOpen) StampPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (CloseButton) CloseButton->SetVisibility(bHosted ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
}

void UShopGrowthWidget::ApplyPanelAnchors()
{
	if (!Panel) return;
	if (auto* PanelSlot = Cast<UCanvasPanelSlot>(Panel->Slot))
	{
		// 固定成商城同款：1600x900 设计坐标系里的 (100,170) / 1400x656
		PanelSlot->SetAnchors(FAnchors(0.f, 0.f));
		PanelSlot->SetAlignment(FVector2D::ZeroVector);
		PanelSlot->SetPosition(FVector2D(100.f, 170.f));
		PanelSlot->SetSize(FVector2D(1400.f, 656.f));
	}
}

void UShopGrowthWidget::SetHostedVisible(bool bVisible)
{
	if (!Panel) return;
	if (!bVisible)
	{
		bOpen = false;
		Panel->SetVisibility(ESlateVisibility::Collapsed);
		ApplyHostedChrome();
		return;
	}
	if (!ShopGrowth::Read(this)) return;
	const auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (GI && GI->businessSimulation && GI->businessSimulation->TimeSystem &&
		GI->businessSimulation->TimeSystem->IsEndOfDayReached()) return;
	bOpen = true;
	ShowRoute();
	bLocateChapter = true;
	bAnimateScroll = false;
	Panel->SetVisibility(ESlateVisibility::Visible);
	ApplyHostedChrome();
	Refresh();
}

void UShopGrowthWidget::Stamp(UWorld* World, const FText& Title)
{
	for (auto It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (auto* Player = It->Get(); Player && Player->IsLocalController())
			if (auto* Book = ForPlayer(Player)) Book->PendingStamps.Add(Title);
	}
}

TSharedRef<SWidget> UShopGrowthWidget::RebuildWidget()
{
	if (WidgetTree->RootWidget) return Super::RebuildWidget();
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SetIsFocusable(true);
	StarTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/_Demo/Textures/UI/T_YellowStar.T_YellowStar"));
	const TCHAR* RewardPaths[] = {
		TEXT("/Game/_Demo/Textures/ICON/T_UI_Badge_Pot.T_UI_Badge_Pot"),
		TEXT("/Game/_Demo/Textures/ICON/T_UI_Notebook.T_UI_Notebook"),
		TEXT("/Game/_Demo/Textures/ICON/T_UI_ChefHat.T_UI_ChefHat"),
		TEXT("/Game/_Demo/Textures/UI/T_YellowStar.T_YellowStar")
	};
	for (const TCHAR* Path : RewardPaths) RewardIcons.Add(LoadObject<UTexture2D>(nullptr, Path));

	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	// 背景：与商城一致 —— 实时模糊 + 奶油薄纱（都放在最底层且不拦截点击）
	UBackgroundBlur* Blur = WidgetTree->ConstructWidget<UBackgroundBlur>(UBackgroundBlur::StaticClass(), TEXT("GrowthBackdropBlur"));
	Blur->SetBlurStrength(14.f);
	Blur->SetApplyAlphaToBlur(false);
	Blur->SetPadding(FMargin(0.f));
	Blur->SetHorizontalAlignment(HAlign_Fill);
	Blur->SetVerticalAlignment(VAlign_Fill);
	// 默认关闭：本控件在关卡开始就被挂进视口，未打开界面时不能留下任何可见层
	Blur->SetVisibility(ESlateVisibility::Collapsed);
	auto* BlurSlot = Root->AddChildToCanvas(Blur);
	BlurSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	BlurSlot->SetOffsets(FMargin(0.f));

	Backdrop = WidgetTree->ConstructWidget<UBorder>();
	Backdrop->SetBrushColor(FLinearColor(0.99f, 0.94f, 0.83f, 0.30f));
	Backdrop->SetVisibility(ESlateVisibility::Collapsed);
	auto* BackdropSlot = Root->AddChildToCanvas(Backdrop);
	BackdropSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	BackdropSlot->SetOffsets(FMargin(0.f));

	StampPanel = WidgetTree->ConstructWidget<UBorder>();
	StampPanel->SetBrush(FSlateRoundedBoxBrush(Clay, 10.f, Gold, 2.f));
	StampPanel->SetPadding(FMargin(16, 8));
	StampText = Line(WidgetTree, TEXT(""), 17, Paper, true);
	StampPanel->SetContent(StampText);
	auto* StampSlot = Root->AddChildToCanvas(StampPanel);
	StampSlot->SetAnchors(FAnchors(0, 1));
	StampSlot->SetAlignment(FVector2D(0, 1));
	StampSlot->SetAutoSize(true);
	StampSlot->SetPosition(FVector2D(18, -64));
	StampPanel->SetVisibility(ESlateVisibility::Collapsed);

	// 与商城相同的 1600x900 设计坐标系，面板位置 / 大小也照抄商城
	auto* ScreenFit = WidgetTree->ConstructWidget<UScaleBox>();
	ScreenFit->SetStretch(EStretch::ScaleToFit);
	auto* FitSlot = Root->AddChildToCanvas(ScreenFit);
	FitSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	FitSlot->SetOffsets(FMargin(0.f));
	auto* DesignSize = WidgetTree->ConstructWidget<USizeBox>();
	DesignSize->SetWidthOverride(1600.f);
	DesignSize->SetHeightOverride(900.f);
	ScreenFit->SetContent(DesignSize);
	auto* DesignCanvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	DesignSize->SetContent(DesignCanvas);

	// 投影 + 面板：与商城主面板同一位置、同一尺寸
	// 投影必须跟面板一起显隐，否则界面没打开时屏幕上会残留一块半透明矩形
	auto* PanelShadow = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GrowthPanelShadow"));
	PanelShadow->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.651f, 0.506f, 0.310f).CopyWithNewOpacity(0.35f), 29.f));
	PanelShadow->SetVisibility(ESlateVisibility::Collapsed);
	Place(DesignCanvas, PanelShadow, FAnchors(0.f, 0.f), FVector2D(104.f, 178.f), FVector2D(1400.f, 656.f));

	Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrush(FSlateRoundedBoxBrush(Paper, 28.f, Gold, 3));
	Panel->SetPadding(FMargin(8));
	DesignCanvas->AddChildToCanvas(Panel);
	ApplyPanelAnchors();
	auto* Inset = WidgetTree->ConstructWidget<UBorder>();
	Inset->SetBrush(FSlateRoundedBoxBrush(InnerPaper, 22, InnerRim, 1.5f));
	Inset->SetPadding(FMargin(24, 12));
	Panel->SetContent(Inset);
	// Design the page at one size and scale it down uniformly so small screens keep the mockup proportions.
	auto* Fit = WidgetTree->ConstructWidget<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit);
	Fit->SetStretchDirection(EStretchDirection::DownOnly);
	auto* Design = WidgetTree->ConstructWidget<USizeBox>();
	Design->SetWidthOverride(1620);
	Design->SetHeightOverride(880);
	Fit->SetContent(Design);
	Inset->SetContent(Fit);
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Design->SetContent(Column);

	auto* HeaderSize = WidgetTree->ConstructWidget<USizeBox>();
	HeaderSize->SetHeightOverride(88);
	Column->AddChildToVerticalBox(HeaderSize);
	auto* Header = WidgetTree->ConstructWidget<UCanvasPanel>();
	HeaderSize->SetContent(Header);
	auto* Title = WidgetTree->ConstructWidget<UBorder>();
	Title->SetBrush(FSlateRoundedBoxBrush(Amber, 24, GoldDeep, 4));
	Title->SetPadding(FMargin(34, 6));
	Title->SetContent(Line(WidgetTree, TEXT("小店成长路线"), 36, TitleInk));
	Place(Header, Title, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D(0.5f))->SetAutoSize(true);

	auto* CountBadge = WidgetTree->ConstructWidget<UBorder>();
	CountBadge->SetBrush(FSlateRoundedBoxBrush(CardPaper, 20, InnerRim, 1.5f));
	CountBadge->SetPadding(FMargin(12, 5));
	auto* ChipRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (StarTexture)
	{
		auto* ChipStar = WidgetTree->ConstructWidget<UImage>();
		ChipStar->SetBrush(TextureBrush(StarTexture, 18));
		auto* StarSize = WidgetTree->ConstructWidget<USizeBox>();
		StarSize->SetWidthOverride(18);
		StarSize->SetHeightOverride(18);
		StarSize->SetContent(ChipStar);
		ChipRow->AddChildToHorizontalBox(StarSize)->SetVerticalAlignment(VAlign_Center);
	}
	ChapterCount = Line(WidgetTree, TEXT(""), 16, TitleInk, true);
	auto* CountSlot = ChipRow->AddChildToHorizontalBox(ChapterCount);
	CountSlot->SetPadding(FMargin(6, 0, 0, 0));
	CountSlot->SetVerticalAlignment(VAlign_Center);
	CountBadge->SetContent(ChipRow);
	Place(Header, CountBadge, FAnchors(1, 0.5f), FVector2D(-118, 0), FVector2D::ZeroVector, FVector2D(1, 0.5f))->SetAutoSize(true);

	CloseButton = WidgetTree->ConstructWidget<UButton>();
	StyleButton(CloseButton, CardPaper, FMargin(12, 5));
	CloseButton->SetContent(Line(WidgetTree, TEXT("关闭  ×"), 16, Ink, true));
	CloseButton->OnClicked.AddDynamic(this, &UShopGrowthWidget::ToggleBook);
	Place(Header, CloseButton, FAnchors(1, 0.5f), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D(1, 0.5f))->SetAutoSize(true);

	Summary = Line(WidgetTree, TEXT("每一颗星，都是小店走过的脚印"), 18, SubInk);
	Summary->SetJustification(ETextJustify::Center);
	Column->AddChildToVerticalBox(Summary)->SetPadding(FMargin(0, 2, 0, 10));

	Route = WidgetTree->ConstructWidget<UScrollBox>();
	Route->SetOrientation(Orient_Horizontal);
	Route->SetClipping(EWidgetClipping::ClipToBounds);
	Route->SetAllowOverscroll(false);
	Route->SetAlwaysShowScrollbar(false);
	Route->SetAlwaysShowScrollbarTrack(false);
	Route->SetScrollBarVisibility(ESlateVisibility::Collapsed);
	Route->SetScrollbarThickness(FVector2D(10, 10));
	Route->OnUserScrolled.AddDynamic(this, &UShopGrowthWidget::OnRouteScrolled);
	FScrollBoxStyle ScrollStyle = Route->GetWidgetStyle();
	ScrollStyle.SetLeftShadowBrush(FSlateNoResource()).SetRightShadowBrush(FSlateNoResource());
	Route->SetWidgetStyle(ScrollStyle);
	FScrollBarStyle BarStyle = Route->GetWidgetBarStyle();
	BarStyle.SetHorizontalBackgroundImage(FSlateRoundedBoxBrush(FadedGold, 5));
	BarStyle.SetNormalThumbImage(FSlateRoundedBoxBrush(Gold, 5));
	BarStyle.SetHoveredThumbImage(FSlateRoundedBoxBrush(Amber, 5));
	BarStyle.SetDraggedThumbImage(FSlateRoundedBoxBrush(Amber, 5));
	Route->SetWidgetBarStyle(BarStyle);
	Column->AddChildToVerticalBox(Route)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	auto* Track = WidgetTree->ConstructWidget<UHorizontalBox>();
	CastChecked<UScrollBoxSlot>(Route->AddChild(Track))->SetPadding(FMargin(20, 0));

	for (int32 Index = 0; Index < 4; ++Index)
	{
		auto* Segment = WidgetTree->ConstructWidget<USizeBox>();
		Segment->SetWidthOverride(ChapterWidth);
		RouteSegments.Add(Segment);
		Track->AddChildToHorizontalBox(Segment)->SetVerticalAlignment(VAlign_Fill);
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		Segment->SetContent(Canvas);
		auto* Trail = WidgetTree->ConstructWidget<UCanvasPanel>();
		Trail->SetVisibility(ESlateVisibility::HitTestInvisible);
		auto* TrailSlot = Canvas->AddChildToCanvas(Trail);
		TrailSlot->SetAnchors(FAnchors(0, 0, 1, 1));
		TrailSlot->SetOffsets(FMargin(0));
		ChapterTrails.Add(Trail);
		auto AddDot = [this, Trail](FVector2D Location, FVector2D Size, FLinearColor Tint)
		{
			auto* Dot = WidgetTree->ConstructWidget<UBorder>();
			Dot->SetBrush(FSlateRoundedBoxBrush(Tint, FMath::Min(Size.X, Size.Y) * 0.5));
			Place(Trail, Dot, FAnchors(Location.X / ChapterWidth, 0.5f), FVector2D(0, Location.Y), Size);
		};
		for (int32 Dash = 0; Dash < 25; ++Dash)
			AddDot(FVector2D(Dash * 16, 0), FVector2D(9, 2.5f), Gold);
		for (const int32 X : {25, 73, 121, 267, 315, 363})
		{
			const int32 Y = (X / 24) % 4 == 1 ? -19 : -9;
			for (const FVector2D Toe : {FVector2D(-10, -4), FVector2D(-1, -9), FVector2D(8, -4)})
				AddDot(FVector2D(X, Y) + Toe, FVector2D(6.5f, 8), Gold);
			AddDot(FVector2D(X - 6, Y + 3), FVector2D(16, 12), Gold);
		}

		auto* Halo = WidgetTree->ConstructWidget<UBorder>();
		Halo->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.965f, 0.78f, 0.30f, 0.30f), 88));
		Halo->SetVisibility(ESlateVisibility::Collapsed);
		Place(Canvas, Halo, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(NodeSize + 56), FVector2D(0.5f));
		ChapterHalos.Add(Halo);

		auto* Marker = WidgetTree->ConstructWidget<UBorder>();
		Marker->SetBrush(FSlateRoundedBoxBrush(Amber, 14, FLinearColor(FColor::FromHex(TEXT("E0AA40"))), 1.5f));
		Marker->SetPadding(FMargin(12, 4));
		Marker->SetContent(Line(WidgetTree, TEXT("当前阶段"), 14, TitleInk, true));
		Marker->SetVisibility(ESlateVisibility::Collapsed);
		Place(Canvas, Marker, FAnchors(0.5f, 0.5f), FVector2D(0, Index % 2 ? -84 : 84),
			FVector2D::ZeroVector, FVector2D(0.5f, Index % 2 ? 1 : 0))->SetAutoSize(true);
		ChapterMarkers.Add(Marker);

		auto* Node = WidgetTree->ConstructWidget<UBorder>();
		Node->SetHorizontalAlignment(HAlign_Center);
		Node->SetVerticalAlignment(VAlign_Center);
		auto* SymbolBox = WidgetTree->ConstructWidget<UCanvasPanel>();
		Node->SetContent(SymbolBox);
		auto* Symbol = Line(WidgetTree, TEXT(""), 46, Green, true);
		Place(SymbolBox, Symbol, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D(0.5f))->SetAutoSize(true);
		ChapterSymbols.Add(Symbol);
		auto* Star = WidgetTree->ConstructWidget<UImage>();
		if (StarTexture) Star->SetBrush(TextureBrush(StarTexture, 78));
		Star->SetVisibility(ESlateVisibility::Collapsed);
		Place(SymbolBox, Star, FAnchors(0.5f, 0.5f), FVector2D(0, -1), FVector2D(78), FVector2D(0.5f));
		ChapterStars.Add(Star);
		auto* Lock = WidgetTree->ConstructWidget<UCanvasPanel>();
		Place(SymbolBox, Lock, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(36, 40), FVector2D(0.5f));
		auto AddLockPart = [this, Lock](FVector2D Location, FVector2D Size, const FSlateRoundedBoxBrush& Brush)
		{
			auto* Piece = WidgetTree->ConstructWidget<UBorder>();
			Piece->SetBrush(Brush);
			Place(Lock, Piece, FAnchors(0, 0), Location, Size);
		};
		AddLockPart(FVector2D(7, 1), FVector2D(22, 27), FSlateRoundedBoxBrush(FLinearColor::Transparent, 11, Muted, 3.5f));
		AddLockPart(FVector2D(2, 15), FVector2D(32, 22), FSlateRoundedBoxBrush(Muted, 6));
		AddLockPart(FVector2D(16, 23), FVector2D(4, 7), FSlateRoundedBoxBrush(CardPaper, 2));
		ChapterLocks.Add(Lock);
		Place(Canvas, Node, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(NodeSize), FVector2D(0.5f));
		ChapterNodes.Add(Node);

		auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
		Scale->SetStretch(EStretch::ScaleToFit);
		Scale->SetStretchDirection(EStretchDirection::DownOnly);
		auto* CardSlot = Canvas->AddChildToCanvas(Scale);
		CardSlot->SetAnchors(Index % 2 ? FAnchors(0, 0.5f, 1, 1) : FAnchors(0, 0, 1, 0.5f));
		CardSlot->SetOffsets(Index % 2 ? FMargin(10, 86, 10, 1) : FMargin(10, 1, 10, 86));
		auto* CardSize = WidgetTree->ConstructWidget<USizeBox>();
		CardSize->SetWidthOverride(368);
		CardSize->SetMinDesiredHeight(176);
		RouteCardSizes.Add(CardSize);
		Scale->SetContent(CardSize);
		auto* ScaleSlot = CastChecked<UScaleBoxSlot>(CardSize->Slot);
		ScaleSlot->SetHorizontalAlignment(HAlign_Center);
		ScaleSlot->SetVerticalAlignment(Index % 2 ? VAlign_Top : VAlign_Bottom);
		auto* Card = WidgetTree->ConstructWidget<UBorder>();
		Card->SetPadding(FMargin(16, 11));
		CardSize->SetContent(Card);
		auto* CardColumn = WidgetTree->ConstructWidget<UVerticalBox>();
		Card->SetContent(CardColumn);

		auto* Heading = WidgetTree->ConstructWidget<UHorizontalBox>();
		auto* NumPill = WidgetTree->ConstructWidget<UBorder>();
		NumPill->SetBrush(FSlateRoundedBoxBrush(GoldSoft, 12, InnerRim, 1));
		NumPill->SetPadding(FMargin(10, 2));
		auto* NumText = Line(WidgetTree, FString::Printf(TEXT("0%d"), Index + 1), 14, Clay, true);
		NumPill->SetContent(NumText);
		Heading->AddChildToHorizontalBox(NumPill)->SetVerticalAlignment(VAlign_Center);
		auto* Name = Line(WidgetTree, ShopGrowth::ChapterName(Index), 26, TitleInk, true);
		Heading->AddChildToHorizontalBox(Name)->SetPadding(FMargin(10, 0, 0, 0));
		CastChecked<UHorizontalBoxSlot>(Name->Slot)->SetVerticalAlignment(VAlign_Center);
		CardColumn->AddChildToVerticalBox(Heading)->SetPadding(FMargin(0, 0, 0, 4));

		auto* Description = Line(WidgetTree, TEXT(""), 16, Ink);
		Description->SetWrapTextAt(327);
		auto* DescriptionSlot = CardColumn->AddChildToVerticalBox(Description);
		DescriptionSlot->SetPadding(FMargin(0, 0, 0, 4));
		DescriptionSlot->SetVerticalAlignment(VAlign_Top);

		auto* Meter = WidgetTree->ConstructWidget<UProgressBar>();
		FProgressBarStyle MeterStyle = Meter->GetWidgetStyle();
		MeterStyle.SetBackgroundImage(FSlateRoundedBoxBrush(FadedGold, 4));
		MeterStyle.SetFillImage(FSlateRoundedBoxBrush(Amber, 4));
		Meter->SetWidgetStyle(MeterStyle);
		auto* MeterSize = WidgetTree->ConstructWidget<USizeBox>();
		MeterSize->SetHeightOverride(9);
		MeterSize->SetContent(Meter);
		CardColumn->AddChildToVerticalBox(MeterSize)->SetPadding(FMargin(0, 2, 0, 0));

		auto* ChipRowCard = WidgetTree->ConstructWidget<UHorizontalBox>();
		auto* RewardChip = WidgetTree->ConstructWidget<UBorder>();
		RewardChip->SetBrush(FSlateRoundedBoxBrush(GoldSoft, 14, InnerRim, 1));
		RewardChip->SetPadding(FMargin(9, 3));
		RewardChip->SetHorizontalAlignment(HAlign_Left);
		auto* ChipContent = WidgetTree->ConstructWidget<UHorizontalBox>();
		auto* RewardIcon = WidgetTree->ConstructWidget<UImage>();
		if (RewardIcons.IsValidIndex(Index) && RewardIcons[Index])
			RewardIcon->SetBrush(TextureBrush(RewardIcons[Index], 20));
		auto* RewardIconSize = WidgetTree->ConstructWidget<USizeBox>();
		RewardIconSize->SetWidthOverride(20);
		RewardIconSize->SetHeightOverride(20);
		RewardIconSize->SetContent(RewardIcon);
		ChipContent->AddChildToHorizontalBox(RewardIconSize)->SetVerticalAlignment(VAlign_Center);
		auto* RewardText = Line(WidgetTree, TEXT(""), 15, Ink);
		ChipContent->AddChildToHorizontalBox(RewardText)->SetPadding(FMargin(6, 0, 0, 0));
		CastChecked<UHorizontalBoxSlot>(RewardText->Slot)->SetVerticalAlignment(VAlign_Center);
		RewardChip->SetContent(ChipContent);
		ChipRowCard->AddChildToHorizontalBox(RewardChip)->SetVerticalAlignment(VAlign_Center);
		ChipRowCard->AddChildToHorizontalBox(Line(WidgetTree, TEXT(""), 2, Ink));
		CardColumn->AddChildToVerticalBox(ChipRowCard)->SetPadding(FMargin(0, 5, 0, 0));

		auto* Status = Line(WidgetTree, TEXT(""), 15, Clay, true);
		CardColumn->AddChildToVerticalBox(Status)->SetPadding(FMargin(0, 5, 0, 0));

		ChapterCards.Add(Card);
		ChapterNumPills.Add(NumPill);
		ChapterNums.Add(NumText);
		ChapterNameTexts.Add(Name);
		Chapters.Add(Description);
		ChapterRewardChips.Add(RewardChip);
		ChapterRewardIcons.Add(RewardIcon);
		ChapterRewardTexts.Add(RewardText);
		ChapterStatus.Add(Status);
		ChapterBars.Add(Meter);
	}

	auto* Controls = WidgetTree->ConstructWidget<UHorizontalBox>();
	RouteControls = Controls;
	auto* ControlsSlot = Column->AddChildToVerticalBox(Controls);
	ControlsSlot->SetHorizontalAlignment(HAlign_Center);
	ControlsSlot->SetPadding(FMargin(0, 6, 0, 4));
	auto AddNavButton = [this](UHorizontalBox* Row, const TCHAR* Label, void (UShopGrowthWidget::*Handler)(), FName Method)
	{
		auto* Button = WidgetTree->ConstructWidget<UButton>();
		StyleButton(Button, CardPaper, FMargin(13, 1));
		Button->SetContent(Line(WidgetTree, Label, 19, TitleInk, true));
		Button->OnClicked.__Internal_AddDynamic(this, Handler, Method);
		Row->AddChildToHorizontalBox(Button)->SetVerticalAlignment(VAlign_Center);
	};
	AddNavButton(Controls, TEXT("‹"), &UShopGrowthWidget::PreviousChapter, TEXT("PreviousChapter"));
	auto* HintSlot = Controls->AddChildToHorizontalBox(Line(WidgetTree, TEXT("按住拖动浏览 · 滚轮 / ← → 切换阶段"), 15, SubInk));
	HintSlot->SetPadding(FMargin(14, 0));
	HintSlot->SetVerticalAlignment(VAlign_Center);
	AddNavButton(Controls, TEXT("›"), &UShopGrowthWidget::NextChapter, TEXT("NextChapter"));

	auto* Tabs = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Tabs)->SetHorizontalAlignment(HAlign_Center);
	auto AddTab = [this](UHorizontalBox* Row, const TCHAR* Label, void (UShopGrowthWidget::*Handler)(), FName Method)
	{
		auto* Button = WidgetTree->ConstructWidget<UButton>();
		StyleButton(Button, CardPaper, FMargin(14, 4));
		Button->SetContent(Line(WidgetTree, Label, 16, Ink, true));
		Button->OnClicked.__Internal_AddDynamic(this, Handler, Method);
		Row->AddChildToHorizontalBox(Button)->SetPadding(FMargin(4, 0));
	};
	AddTab(Tabs, TEXT("成长路线"), &UShopGrowthWidget::ShowRoute, TEXT("ShowRoute"));
	AddTab(Tabs, TEXT("纪念章与招牌"), &UShopGrowthWidget::ShowJournal, TEXT("ShowJournal"));

	Column->AddChildToVerticalBox(Line(WidgetTree, TEXT("成长目标：今日营业额 · 新品研发 · 四星口碑"), 14, Muted))
		->SetPadding(FMargin(4, 2, 4, 2));

	auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	Journal = Scroll;
	Journal->SetVisibility(ESlateVisibility::Collapsed);
	auto* ScrollSlot = Column->AddChildToVerticalBox(Scroll);
	ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ScrollSlot->SetPadding(FMargin(0, 10, 0, 0));
	auto* Pages = WidgetTree->ConstructWidget<UVerticalBox>();
	Scroll->AddChild(Pages);

	auto AddLine = [&](const FString& Text, int32 Size, FLinearColor Color, bool bBold = false)
	{
		UTextBlock* Block = Line(WidgetTree, Text, Size, Color, bBold);
		Block->SetAutoWrapText(true);
		Pages->AddChildToVerticalBox(Block)->SetPadding(FMargin(3, 5));
		return Block;
	};
	NameBox = WidgetTree->ConstructWidget<UEditableTextBox>();
	NameBox->SetForegroundColor(Ink);
	NameBox->SetHintText(FText::FromString(TEXT("给招牌写上店名，按 Enter 保存（最多 12 字）")));
	NameBox->OnTextCommitted.AddDynamic(this, &UShopGrowthWidget::CommitName);
	Pages->AddChildToVerticalBox(NameBox)->SetPadding(FMargin(3, 4));
	AddLine(TEXT("纪念章"), 19, Clay, true);
	for (int32 Index = 0; Index < 3; ++Index) Achievements.Add(AddLine(TEXT(""), 15, Ink));

	Panel->SetVisibility(ESlateVisibility::Collapsed);
	ApplyHostedChrome();
	ShowRoute();
	return Super::RebuildWidget();
}

void UShopGrowthWidget::ToggleBook()
{
	auto* Player = GetOwningPlayer();
	if (!Panel || !Player || !ShopGrowth::Read(this)) return;
	// 托管给统一菜单时，本页不再自己开关，统一交给菜单
	if (bHosted)
	{
		if (HostCloseHandler) HostCloseHandler();
		return;
	}
	const auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!bOpen && GI && GI->businessSimulation && GI->businessSimulation->TimeSystem &&
		GI->businessSimulation->TimeSystem->IsEndOfDayReached()) return;
	bOpen = !bOpen;
	Panel->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	ApplyHostedChrome();
	if (bOpen)
	{
		ShowRoute();
		bLocateChapter = true;
		bAnimateScroll = false;
		bPreviousCursor = Player->bShowMouseCursor;
		Player->bShowMouseCursor = true;
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetHideCursorDuringCapture(false);
		Player->SetInputMode(Mode);
		SetUserFocus(Player);
		Refresh();
	}
	else
	{
		bDragging = false;
		Player->bShowMouseCursor = bPreviousCursor;
		Player->SetInputMode(FInputModeGameOnly());
	}
}

void UShopGrowthWidget::ShowRoute()
{
	Route->SetVisibility(ESlateVisibility::Visible);
	RouteControls->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Journal->SetVisibility(ESlateVisibility::Collapsed);
}

void UShopGrowthWidget::ShowJournal()
{
	Route->SetVisibility(ESlateVisibility::Collapsed);
	RouteControls->SetVisibility(ESlateVisibility::Collapsed);
	Journal->SetVisibility(ESlateVisibility::Visible);
}

void UShopGrowthWidget::MoveRoute(int32 Direction)
{
	if (!Route || !Route->IsVisible()) return;
	const float Start = bAnimateScroll ? ScrollTarget : Route->GetScrollOffset();
	ScrollTarget = FMath::Clamp(Start + Direction * RouteStep, 0.f, Route->GetScrollOffsetOfEnd());
	bAnimateScroll = true;
}

void UShopGrowthWidget::PreviousChapter() { MoveRoute(-1); }
void UShopGrowthWidget::NextChapter() { MoveRoute(1); }

void UShopGrowthWidget::OnRouteScrolled(float Offset)
{
	bLocateChapter = false;
	bAnimateScroll = false;
}

FReply UShopGrowthWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	const FKey Key = KeyEvent.GetKey();
	if (bOpen && Route->IsVisible() && (Key == EKeys::Left || Key == EKeys::Right
		|| Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Right))
	{
		MoveRoute(Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left ? -1 : 1);
		return FReply::Handled();
	}
	if (bOpen && (Key == EKeys::Escape || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_FaceButton_Right
		|| (Key == EKeys::J && !NameBox->HasKeyboardFocus())))
	{
		ToggleBook();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, KeyEvent);
}

FReply UShopGrowthWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (bOpen && Route->IsVisible() && Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const FGeometry& Track = Route->GetCachedGeometry();
		const FVector2D Local = Track.AbsoluteToLocal(Event.GetScreenSpacePosition());
		if (Local.X >= 0 && Local.X < Track.GetLocalSize().X && Local.Y >= 0 && Local.Y < Track.GetLocalSize().Y - 18)
		{
			Route->EndInertialScrolling();
			bDragging = true;
			bLocateChapter = false;
			bAnimateScroll = false;
			return FReply::Handled().CaptureMouse(TakeWidget());
		}
	}
	return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

FReply UShopGrowthWidget::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDragging) return Super::NativeOnMouseMove(Geometry, Event);
	const FGeometry& Track = Route->GetCachedGeometry();
	const double Delta = Track.AbsoluteToLocal(Event.GetScreenSpacePosition()).X -
		Track.AbsoluteToLocal(Event.GetLastScreenSpacePosition()).X;
	Route->SetScrollOffset(FMath::Clamp(Route->GetScrollOffset() - Delta, 0., double(Route->GetScrollOffsetOfEnd())));
	return FReply::Handled();
}

FReply UShopGrowthWidget::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDragging || Event.GetEffectingButton() != EKeys::LeftMouseButton)
		return Super::NativeOnMouseButtonUp(Geometry, Event);
	bDragging = false;
	return FReply::Handled().ReleaseMouseCapture();
}

void UShopGrowthWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	bDragging = false;
	Super::NativeOnMouseCaptureLost(Event);
}

void UShopGrowthWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (bOpen && Route->IsVisible())
	{
		const float ViewWidth = Route->GetCachedGeometry().GetLocalSize().X;
		if (ViewWidth > 0)
		{
			const float Step = FMath::Max(330.f, (ViewWidth - 56.f) / 4.f);
			if (!FMath::IsNearlyEqual(RouteStep, Step, 1.f))
			{
				RouteStep = Step;
				const float CardWidthOverride = FMath::Clamp(RouteStep - 24.f, 320.f, 440.f);
				for (int32 Index = 0; Index < RouteSegments.Num(); ++Index)
				{
					RouteSegments[Index]->SetWidthOverride(RouteStep);
					RouteCardSizes[Index]->SetWidthOverride(CardWidthOverride);
					Chapters[Index]->SetWrapTextAt(CardWidthOverride - 30.f);
				}
			}
			else if (bLocateChapter)
			{
				const FShopGrowth* Growth = ShopGrowth::Read(this);
				const int32 Current = Growth ? FMath::Min(3, Growth->ChapterDays.Num()) : 0;
				Route->SetScrollOffset(FMath::Clamp(20.f + (Current + 0.5f) * RouteStep - ViewWidth * 0.5f, 0.f,
					Route->GetScrollOffsetOfEnd()));
				bLocateChapter = false;
			}
			else if (bAnimateScroll)
			{
				const float Offset = FMath::FInterpTo(Route->GetScrollOffset(), ScrollTarget, DeltaTime, 14.f);
				bAnimateScroll = FMath::Abs(Offset - ScrollTarget) > 1.f;
				Route->SetScrollOffset(bAnimateScroll ? Offset : ScrollTarget);
			}
		}
	}
	if (bOpen && (RefreshSeconds -= DeltaTime) <= 0.f)
	{
		RefreshSeconds = 0.25f;
		Refresh();
	}
	if (!StampPanel || (StampSeconds -= DeltaTime) > 0.f) return;
	if (PendingStamps.IsEmpty())
	{
		StampPanel->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	StampText->SetText(FText::Format(NSLOCTEXT("ShopGrowth", "Stamp", "盖章 · {0}"), PendingStamps[0]));
	PendingStamps.RemoveAt(0);
	StampPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
	StampSeconds = 2.6f;
}

void UShopGrowthWidget::Refresh()
{
	const FShopGrowth* Growth = ShopGrowth::Read(this);
	auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!Growth || !GI || !ChapterCount) return;
	const int32 Rank = Growth->ChapterDays.Num() - 1;
	ChapterCount->SetText(FText::FromString(FString::Printf(TEXT("已达成 %d / 4 阶段"), FMath::Clamp(Rank + 1, 0, 4))));
	NameBox->SetVisibility(Rank >= 2 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (!NameBox->HasKeyboardFocus() && NameBox->GetText().ToString() != Growth->ShopName)
		NameBox->SetText(FText::FromString(Growth->ShopName));

	const TCHAR* Descriptions[] = {
		TEXT("第一桌客人上菜并付钱"),
		TEXT("研发一道新菜，再把它卖出去"),
		TEXT("第 3 天起，同日达成两项目标\n营收达标 · 上桌两种菜"),
		TEXT("累计 3 个四星以上营业日")
	};
	const TCHAR* Rewards[] = {TEXT("营业木牌"), TEXT("墙面自研菜单"), TEXT("可命名的门头"), TEXT("金边招牌")};
	const int32 Target = UTimeSystem::FirstRegularKitchenSalesTarget;
	const int32 Sales = GI->businessSimulation ? GI->businessSimulation->TodaySales : 0;
	const int32 Dishes = Growth->ServiceDay == ShopGrowth::CurrentDay(*GI) ? FMath::Min(2, Growth->ServedDishes.Num()) : 0;
	for (int32 Index = 0; Index < Chapters.Num(); ++Index)
	{
		const int32 Day = Growth->ChapterDays.IsValidIndex(Index) ? Growth->ChapterDays[Index] : 0;
		const bool bCurrent = Index == Rank + 1;
		const bool bLocked = !bCurrent && Day <= 0;
		const bool bDone = Day > 0;
		FString Details = Descriptions[Index];
		float Percent = 0.f;
		if (bCurrent && Index == 1 && !Growth->ResearchIDs.IsEmpty())
		{
			Details = FString::Printf(TEXT("已研发 · 将%s加入当日菜单并卖出一份"), *ShopGrowth::DishName(*GI, Growth->ResearchIDs[0]));
			Percent = 0.5f;
		}
		if (bCurrent && Index == 2)
		{
			Details = FString::Printf(TEXT("营业额 %d/%d · 上桌 %d/2 种菜"), Sales, Target, Dishes);
			Percent = (FMath::Min(float(Sales) / Target, 1.f) + Dishes / 2.f) * 0.5f;
		}
		if (bCurrent && Index == 3)
		{
			Details += FString::Printf(TEXT(" · %d/3"), Growth->FourStarDays.Num());
			Percent = Growth->FourStarDays.Num() / 3.f;
		}
		Chapters[Index]->SetText(FText::FromString(FString::Printf(TEXT("%s %s"),
			bLocked ? TEXT("·") : TEXT("✓"), *Details)));
		Chapters[Index]->SetColorAndOpacity(FSlateColor(bDone ? Green : bLocked ? Muted : Ink));
		ChapterStatus[Index]->SetText(FText::FromString(bDone
			? FString::Printf(TEXT("已达成 · 第 %d 天"), Day)
			: bCurrent ? TEXT("进行中") : TEXT("未解锁")));
		ChapterStatus[Index]->SetColorAndOpacity(FSlateColor(bDone ? Green : bCurrent ? Clay : Muted));
		ChapterNameTexts[Index]->SetColorAndOpacity(FSlateColor(bLocked ? FLinearColor(FColor::FromHex(TEXT("8C8171"))) : TitleInk));
		ChapterNums[Index]->SetColorAndOpacity(FSlateColor(bLocked ? Muted : Clay));
		ChapterNumPills[Index]->SetBrush(FSlateRoundedBoxBrush(bLocked ? FLinearColor(FColor::FromHex(TEXT("EEE9DE"))) : GoldSoft,
			12, bLocked ? LockedRim : InnerRim, 1));
		ChapterCards[Index]->SetBrush(FSlateRoundedBoxBrush(bLocked ? LockedFill : CardPaper,
			18, bCurrent ? GoldDeep : bLocked ? LockedRim : FLinearColor(FColor::FromHex(TEXT("EAD9BA"))), bCurrent ? 3 : 1.5f));
		ChapterNodes[Index]->SetBrush(FSlateRoundedBoxBrush(
			bCurrent ? FLinearColor(FColor::FromHex(TEXT("FFF8E5"))) : bLocked ? LockedFill : CardPaper,
			NodeSize / 2, bCurrent ? GoldDeep : bLocked ? LockedRim : Gold, bCurrent ? 7 : 5));
		ChapterHalos[Index]->SetVisibility(bCurrent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		ChapterTrails[Index]->SetRenderOpacity(bLocked ? 0.42f : 1.f);
		ChapterMarkers[Index]->SetVisibility(bCurrent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		ChapterSymbols[Index]->SetText(FText::FromString(bDone ? TEXT("✓") : TEXT("")));
		ChapterSymbols[Index]->SetVisibility(bDone ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		ChapterStars[Index]->SetVisibility(bCurrent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		ChapterLocks[Index]->SetVisibility(bLocked ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		ChapterBars[Index]->GetParent()->SetVisibility(bCurrent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		ChapterBars[Index]->SetPercent(Percent);
		ChapterRewardChips[Index]->SetBrush(FSlateRoundedBoxBrush(
			bLocked ? FLinearColor(FColor::FromHex(TEXT("F2EEE4"))) : bCurrent ? GoldSoft : CardPaper,
			14, bLocked ? FLinearColor(FColor::FromHex(TEXT("E6DFD2"))) : bCurrent ? InnerRim : FLinearColor(FColor::FromHex(TEXT("EAD9BA"))), 1));
		ChapterRewardIcons[Index]->SetColorAndOpacity(bLocked ? FLinearColor(1, 1, 1, 0.4f) : FLinearColor::White);
		ChapterRewardTexts[Index]->SetText(FText::FromString(Rewards[Index]));
		ChapterRewardTexts[Index]->SetColorAndOpacity(FSlateColor(bLocked ? Muted : bCurrent ? Clay : Ink));
	}

	const TCHAR* Challenges[] = {
		TEXT("汤锅正在炖煮时，给客人送上一道菜"),
		TEXT("同一道自研菜在三个不同营业日成功上桌"),
		TEXT("双人营业时，一人翻面，另一人把同一盘菜送到客桌")
	};
	for (int32 Index = 0; Index < Achievements.Num(); ++Index)
	{
		const int32 Day = Growth->AchievementDays.IsValidIndex(Index) ? Growth->AchievementDays[Index] : 0;
		FString Detail = Day > 0 ? FString::Printf(TEXT("第 %d 天获章"), Day) : Challenges[Index];
		if (Index == 1)
		{
			int32 BestFood = INDEX_NONE;
			int32 BestDays = 0;
			for (const auto& Pair : Growth->DishDays)
			{
				if (Pair.Value.Days.Num() > BestDays || (Pair.Value.Days.Num() == BestDays && Pair.Key < BestFood))
				{
					BestFood = Pair.Key;
					BestDays = Pair.Value.Days.Num();
				}
			}
			if (BestFood >= 0) Detail += FString::Printf(TEXT(" · %s %d/3"), *ShopGrowth::DishName(*GI, BestFood), BestDays);
		}
		Achievements[Index]->SetText(FText::FromString(FString::Printf(TEXT("%s  |  %s"), ShopGrowth::AchievementName(Index), *Detail)));
		Achievements[Index]->SetColorAndOpacity(FSlateColor(Day > 0 ? Green : Ink));
	}
}

void UShopGrowthWidget::CommitName(const FText& Value, ETextCommit::Type Method)
{
	if (Method != ETextCommit::OnEnter) return;
	auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (const FShopGrowth* Growth = ShopGrowth::Read(this); GI && Growth && Growth->ChapterDays.Num() >= 3)
	{
		GI->curSaveGameData->ShopGrowth.ShopName = Value.ToString().TrimStartAndEnd().Left(12);
		NameBox->SetText(FText::FromString(GI->curSaveGameData->ShopGrowth.ShopName));
		GI->SaveGameData();
		SetUserFocus(GetOwningPlayer());
	}
}
