// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/OrderHUDWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "NPC/ChairSeat.h"
#include "NPC/GuestCharacter.h"
#include "ShootCharacter.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Game/BaseGameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"

namespace OrderHUD
{
	// —— 卡片外观常量（1080p 设计尺寸，与概念图一致）——
	constexpr float CardWidth = 194.f;
	constexpr float CardHeight = 252.f;
	constexpr int32 CardsPerRow = 6;
	constexpr float CardScale = 0.70f;
	constexpr float CardGap = 12.f;
	constexpr float TopMargin = 14.f;

	constexpr float DishSize = 83.f;

	// 食材格
	constexpr int32 IngredientColumns = 3;
	constexpr float IngredientMargin = 16.f;
	constexpr float ColumnWidth = (CardWidth - 2.f * IngredientMargin) / IngredientColumns;
	constexpr float TileSize = 38.f;

	constexpr float BarX = 172.f;
	constexpr float BarY = 57.f;
	constexpr float BarWidth = 8.f;
	constexpr float BarHeight = 109.f;

	const FLinearColor ColorCardInner(249.f / 255.f, 228.f / 255.f, 201.f / 255.f, 1.f);
	const FLinearColor ColorGold(224.f / 255.f, 170.f / 255.f, 64.f / 255.f, 1.f);
	const FLinearColor ColorInnerLine(246.f / 255.f, 220.f / 255.f, 180.f / 255.f, 1.f);
	const FLinearColor ColorWell(252.f / 255.f, 242.f / 255.f, 226.f / 255.f, 1.f);
	const FLinearColor ColorTileFill(250.f / 255.f, 229.f / 255.f, 197.f / 255.f, 1.f);
	const FLinearColor ColorTileLine(236.f / 255.f, 205.f / 255.f, 163.f / 255.f, 1.f);
	const FLinearColor ColorText(43.f / 255.f, 33.f / 255.f, 20.f / 255.f, 1.f);
	const FLinearColor ColorBarTrack(244.f / 255.f, 214.f / 255.f, 178.f / 255.f, 1.f);
	const FLinearColor ColorBarTrackLine(232.f / 255.f, 196.f / 255.f, 152.f / 255.f, 1.f);
	const FLinearColor ColorBarFill(FColor(100,163,129));
	const FLinearColor ColorBarLow(214.f / 255.f, 69.f / 255.f, 54.f / 255.f, 1.f);
	const FLinearColor ColorTransparent(0.f, 0.f, 0.f, 0.f);

	/** 圆角矩形画刷：边框为 0 时就是纯色圆角块 */
	static FSlateBrush RoundedBrush(float Radius, const FLinearColor& Fill, float LineWidth = 0.f, const FLinearColor& LineColor = FLinearColor::Transparent)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
		Brush.OutlineSettings.Width = LineWidth;
		Brush.OutlineSettings.Color = FSlateColor(LineColor);
		return Brush;
	}
}

UOrderHUDWidget::UOrderHUDWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<USoundBase> ChimeFinder(
		TEXT("/Game/StackOBot/Audio/SFX/Waves/SFX_Coin_Collect.SFX_Coin_Collect"));
	StreakChime = ChimeFinder.Object;
	static ConstructorHelpers::FObjectFinder<UTexture2D> Frame(TEXT("/Game/_Demo/UI/T_PinnedMenuFrame"));
	PosterTexture = Frame.Object;
	static ConstructorHelpers::FObjectFinder<UTexture2D> CoinFinder(TEXT("/Game/_Demo/Textures/ICON/T_UI_Coin.T_UI_Coin"));
	if (CoinFinder.Succeeded())
	{
		CoinTexture = CoinFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> ClockFinder(TEXT("/Game/_Demo/Textures/ICON/T_UI_Clock.T_UI_Clock"));
	if (ClockFinder.Succeeded())
	{
		ClockTexture = ClockFinder.Object;
	}
}

