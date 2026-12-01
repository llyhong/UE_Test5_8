#include "UI/ShopGrowthWidget.h"
#include "Game/ShopGrowth.h"
#include "Game/BaseGameInstance.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "MySaveGame.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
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
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"

namespace
{
	const FLinearColor Paper = FLinearColor(FColor::FromHex(TEXT("FFF5E4")));
	const FLinearColor CardPaper = FLinearColor(FColor::FromHex(TEXT("FFFAED")));
	const FLinearColor Ink = FLinearColor(FColor::FromHex(TEXT("4B3022")));
	const FLinearColor Green = FLinearColor(FColor::FromHex(TEXT("3E6649")));
	const FLinearColor Clay = FLinearColor(FColor::FromHex(TEXT("8C4A32")));
	const FLinearColor Gold = FLinearColor(FColor::FromHex(TEXT("D9AC62")));
	const FLinearColor Amber = FLinearColor(FColor::FromHex(TEXT("FFCB5C")));
	const FLinearColor Muted = FLinearColor(FColor::FromHex(TEXT("8A7C6C")));
	const FLinearColor FadedGold = FLinearColor(FColor::FromHex(TEXT("DDD0B8")));
	constexpr float ChapterWidth = 402.f;
	constexpr float NodeSize = 108.f;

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
		Style.SetHovered(FSlateRoundedBoxBrush(Amber, 9, Gold, 1));
		Style.SetPressed(FSlateRoundedBoxBrush(Gold, 9));
		Style.SetNormalPadding(Padding);
		Style.SetPressedPadding(Padding);
		Button->SetStyle(Style);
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
	if (auto* Book = ForPlayer(Player); Book && Book->bOpen) Book->ToggleBook();
}