TSharedRef<SWidget> UOrderHUDWidget::RebuildWidget()
{
	// 首次挂载（WBP 设计器里没有搭控件树）时在这里一次性建出根画布与订单行；
	// 已建过则直接复用，避免重复挂载时重复创建
	if (WidgetTree && !WidgetTree->FindWidget(TEXT("RootCanvas")))
	{
		BuildLayout();
	}

	return Super::RebuildWidget();
}

void UOrderHUDWidget::NativeDestruct()
{
	// 把卡片从订单行上摘掉，避免重复挂载时残留旧卡片；控件树本身归 WidgetTree 所有
	if (OrderGrid)
	{
		for (const FCardWidgets& Card : Cards)
		{
			if (Card.Root)
			{
				OrderGrid->RemoveChild(Card.Cell);
				Card.SeatBadge->RemoveFromParent();
			}
		}
	}
	Cards.Reset();

	Super::NativeDestruct();
}

void UOrderHUDWidget::BuildLayout()
{
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	RootCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
	WidgetTree->RootWidget = RootCanvas;

	// Reserve six columns even for a single order. Center the band within this HUD's viewport.
	auto* Band = WidgetTree->ConstructWidget<UScaleBox>();
	Band->SetStretch(EStretch::ScaleToFit);
	Band->SetStretchDirection(EStretchDirection::DownOnly);
	auto* BandSlot = RootCanvas->AddChildToCanvas(Band);
	BandSlot->SetAnchors(FAnchors(.10f, 0.f, .90f, 1.f));
	BandSlot->SetOffsets(FMargin(0.f, OrderHUD::TopMargin, 0.f, 0.f));

	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	auto* ContentSlot = CastChecked<UScaleBoxSlot>(Band->AddChild(Column));
	ContentSlot->SetHorizontalAlignment(HAlign_Center);
	ContentSlot->SetVerticalAlignment(VAlign_Top);

	OrderGrid = WidgetTree->ConstructWidget<UUniformGridPanel>();
	OrderGrid->SetSlotPadding(FMargin(OrderHUD::CardGap * .5f, 0.f, OrderHUD::CardGap * .5f, OrderHUD::CardGap));
	Column->AddChildToVerticalBox(OrderGrid);
	OrderGrid->AddChildToUniformGrid(WidgetTree->ConstructWidget<USpacer>(), 0, OrderHUD::CardsPerRow - 1);

	StreakBadge = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OnTimeStreakBadge"));
	StreakBadge->SetBrush(OrderHUD::RoundedBrush(13.f, OrderHUD::ColorWell, 1.f, OrderHUD::ColorGold));
	StreakBadge->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	StreakBadge->SetPadding(FMargin(16.f, 5.f));
	StreakBadge->SetVisibility(ESlateVisibility::Collapsed);
	StreakText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("OnTimeStreakText"));
	StreakText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18));
	StreakText->SetColorAndOpacity(FSlateColor(OrderHUD::ColorText));
	StreakBadge->SetContent(StreakText);

	Column->AddChildToVerticalBox(StreakBadge)->SetHorizontalAlignment(HAlign_Center);

	bLayoutBuilt = true;
}