bool UShopGrowthWidget::IsOpenForPlayer(const APlayerController* Player)
{
	const auto* Book = ForPlayer(Player);
	return Book && Book->bOpen;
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
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	auto* Entry = WidgetTree->ConstructWidget<UButton>();
	Entry->SetBackgroundColor(Green);
	Entry->SetContent(Line(WidgetTree, TEXT("小店成长簿  [J]"), 15, Paper, true));
	Entry->OnClicked.AddDynamic(this, &UShopGrowthWidget::ToggleBook);
	auto* EntrySlot = Root->AddChildToCanvas(Entry);
	EntrySlot->SetAnchors(FAnchors(0, 1));
	EntrySlot->SetAlignment(FVector2D(0, 1));
	EntrySlot->SetAutoSize(true);
	EntrySlot->SetPosition(FVector2D(18, -22));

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

	Backdrop = WidgetTree->ConstructWidget<UBorder>();
	Backdrop->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.045f, 0.026f, 0.016f, 0.74f), 0));
	Backdrop->SetVisibility(ESlateVisibility::Collapsed);
	auto* BackdropSlot = Root->AddChildToCanvas(Backdrop);
	BackdropSlot->SetAnchors(FAnchors(0, 0, 1, 1));
	BackdropSlot->SetOffsets(FMargin(0));

	Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrush(FSlateRoundedBoxBrush(Paper, 26.f, Gold, 3.f));
	Panel->SetPadding(FMargin(8));
	auto* PanelSlot = Root->AddChildToCanvas(Panel);
	PanelSlot->SetAnchors(FAnchors(0.055f, 0.075f, 0.945f, 0.925f));
	PanelSlot->SetOffsets(FMargin(0));
	auto* Inset = WidgetTree->ConstructWidget<UBorder>();
	Inset->SetBrush(FSlateRoundedBoxBrush(Paper, 20, Gold.CopyWithNewOpacity(0.65f), 1));
	Inset->SetPadding(FMargin(26, 16));
	Panel->SetContent(Inset);
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Inset->SetContent(Column);
	auto* HeaderSize = WidgetTree->ConstructWidget<USizeBox>();
	HeaderSize->SetHeightOverride(66);
	Column->AddChildToVerticalBox(HeaderSize);
	auto* Header = WidgetTree->ConstructWidget<UCanvasPanel>();
	HeaderSize->SetContent(Header);
	auto* Title = WidgetTree->ConstructWidget<UBorder>();
	Title->SetBrush(FSlateRoundedBoxBrush(Amber, 17, Gold, 3));
	Title->SetPadding(FMargin(34, 8));
	Title->SetContent(Line(WidgetTree, TEXT("小店成长簿"), 34, Ink, true));
	Place(Header, Title, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D(0.5f))->SetAutoSize(true);
	auto* CountBadge = WidgetTree->ConstructWidget<UBorder>();
	CountBadge->SetBrush(FSlateRoundedBoxBrush(CardPaper, 15, Gold, 1));
	CountBadge->SetPadding(FMargin(12, 4));
	ChapterCount = Line(WidgetTree, TEXT(""), 16, Clay, true);
	CountBadge->SetContent(ChapterCount);
	Place(Header, CountBadge, FAnchors(0, 0.5f), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D(0, 0.5f))->SetAutoSize(true);
	auto* Close = WidgetTree->ConstructWidget<UButton>();
	StyleButton(Close, CardPaper, FMargin(12, 5));
	Close->SetContent(Line(WidgetTree, TEXT("关闭  ×"), 16, Ink, true));
	Close->OnClicked.AddDynamic(this, &UShopGrowthWidget::ToggleBook);
	Place(Header, Close, FAnchors(1, 0.5f), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D(1, 0.5f))->SetAutoSize(true);

	Summary = Line(WidgetTree, TEXT(""), 18, Green, true);
	Summary->SetAutoWrapText(true);
	Summary->SetJustification(ETextJustify::Center);
	Column->AddChildToVerticalBox(Summary)->SetPadding(FMargin(0, 6, 0, 10));

	Route = WidgetTree->ConstructWidget<UScrollBox>();
	Route->SetOrientation(Orient_Horizontal);
	Route->SetClipping(EWidgetClipping::ClipToBounds);
	Route->SetAllowOverscroll(false);
	Route->SetAlwaysShowScrollbar(true);
	Route->SetAlwaysShowScrollbarTrack(true);
	Route->SetScrollbarThickness(FVector2D(12, 12));
	Route->OnUserScrolled.AddDynamic(this, &UShopGrowthWidget::OnRouteScrolled);
	FScrollBoxStyle ScrollStyle = Route->GetWidgetStyle();
	ScrollStyle.SetLeftShadowBrush(FSlateNoResource()).SetRightShadowBrush(FSlateNoResource());
	Route->SetWidgetStyle(ScrollStyle);
	FScrollBarStyle BarStyle = Route->GetWidgetBarStyle();
	BarStyle.SetHorizontalBackgroundImage(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("E8D9C0"))), 5));
	BarStyle.SetNormalThumbImage(FSlateRoundedBoxBrush(Gold, 5));
	BarStyle.SetHoveredThumbImage(FSlateRoundedBoxBrush(Amber, 5));
	BarStyle.SetDraggedThumbImage(FSlateRoundedBoxBrush(Amber, 5));
	Route->SetWidgetBarStyle(BarStyle);
	Column->AddChildToVerticalBox(Route)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	auto* Track = WidgetTree->ConstructWidget<UHorizontalBox>();
	CastChecked<UScrollBoxSlot>(Route->AddChild(Track))->SetPadding(FMargin(16, 0));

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
			AddDot(FVector2D(Dash * 16, 0), FVector2D(10, 2.5f), Gold);
		for (const int32 X : {25, 73, 121, 267, 315, 363})
		{
			const int32 Y = (X / 24) % 4 == 1 ? -17 : -7;
			for (const FVector2D Toe : {FVector2D(-10, -4), FVector2D(-1, -9), FVector2D(8, -4)})
				AddDot(FVector2D(X, Y) + Toe, FVector2D(6.5f, 8), Gold);
			AddDot(FVector2D(X - 6, Y + 3), FVector2D(16, 12), Gold);
		}

		auto* Marker = WidgetTree->ConstructWidget<UBorder>();
		Marker->SetBrush(FSlateRoundedBoxBrush(Amber, 12, Gold, 1));
		Marker->SetPadding(FMargin(10, 3));
		Marker->SetContent(Line(WidgetTree, TEXT("当前章节"), 15, Ink, true));
		Marker->SetVisibility(ESlateVisibility::Collapsed);
		Place(Canvas, Marker, FAnchors(0.5f, 0.5f), FVector2D(0, Index % 2 ? -66 : 66),
			FVector2D::ZeroVector, FVector2D(0.5f, Index % 2 ? 1 : 0))->SetAutoSize(true);
		ChapterMarkers.Add(Marker);

		auto* Node = WidgetTree->ConstructWidget<UBorder>();
		Node->SetHorizontalAlignment(HAlign_Center);
		Node->SetVerticalAlignment(VAlign_Center);
		auto* SymbolBox = WidgetTree->ConstructWidget<UCanvasPanel>();
		Node->SetContent(SymbolBox);
		auto* Symbol = Line(WidgetTree, TEXT(""), 49, Ink, true);
		Place(SymbolBox, Symbol, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D(0.5f))->SetAutoSize(true);
		auto* Lock = WidgetTree->ConstructWidget<UCanvasPanel>();
		Place(SymbolBox, Lock, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(32, 34), FVector2D(0.5f));
		auto AddLockPart = [this, Lock](FVector2D Location, FVector2D Size, const FSlateRoundedBoxBrush& Brush)
		{
			auto* Piece = WidgetTree->ConstructWidget<UBorder>();
			Piece->SetBrush(Brush);
			Place(Lock, Piece, FAnchors(0, 0), Location, Size);
		};
		AddLockPart(FVector2D(6, 1), FVector2D(20, 24), FSlateRoundedBoxBrush(FLinearColor::Transparent, 10, Muted, 3));
		AddLockPart(FVector2D(2, 13), FVector2D(28, 19), FSlateRoundedBoxBrush(Muted, 5));
		AddLockPart(FVector2D(14, 20), FVector2D(4, 6), FSlateRoundedBoxBrush(Paper, 2));
		Place(Canvas, Node, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(NodeSize), FVector2D(0.5f));
		ChapterNodes.Add(Node);
		ChapterSymbols.Add(Symbol);
		ChapterLocks.Add(Lock);

		auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
		Scale->SetStretch(EStretch::ScaleToFit);
		Scale->SetStretchDirection(EStretchDirection::DownOnly);
		auto* CardSlot = Canvas->AddChildToCanvas(Scale);
		CardSlot->SetAnchors(Index % 2 ? FAnchors(0, 0.5f, 1, 1) : FAnchors(0, 0, 1, 0.5f));
		CardSlot->SetOffsets(Index % 2 ? FMargin(14, 70, 14, 1) : FMargin(14, 1, 14, 70));
		auto* CardSize = WidgetTree->ConstructWidget<USizeBox>();
		CardSize->SetWidthOverride(368);
		CardSize->SetMinDesiredHeight(152);
		RouteCardSizes.Add(CardSize);
		Scale->SetContent(CardSize);
		auto* ScaleSlot = CastChecked<UScaleBoxSlot>(CardSize->Slot);
		ScaleSlot->SetHorizontalAlignment(HAlign_Center);
		ScaleSlot->SetVerticalAlignment(Index % 2 ? VAlign_Top : VAlign_Bottom);
		auto* Card = WidgetTree->ConstructWidget<UBorder>();
		Card->SetPadding(FMargin(17, 12));
		CardSize->SetContent(Card);
		auto* CardColumn = WidgetTree->ConstructWidget<UVerticalBox>();
		Card->SetContent(CardColumn);
		auto* Heading = Line(WidgetTree, ShopGrowth::ChapterName(Index), 28, Ink, true);
		CardColumn->AddChildToVerticalBox(Heading)->SetPadding(FMargin(0, 0, 0, 5));
		auto* Description = Line(WidgetTree, TEXT(""), 19, Ink);
		Description->SetWrapTextAt(334);
		auto* DescriptionSlot = CardColumn->AddChildToVerticalBox(Description);
		DescriptionSlot->SetPadding(FMargin(0, 0, 0, 7));
		DescriptionSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DescriptionSlot->SetVerticalAlignment(VAlign_Top);
		auto* Status = Line(WidgetTree, TEXT(""), 17, Clay, true);
		CardColumn->AddChildToVerticalBox(Status);
		auto* Meter = WidgetTree->ConstructWidget<UProgressBar>();
		FProgressBarStyle MeterStyle = Meter->GetWidgetStyle();
		MeterStyle.SetBackgroundImage(FSlateRoundedBoxBrush(FadedGold, 4));
		MeterStyle.SetFillImage(FSlateRoundedBoxBrush(Amber, 4));
		Meter->SetWidgetStyle(MeterStyle);
		auto* MeterSize = WidgetTree->ConstructWidget<USizeBox>();
		MeterSize->SetHeightOverride(8);
		MeterSize->SetContent(Meter);
		CardColumn->AddChildToVerticalBox(MeterSize)->SetPadding(FMargin(0, 4, 0, 0));
		ChapterCards.Add(Card);
		Chapters.Add(Description);
		ChapterStatus.Add(Status);
		ChapterBars.Add(Meter);
	}

	auto* Controls = WidgetTree->ConstructWidget<UHorizontalBox>();
	RouteControls = Controls;
	auto* ControlsSlot = Column->AddChildToVerticalBox(Controls);
	ControlsSlot->SetHorizontalAlignment(HAlign_Center);
	ControlsSlot->SetPadding(FMargin(0, 5, 0, 8));
	auto AddButton = [this](UHorizontalBox* Row, const TCHAR* Label, void (UShopGrowthWidget::*Handler)(), FName Method)
	{
		auto* Button = WidgetTree->ConstructWidget<UButton>();
		StyleButton(Button, CardPaper, FMargin(12, 4));
		Button->SetContent(Line(WidgetTree, Label, 16, Ink, true));
		Button->OnClicked.__Internal_AddDynamic(this, Handler, Method);
		Row->AddChildToHorizontalBox(Button)->SetPadding(FMargin(3, 0));
	};
	AddButton(Controls, TEXT("‹"), &UShopGrowthWidget::PreviousChapter, TEXT("PreviousChapter"));
	Controls->AddChildToHorizontalBox(Line(WidgetTree, TEXT("拖动、滚轮或 ← → 浏览"), 15, Clay))->SetVerticalAlignment(VAlign_Center);
	AddButton(Controls, TEXT("›"), &UShopGrowthWidget::NextChapter, TEXT("NextChapter"));
	auto* Tabs = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Tabs)->SetHorizontalAlignment(HAlign_Center);
	AddButton(Tabs, TEXT("成长路线"), &UShopGrowthWidget::ShowRoute, TEXT("ShowRoute"));
	AddButton(Tabs, TEXT("纪念章与招牌"), &UShopGrowthWidget::ShowJournal, TEXT("ShowJournal"));

	auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	Journal = Scroll;
	auto* ScrollSlot = Column->AddChildToVerticalBox(Scroll);
	Column->ShiftChild(2, Scroll);
	ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ScrollSlot->SetPadding(FMargin(0, 12, 0, 0));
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
	ShowRoute();
	return Super::RebuildWidget();
}

void UShopGrowthWidget::ToggleBook()
{
	auto* Player = GetOwningPlayer();
	if (!Panel || !Player || !ShopGrowth::Read(this)) return;
	const auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!bOpen && GI && GI->businessSimulation && GI->businessSimulation->TimeSystem &&
		GI->businessSimulation->TimeSystem->IsEndOfDayReached()) return;
	bOpen = !bOpen;
	Panel->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	Backdrop->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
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
			const float Step = FMath::Max(ChapterWidth, ViewWidth / 3.35f);
			if (!FMath::IsNearlyEqual(RouteStep, Step, 1.f))
			{
				RouteStep = Step;
				const float CardWidth = FMath::Clamp(RouteStep * 0.9f, 350.f, 470.f);
				for (int32 Index = 0; Index < RouteSegments.Num(); ++Index)
				{
					RouteSegments[Index]->SetWidthOverride(RouteStep);
					RouteCardSizes[Index]->SetWidthOverride(CardWidth);
					Chapters[Index]->SetWrapTextAt(CardWidth - 34);
				}
			}
			else if (bLocateChapter)
			{
				const FShopGrowth* Growth = ShopGrowth::Read(this);
				const int32 Current = Growth ? FMath::Min(3, Growth->ChapterDays.Num()) : 0;
				Route->SetScrollOffset(FMath::Clamp(16.f + (Current + 0.5f) * RouteStep - ViewWidth * 0.5f, 0.f,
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
	if (!Growth || !GI || !Summary) return;
	const int32 Rank = Growth->ChapterDays.Num() - 1;
	FString SummaryText = FString::Printf(TEXT("店铺头衔  %s"), ShopGrowth::ChapterName(Rank));
	if (Growth->LastRatedDay > 0)
	{
		SummaryText += FString::Printf(TEXT("     ·     第 %d 天结算  %s%s"), Growth->LastRatedDay,
			*FString::ChrN(Growth->LastStars, TEXT('★')), *FString::ChrN(5 - Growth->LastStars, TEXT('☆')));
	}
	Summary->SetText(FText::FromString(SummaryText));
	ChapterCount->SetText(FText::FromString(FString::Printf(TEXT("已盖章  %d / 4"), Rank + 1)));
	NameBox->SetVisibility(Rank >= 2 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (!NameBox->HasKeyboardFocus() && NameBox->GetText().ToString() != Growth->ShopName)
		NameBox->SetText(FText::FromString(Growth->ShopName));

	const TCHAR* Descriptions[] = {
		TEXT("第一桌客人上菜并付钱"),
		TEXT("研发一道新菜，再把它卖出去"),
		TEXT("第 3 天起，同日达成两项目标\n营收达标 · 上桌两种菜"),
		TEXT("累计 3 个四星或以上的正式营业日")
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
		FString Details = Descriptions[Index];
		float Percent = 0.f;
		if (bCurrent && Index == 1 && !Growth->ResearchIDs.IsEmpty())
		{
			Details = FString::Printf(TEXT("已研发 · 将%s加入当日菜单并卖出一份"), *ShopGrowth::DishName(*GI, Growth->ResearchIDs[0]));
			Percent = 0.5f;
		}
		if (bCurrent && Index == 2)
		{
			Details = FString::Printf(TEXT("营业额 %d/%d 金币 · 上桌 %d/2 种菜"), Sales, Target, Dishes);
			Percent = (FMath::Min(float(Sales) / Target, 1.f) + Dishes / 2.f) * 0.5f;
		}
		if (bCurrent && Index == 3)
		{
			Details += FString::Printf(TEXT(" · %d/3"), Growth->FourStarDays.Num());
			Percent = Growth->FourStarDays.Num() / 3.f;
		}
		const FString Status = Day > 0 ? FString::Printf(TEXT("第 %d 天达成"), Day) : (bCurrent ? TEXT("进行中") : TEXT("待开启"));
		Chapters[Index]->SetText(FText::FromString(Details));
		Chapters[Index]->SetColorAndOpacity(FSlateColor(bLocked ? Muted : Ink));
		ChapterStatus[Index]->SetText(FText::FromString(FString::Printf(TEXT("%s  ·  %s"), *Status, Rewards[Index])));
		ChapterStatus[Index]->SetColorAndOpacity(FSlateColor(Day > 0 ? Green : bCurrent ? Clay : Muted));
		const FLinearColor Edge = bLocked ? FadedGold : Gold;
		ChapterCards[Index]->SetBrush(FSlateRoundedBoxBrush(bLocked ? FLinearColor(FColor::FromHex(TEXT("F0EADD"))) : CardPaper,
			17, Edge, bCurrent ? 3 : 1.5f));
		ChapterNodes[Index]->SetBrush(FSlateRoundedBoxBrush(bLocked ? FLinearColor(FColor::FromHex(TEXT("F0EADD"))) : CardPaper,
			NodeSize / 2, bCurrent ? Amber : Edge, bCurrent ? 7 : 5));
		ChapterTrails[Index]->SetRenderOpacity(bLocked ? 0.42f : 1.f);
		ChapterMarkers[Index]->SetVisibility(bCurrent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		ChapterSymbols[Index]->SetText(FText::FromString(bCurrent ? TEXT("★") : TEXT("✓")));
		ChapterSymbols[Index]->SetColorAndOpacity(FSlateColor(bCurrent ? Clay : Green));
		ChapterSymbols[Index]->SetVisibility(bLocked ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		ChapterLocks[Index]->SetVisibility(bLocked ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		ChapterBars[Index]->GetParent()->SetVisibility(bCurrent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		ChapterBars[Index]->SetPercent(Percent);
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