void UOrderHUDWidget::HandleOnTimeStreakChanged(int32 Count)
{
	if (!StreakBadge || !StreakText)
	{
		return;
	}
	if (Count < 3)
	{
		StreakTimeRemaining = 0.f;
		StreakPopRemaining = 0.f;
		StreakBadge->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	StreakText->SetText(FText::Format(NSLOCTEXT("OrderHUD", "OnTimeStreak", "连续准时 ×{0}"), FText::AsNumber(Count)));
	StreakTimeRemaining = 2.25f;
	StreakPopRemaining = 0.18f;
	StreakBadge->SetRenderOpacity(1.f);
	StreakBadge->SetVisibility(ESlateVisibility::HitTestInvisible);

	// 连击分档：3 连起步金框，5 连橙色，10 连热橙；文字颜色随底色调整保持可读
	FLinearColor Fill = OrderHUD::ColorWell;
	FLinearColor Line = OrderHUD::ColorGold;
	FLinearColor TextColor = OrderHUD::ColorText;
	if (Count >= 10)
	{
		Fill = FLinearColor(1.f, 0.62f, 0.22f);
		Line = FLinearColor(0.65f, 0.27f, 0.06f);
	}
	else if (Count >= 5)
	{
		Fill = FLinearColor(1.f, 0.82f, 0.48f);
		Line = FLinearColor(0.85f, 0.48f, 0.13f);
	}
	StreakBadge->SetBrush(OrderHUD::RoundedBrush(13.f, Fill, 1.f, Line));
	StreakText->SetColorAndOpacity(FSlateColor(TextColor));

	if (StreakChime && (Count == 3 || Count == 5 || Count == 10))
	{
		const float Pitch = Count == 3 ? 1.f : (Count == 5 ? 1.12f : 1.26f);
		UGameplayStatics::PlaySound2D(this, StreakChime, 0.5f, Pitch);
	}
}

void UOrderHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bLayoutBuilt)
	{
		return;
	}

	SyncCards();
	if (StreakTimeRemaining > 0.f)
	{
		StreakTimeRemaining -= InDeltaTime;
		StreakBadge->SetRenderOpacity(FMath::Clamp(StreakTimeRemaining / 0.3f, 0.f, 1.f));
		if (StreakTimeRemaining <= 0.f)
		{
			StreakBadge->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 连击徽章弹跳：刚刷新时放大 1.35 倍，0.18s 内回落到 1.0
	if (StreakPopRemaining > 0.f)
	{
		StreakPopRemaining = FMath::Max(0.f, StreakPopRemaining - InDeltaTime);
		const float PopT = 1.f - StreakPopRemaining / 0.18f;
		const float Scale = 1.f + 0.35f * (1.f - FMath::Clamp(PopT, 0.f, 1.f));
		StreakBadge->SetRenderScale(FVector2D(Scale));
	}
	else
	{
		StreakBadge->SetRenderScale(FVector2D(1.f));
	}

	const UWorld* World = GetWorld();
	const float Now = World ? static_cast<float>(World->GetTimeSeconds()) : 0.f;

	UpdateServingGuidance(MyGeometry, Now);

	for (FCardWidgets& Card : Cards)
	{
		if (!Card.Root)
		{
			continue;
		}

		// 已完成的卡片：弹一下再缩小淡出，0.26s 后由 SyncCards 移除
		if (Card.CompleteStartTime >= 0.f)
		{
			const float CT = FMath::Clamp((Now - Card.CompleteStartTime) / 0.26f, 0.f, 1.f);
			const float Scale = CT < 0.35f
				? FMath::Lerp(1.f, 1.14f, CT / 0.35f)
				: FMath::Lerp(1.14f, 0.55f, (CT - 0.35f) / 0.65f);
			Card.Root->SetRenderScale(FVector2D(Scale));
			Card.Root->SetRenderOpacity(1.f - FMath::Clamp((CT - 0.45f) / 0.55f, 0.f, 1.f));
			Card.Root->SetRenderTranslation(FVector2D(0.f, -10.f * CT));
			continue;
		}

		if (!Card.Handle || !Card.WaitBar)
		{
			continue;
		}

		// 等待条：百分比每帧刷新，快超时时改红提示
		const bool bTimed = Card.Handle->HasDepartureDeadline();
		const float Remaining = Card.Handle->RemainingUntilDeparture();
		const float Percent = bTimed ? FMath::Clamp(Remaining / Card.Handle->GetOrderTimeout(), 0.f, 1.f) : 1.f;
		// Swing about the brass pin during the last eight seconds, ramping up towards departure.
		const float Urgency = bTimed ? FMath::Clamp(1.f - Remaining / 8.f, 0.f, 1.f) : 0.f;
		const float Phase = (Now - Card.SpawnTime) * 18.f;
		Card.Root->SetRenderTransformAngle(3.2f * Urgency * FMath::Sin(Phase));
		Card.WaitBar->SetPercent(Percent);
		Card.WaitBar->SetFillColorAndOpacity((Urgency > 0.f || Percent < 0.28f) ? OrderHUD::ColorBarLow : OrderHUD::ColorBarFill);

		// 新卡片 0.16s 轻微上浮淡入，老卡片不受影响
		const float Age = Now - Card.SpawnTime;
		const float T = FMath::Clamp(Age / 0.16f, 0.f, 1.f);
		Card.Root->SetRenderOpacity(T);
		Card.Root->SetRenderTranslation(FVector2D(0.f, 8.f * (1.f - T)));
	}
}

void UOrderHUDWidget::UpdateServingGuidance(const FGeometry& Geometry, float Now)
{
	if (Cards.IsEmpty()) return;
	auto* Player = Cast<AShootCharacter>(GetOwningPlayerPawn());
	if (!Player) return;
	const TArray<int32> DishIDs = Player->GetHeldServingFoodIDs();
	const AChairSeat* Prompt = Player->GetPromptedServingSeat();
	auto SeatForOrder = [](UOrderHandle* Order) -> AChairSeat*
	{
		AChairSeat* Seat = IsValid(Order) && IsValid(Order->Guest) ? Order->Guest->SeatActor.Get() : nullptr;
		return IsValid(Seat) && Seat->BoundOrder == Order ? Seat : nullptr;
	};
	UOrderHandle* Recommended = nullptr;
	for (const FCardWidgets& Card : Cards)
	{
		if (Card.CompleteStartTime >= 0.f)
		{
			continue;
		}
		AChairSeat* Seat = SeatForOrder(Card.Handle);
		if (Seat && Seat->MatchesServingDish(Player, DishIDs) && Card.Handle->LeavesBefore(Recommended))
		{
			Recommended = Card.Handle;
		}
	}

	const auto PlayerGeometry = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(GetOwningPlayer());
	for (FCardWidgets& Card : Cards)
	{
		if (Card.CompleteStartTime >= 0.f)
		{
			continue;
		}
		AChairSeat* Seat = SeatForOrder(Card.Handle);
		if (!Seat || Card.Handle->IsExpired())
		{
			Card.Status->SetVisibility(ESlateVisibility::Collapsed);
			Card.SeatBadge->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		const bool bFirst = Card.Handle == Recommended;
		const bool bPrompt = Seat == Prompt;
		const bool bTimed = Card.Handle->HasDepartureDeadline();
		const int32 Seconds = bTimed ? FMath::CeilToInt(Card.Handle->RemainingUntilDeparture()) : 0;
		const bool bLastSeconds = bTimed && Seconds <= 8;
		const FString Number = FString::Printf(TEXT("%d 号桌"), Seat->TableNumber);
		const FString Clock = bTimed ? FString::Printf(TEXT("%s%d 秒"), Card.Handle->IsLate() ? TEXT("即将离开 · ") : TEXT("剩 "), Seconds) : FString();
		FString Status = Number;
		if (bFirst) Status += TEXT(" · 优先");
		if (bTimed) Status += TEXT("\n") + Clock;
		FString Label = Number;
		if (!Card.Handle->TutorialGuestName.IsEmpty()) Label += TEXT(" · ") + Card.Handle->TutorialGuestName;
		if (bFirst && !bPrompt) Label += TEXT(" · 优先");
		if (bFirst && bTimed) Label += FString::Printf(TEXT(" · %d 秒"), Seconds);

		if (Card.LastStatus != Status)
		{
			Card.Status->SetText(FText::FromString(Status));
			Card.LastStatus = Status;
		}
		if (Card.LastSeatText != Label)
		{
			Card.SeatText->SetText(FText::FromString(Label));
			Card.LastSeatText = Label;
		}
		Card.Status->SetVisibility(ESlateVisibility::HitTestInvisible);
		const FLinearColor Accent(0.78f, 0.24f, 0.045f);
		const float Pulse = bLastSeconds ? 0.88f + 0.12f * FMath::Cos(Now * 5.f) : 1.f;
		Card.Status->SetRenderOpacity(Pulse);
		Card.Frame->SetBrushColor(bFirst ? Accent : FLinearColor::White);
		Card.SeatBadge->SetBrushColor(bFirst ? Accent : FLinearColor(0.19f, 0.13f, 0.10f, 0.94f));
		Card.SeatBadge->SetRenderOpacity(Pulse);
		FVector2D Screen = FVector2D::ZeroVector;
		const FVector Anchor = Seat->GetSitTransform().GetLocation() + FVector(0, 0, 70);
		const bool bProjected = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(GetOwningPlayer(), Anchor, Screen, true);
		const FVector2D Local = Geometry.AbsoluteToLocal(PlayerGeometry.LocalToAbsolute(Screen));
		const bool bVisible = bProjected && Local.X >= 0 && Local.Y >= 0
			&& Local.X <= Geometry.GetLocalSize().X && Local.Y <= Geometry.GetLocalSize().Y;
		Card.SeatBadge->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bVisible) CastChecked<UCanvasPanelSlot>(Card.SeatBadge->Slot)->SetPosition(Local);
	}
}

void UOrderHUDWidget::SyncCards()
{
	if (!OrderGrid)
	{
		return;
	}

	// 过滤空句柄，得到本帧应显示的列表
	TArray<UOrderHandle*> Current;
	Current.Reserve(WaitingOrders.Num());
	for (UOrderHandle* Handle : WaitingOrders)
	{
		if (Handle)
		{
			Current.Add(Handle);
		}
	}

	const UWorld* World = GetWorld();
	const float Now = World ? static_cast<float>(World->GetTimeSeconds()) : 0.f;

	// 1. 已不在等待列表的卡片：标记完成，先播放退场动画，不立即删以免视觉闪断
	for (FCardWidgets& Card : Cards)
	{
		if (!Card.Handle || Card.CompleteStartTime >= 0.f || Current.Contains(Card.Handle))
		{
			continue;
		}
		Card.CompleteStartTime = Now;
		if (Card.Status)
		{
			Card.Status->SetText(FText::FromString(TEXT("已完成")));
			Card.Status->SetColorAndOpacity(FSlateColor(FLinearColor(0.20f, 0.55f, 0.16f)));
			Card.Status->SetRenderOpacity(1.f);
			Card.Status->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		if (Card.WaitBar)
		{
			Card.WaitBar->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (Card.SeatBadge)
		{
			Card.SeatBadge->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (Card.Root)
		{
			Card.Root->SetRenderTransformAngle(0.f);
			Card.Root->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		}
	}

	// 2. 退场动画结束的卡片真正移除
	for (int32 Index = Cards.Num() - 1; Index >= 0; --Index)
	{
		FCardWidgets& Card = Cards[Index];
		if (Card.CompleteStartTime >= 0.f && Now - Card.CompleteStartTime >= 0.26f)
		{
			if (Card.Root)
			{
				OrderGrid->RemoveChild(Card.Cell);
			}
			if (Card.SeatBadge)
			{
				Card.SeatBadge->RemoveFromParent();
			}
			Cards.RemoveAt(Index);
		}
	}

	// 3. 新订单补卡
	for (UOrderHandle* Handle : Current)
	{
		// Departing cards keep their slot until their exit animation finishes.
		if (Cards.Num() >= OrderHUD::CardsPerRow)
		{
			break;
		}
		const bool bExists = Cards.ContainsByPredicate([Handle](const FCardWidgets& Card)
		{
			return Card.Handle == Handle;
		});
		if (!bExists)
		{
			FCardWidgets Card = CreateCard(Handle);
			Card.SpawnTime = Now;
			Cards.Add(Card);
		}
	}

	for (int32 Index = 0; Index < Cards.Num(); ++Index)
	{
		auto* GridSlot = CastChecked<UUniformGridSlot>(Cards[Index].Cell->Slot);
		if (GridSlot->GetColumn() != Index) GridSlot->SetColumn(Index);
	}
}

UOrderHUDWidget::FCardWidgets UOrderHUDWidget::CreateCard(UOrderHandle* Handle)
{
	using namespace OrderHUD;

	FCardWidgets Card;
	Card.Handle = Handle;

	UWidgetTree* Tree = WidgetTree;

	// —— 卡片外框：金色圆角边 + 内层奶油底 ——
	USizeBox* Root = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), NAME_None);
	Root->SetWidthOverride(CardWidth);
	Root->SetHeightOverride(CardHeight);
	Root->SetRenderTransformPivot(FVector2D(.5f,.05f));
	Root->SetVisibility(ESlateVisibility::HitTestInvisible);
	Card.Root = Root;

	Card.Cell = Tree->ConstructWidget<USizeBox>();
	Card.Cell->SetWidthOverride(CardWidth * CardScale);
	Card.Cell->SetHeightOverride(CardHeight * CardScale);
	auto* Scale = Tree->ConstructWidget<UScaleBox>();
	Scale->SetStretch(EStretch::ScaleToFit);
	Scale->SetContent(Root);
	Card.Cell->SetContent(Scale);
	OrderGrid->AddChildToUniformGrid(Card.Cell, 0, Cards.Num());

	UBorder* Outer = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), NAME_None);
	Card.Frame = Outer;
	Outer->SetBrushFromTexture(PosterTexture);
	Outer->SetPadding(FMargin(0));
	Outer->SetVisibility(ESlateVisibility::HitTestInvisible);
	Root->SetContent(Outer);

	UCanvasPanel* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), NAME_None);
	Canvas->SetVisibility(ESlateVisibility::HitTestInvisible);
	Outer->SetContent(Canvas);

	auto PlaceOnCanvas = [Canvas](UWidget* Widget, const FVector2D& Position, const FVector2D& Size)
	{
		UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(Widget);
		PanelSlot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
		PanelSlot->SetPosition(Position);
		PanelSlot->SetSize(Size);
	};

	// —— 成品图标：浅色底槽 + 菜品图 ——
	UBorder* Well = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), NAME_None);
	Well->SetBrush(RoundedBrush(60.f, FLinearColor(FColor(255,245,219))));
	Well->SetBrushColor(FLinearColor::White);
	Well->SetPadding(FMargin(0.f));
	Well->SetVisibility(ESlateVisibility::HitTestInvisible);
	PlaceOnCanvas(Well, FVector2D(48,50), FVector2D(98,116));

	Card.DishIcon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), NAME_None);
	Card.DishIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
	PlaceOnCanvas(Card.DishIcon, FVector2D((CardWidth-DishSize)*.5f,65), FVector2D(DishSize));

	// —— 名称 ——
	Card.NameText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), NAME_None);
	Card.NameText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 17));
	Card.NameText->SetColorAndOpacity(FSlateColor(ColorText));
	Card.NameText->SetJustification(ETextJustify::Center);
	Card.NameText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Card.NameText->SetAutoWrapText(false);
	Card.NameText->SetVisibility(ESlateVisibility::HitTestInvisible);
	PlaceOnCanvas(Card.NameText,FVector2D(13,160),FVector2D(154,32));

	// —— 金币 + 价格 ——
	UImage* Coin = Tree->ConstructWidget<UImage>(UImage::StaticClass(), NAME_None);
	Coin->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (CoinTexture)
	{
		Coin->SetBrushFromTexture(CoinTexture, false);
	}
	PlaceOnCanvas(Coin,FVector2D(131,27),FVector2D(16));

	Card.PriceText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), NAME_None);
	Card.PriceText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 23));
	Card.PriceText->SetColorAndOpacity(FSlateColor(ColorText));
	Card.PriceText->SetJustification(ETextJustify::Right);
	Card.PriceText->SetAutoWrapText(false);
	Card.PriceText->SetVisibility(ESlateVisibility::HitTestInvisible);
	PlaceOnCanvas(Card.PriceText,FVector2D(145,21),FVector2D(38,23));
	// Reserve three fixed columns so ingredient icons line up across orders.
	for (int32 Index = 0; Index < IngredientColumns; ++Index)
	{
		UBorder* Tile = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), NAME_None);
		Tile->SetBrush(RoundedBrush(9.f, ColorTileFill, 1.f, ColorTileLine));
		Tile->SetBrushColor(FLinearColor::White);
		Tile->SetPadding(FMargin(2.f));
		Tile->SetVisibility(ESlateVisibility::HitTestInvisible);

		UOverlay* Overlay = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), NAME_None);
		Overlay->SetVisibility(ESlateVisibility::HitTestInvisible);
		Tile->SetContent(Overlay);

		UImage* Ingredient = Tree->ConstructWidget<UImage>(UImage::StaticClass(), NAME_None);
		Ingredient->SetVisibility(ESlateVisibility::HitTestInvisible);
		UOverlaySlot* ImageSlot = Overlay->AddChildToOverlay(Ingredient);
		ImageSlot->SetHorizontalAlignment(HAlign_Fill);
		ImageSlot->SetVerticalAlignment(VAlign_Fill);
		Card.IngredientIcons.Add(Ingredient);
		Card.IngredientTiles.Add(Tile);

		if (Index == IngredientColumns - 1)
		{
			Card.MoreText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), NAME_None);
			Card.MoreText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 10));
			Card.MoreText->SetColorAndOpacity(FSlateColor(ColorText));
			Card.MoreText->SetJustification(ETextJustify::Center);
			Card.MoreText->SetVisibility(ESlateVisibility::Collapsed);
			UOverlaySlot* TextSlot = Overlay->AddChildToOverlay(Card.MoreText);
			TextSlot->SetHorizontalAlignment(HAlign_Right);
			TextSlot->SetVerticalAlignment(VAlign_Bottom);
		}

		const FVector2D Position(IngredientMargin + (Index + 0.5f) * ColumnWidth - TileSize * 0.5f, 195.f);
		PlaceOnCanvas(Tile, Position, FVector2D(TileSize, TileSize));
	}

	// —— 时钟 + 等待条 ——
	Card.ClockIcon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), NAME_None);
	Card.ClockIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (ClockTexture)
	{
		Card.ClockIcon->SetBrushFromTexture(ClockTexture, false);
	}
	PlaceOnCanvas(Card.ClockIcon,FVector2D(BarX - 3.f, BarY + BarHeight + 3.f), FVector2D(14.f));

	Card.WaitBar = Tree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), NAME_None);
	Card.WaitBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	Card.WaitBar->SetBarFillType(EProgressBarFillType::BottomToTop);
	Card.WaitBar->SetBorderPadding(FVector2D(1.f));
	Card.WaitBar->SetPercent(1.f);
	Card.WaitBar->SetFillColorAndOpacity(ColorBarFill);
	{
		FProgressBarStyle Style;
		Style.BackgroundImage = RoundedBrush(BarWidth * 0.5f, ColorBarTrack, 1.f, ColorBarTrackLine);
		Style.FillImage = RoundedBrush(BarWidth * 0.5f, FLinearColor::White);
		Card.WaitBar->SetWidgetStyle(Style);
	}
	PlaceOnCanvas(Card.WaitBar, FVector2D(BarX, BarY), FVector2D(BarWidth, BarHeight));

	Card.Status = Tree->ConstructWidget<UTextBlock>();
	Card.Status->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 11));
	Card.Status->SetAutoWrapText(true);
	Card.Status->SetColorAndOpacity(FSlateColor(ColorText));
	PlaceOnCanvas(Card.Status,FVector2D(14,25),FVector2D(80,47));

	Card.SeatBadge = Tree->ConstructWidget<UBorder>();
	Card.SeatBadge->SetBrush(RoundedBrush(9.f, FLinearColor::White));
	Card.SeatBadge->SetPadding(FMargin(8.f, 2.f));
	Card.SeatBadge->SetVisibility(ESlateVisibility::Collapsed);
	Card.SeatText = Tree->ConstructWidget<UTextBlock>();
	Card.SeatText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16));
	Card.SeatText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Card.SeatBadge->SetContent(Card.SeatText);
	UCanvasPanelSlot* MarkerSlot = RootCanvas->AddChildToCanvas(Card.SeatBadge);
	MarkerSlot->SetAlignment(FVector2D(0.5f, 0.f));
	MarkerSlot->SetAutoSize(true);
	MarkerSlot->SetZOrder(-1);

	FillCard(Card);
	return Card;
}

void UOrderHUDWidget::FillCard(FCardWidgets& Card)
{
	using namespace OrderHUD;

	if (!Card.Handle)
	{
		return;
	}

	// 成品图标
	if (UTexture2D* Dish = ResolveDishIcon(Card.Handle))
	{
		Card.DishIcon->SetBrushFromTexture(Dish, false);
		Card.DishIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		Card.DishIcon->SetVisibility(ESlateVisibility::Collapsed);
	}

	// 菜名（多菜的整单名会带 "+"，字号自动收一档）
	const FString DisplayName = Card.Handle->GetOrderDisplayName();
	const FString SafeName = DisplayName.IsEmpty() ? TEXT("订单") : DisplayName;
	const bool bLongName = SafeName.Len() > 5;
	Card.NameText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), bLongName ? 17 : 21));
	Card.NameText->SetText(FText::FromString(SafeName));

	// 价格
	const int32 Price = Card.Handle->GetOrderPrice();
	Card.PriceText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), Price >= 100 ? 13 : 15));
	Card.PriceText->SetText(FText::FromString(FString::FromInt(Price)));

	const TArray<UTexture2D*> FoodIcons = Card.Handle->GetOrderFoodIcons();
	for (int32 Index = 0; Index < IngredientColumns; ++Index)
	{
		const bool bHasIcon = FoodIcons.IsValidIndex(Index) && FoodIcons[Index];
		Card.IngredientTiles[Index]->SetVisibility(bHasIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bHasIcon) Card.IngredientIcons[Index]->SetBrushFromTexture(FoodIcons[Index], false);
	}
	const int32 Extra = FoodIcons.Num() - IngredientColumns;
	Card.MoreText->SetVisibility(Extra > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (Extra > 0) Card.MoreText->SetText(FText::FromString(FString::Printf(TEXT("+%d"), Extra)));
}

UTexture2D* UOrderHUDWidget::ResolveDishIcon(UOrderHandle* Handle) const
{
	if (!Handle)
	{
		return nullptr;
	}

	const FOrderData Data = Handle->GetOrderData();
	if (Data.FoodIDs.Num() > 0)
	{
		if (const UWorld* World = GetWorld())
		{
			if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(World->GetGameInstance()))
			{
				if (GI->foodSystem)
				{
					if (UTexture2D* Icon = GI->foodSystem->GetFoodIcon(Data.FoodIDs[0]))
					{
						return Icon;
					}
				}
			}
		}
	}

	// 兜底：用第一个食材图标顶替成品图
	const TArray<UTexture2D*> Icons = Handle->GetOrderFoodIcons();
	return Icons.Num() > 0 ? Icons[0] : nullptr;
}
