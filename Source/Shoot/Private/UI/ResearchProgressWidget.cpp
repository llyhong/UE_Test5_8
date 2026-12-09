// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/ResearchProgressWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Game/BaseGameInstance.h"
#include "Game/FoodSystem.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr float ResearchCardWidth = 220.f;
	constexpr float CardHeightBase = 48.f;
	constexpr float IconRowHeight = 50.f;
	constexpr float IconSize = 46.f;
	constexpr int32 MaxIconSlots = 5;
	const FLinearColor DefaultCardColor(0.04f, 0.045f, 0.05f, 0.92f);
	const FLinearColor DefaultLabelColor(0.95f, 0.9f, 0.78f, 1.f);
	const FLinearColor DefaultFillColor(0.95f, 0.78f, 0.35f, 1.f);
	const FLinearColor AttentionCardColor(0.95f, 0.22f, 0.06f, 0.98f);
	const FLinearColor AttentionLabelColor(1.f, 0.97f, 0.84f, 1.f);
	const FLinearColor AttentionFillColor(1.f, 0.84f, 0.18f, 1.f);
}

void UResearchProgressWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bAttentionAlert || !CardBorder)
	{
		return;
	}

	AttentionPulseTime += InDeltaTime;
	const float Pulse = 0.92f + 0.08f * (0.5f + 0.5f * FMath::Sin(AttentionPulseTime * 7.5f));
	CardBorder->SetBrushColor(FLinearColor(AttentionCardColor.R, AttentionCardColor.G, AttentionCardColor.B, Pulse));
	SetRenderScale(FVector2D(1.03f + 0.025f * FMath::Sin(AttentionPulseTime * 7.5f)));
}

TSharedRef<SWidget> UResearchProgressWidget::RebuildWidget()
{
	if (WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}

	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);

	Root = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("Root"));
	Root->SetWidthOverride(ResearchCardWidth);
	Root->SetHeightOverride(CardHeightBase);
	WidgetTree->RootWidget = Root;

	CardBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Card"));
	CardBorder->SetPadding(FMargin(10.f, 6.f, 10.f, 8.f));
	CardBorder->SetBrushColor(DefaultCardColor);

	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(8.f, 8.f, 8.f, 8.f);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Brush.OutlineSettings.Width = 1.2f;
	Brush.OutlineSettings.Color = FSlateColor(FLinearColor(0.95f, 0.78f, 0.35f, 0.9f));
	CardBorder->SetBrush(Brush);
	UVerticalBox* Layout = WidgetTree->ConstructWidget<UVerticalBox>();
	Root->SetContent(Layout);

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Column"));
	CardBorder->SetContent(Column);

	Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Label"));
	Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 11));
	Label->SetColorAndOpacity(FSlateColor(DefaultLabelColor));
	if (UVerticalBoxSlot* PanelSlot = Column->AddChildToVerticalBox(Label))
	{
		PanelSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
	}

	IconRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("IconRow"));
	IconRow->SetVisibility(ESlateVisibility::Collapsed);
	auto* RowSlot = Layout->AddChildToVerticalBox(IconRow);
	RowSlot->SetHorizontalAlignment(HAlign_Center);
	RowSlot->SetPadding(FMargin(0, 0, 0, 4));
	Layout->AddChildToVerticalBox(CardBorder);

	USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BarBox"));
	BarBox->SetHeightOverride(8.f);
	Column->AddChildToVerticalBox(BarBox);

	Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("Bar"));
	Bar->SetPercent(0.f);
	Bar->SetFillColorAndOpacity(DefaultFillColor);
	BarBox->SetContent(Bar);

	return Super::RebuildWidget();
}

void UResearchProgressWidget::SetAttentionAlert(bool bEnabled)
{
	if (bAttentionAlert == bEnabled && (!bEnabled || CardBorder))
	{
		return;
	}

	bAttentionAlert = bEnabled;
	AttentionPulseTime = 0.f;
	if (!Root || !CardBorder || !Label || !Bar)
	{
		return;
	}

	Root->SetWidthOverride(bEnabled ? 300.f : ResearchCardWidth);
	CardBorder->SetBrushColor(bEnabled ? AttentionCardColor : (bConfirmedStyle ? FLinearColor(0.88f, 0.51f, 0.10f, 0.98f) : DefaultCardColor));
	Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), bEnabled ? 14 : 11));
	Label->SetColorAndOpacity(FSlateColor(bEnabled ? AttentionLabelColor : (bConfirmedStyle ? FLinearColor(0.11f, 0.05f, 0.02f) : DefaultLabelColor)));
	Bar->SetFillColorAndOpacity(bEnabled ? AttentionFillColor : (bConfirmedStyle ? FLinearColor(1.f, 0.93f, 0.70f) : DefaultFillColor));
	SetRenderScale(FVector2D(1.f));
}

void UResearchProgressWidget::SetConfirmedStyle(bool bConfirmed)
{
	if (!CardBorder || !Bar || !Label || bConfirmedStyle == bConfirmed)
	{
		return;
	}

	bConfirmedStyle = bConfirmed;
	CardBorder->SetBrushColor(bConfirmed ? FLinearColor(0.88f, 0.51f, 0.10f, 0.98f) : DefaultCardColor);
	Label->SetColorAndOpacity(FSlateColor(bConfirmed ? FLinearColor(0.11f, 0.05f, 0.02f) : DefaultLabelColor));
	Bar->SetFillColorAndOpacity(bConfirmed ? FLinearColor(1.f, 0.93f, 0.70f) : DefaultFillColor);
}

void UResearchProgressWidget::SetProgress(float Remaining, float Total, const FString& InVerb, bool bConfirmed)
{
	Verb = InVerb;
	SetConfirmedStyle(bConfirmed);

	const float SafeTotal = FMath::Max(Total, KINDA_SMALL_NUMBER);
	const float Remain = FMath::Clamp(Remaining, 0.f, SafeTotal);
	const float Fraction = 1.f - Remain / SafeTotal;

	if (Bar)
	{
		Bar->SetPercent(Fraction);
	}
	if (Label)
	{
		Label->SetText(FText::FromString(FString::Printf(TEXT("%s · 剩余 %.1f 秒"), *Verb, Remain)));
	}
}

void UResearchProgressWidget::SetPending(int32 IngredientCount, const FString& InHint)
{
	SetConfirmedStyle(false);
	if (Bar)
	{
		Bar->SetPercent(0.f);
	}
	if (Label)
	{
		Label->SetText(FText::FromString(FString::Printf(TEXT("已投入 %d 份 · %s"), IngredientCount, *InHint)));
	}
}

void UResearchProgressWidget::SetIngredientList(const TArray<int32>& ItemIDs, int32 Capacity)
{
	if (!IconRow || !Root) return;
	Capacity = FMath::Max(Capacity, ItemIDs.Num());
	if (Capacity == SlotCapacity && CachedIDs == ItemIDs) return;
	SlotCapacity = Capacity;
	CachedIDs = ItemIDs;
	IconRow->ClearChildren();
	const int32 Visible = FMath::Min(Capacity, MaxIconSlots);
	for (int32 I = 0; I < Visible; ++I)
	{
		const int32 Overflow = I == Visible - 1 && Visible < Capacity ? Capacity - I : 0;
		auto* Cell = MakeIconSlot(ItemIDs.IsValidIndex(I) ? ItemIDs[I] : INDEX_NONE, Overflow);
		IconRow->AddChildToHorizontalBox(Cell)->SetPadding(FMargin(I ? 4.f : 0.f, 0, 0, 0));
	}
	IconRow->SetVisibility(Visible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	CardBorder->SetVisibility(Visible && ItemIDs.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	const FVector2D Size = GetCardDrawSize();
	Root->SetWidthOverride(Size.X);
	Root->SetHeightOverride(Size.Y);
}

FVector2D UResearchProgressWidget::GetCardDrawSize() const
{
	const int32 Visible = FMath::Clamp(SlotCapacity, 0, MaxIconSlots);
	const float Width = FMath::Max(bAttentionAlert ? 300.f : ResearchCardWidth, Visible * (IconSize + 4.f) - 4.f);
	return FVector2D(Width, (Visible ? IconRowHeight : 0.f) + (Visible && CachedIDs.IsEmpty() ? 0.f : CardHeightBase));
}

UWidget* UResearchProgressWidget::MakeIconSlot(int32 ItemID, int32 Overflow)
{
	const bool Filled = ItemID != INDEX_NONE && !Overflow;
	auto* Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(IconSize);
	Box->SetHeightOverride(IconSize);
	auto* Circle = WidgetTree->ConstructWidget<UBorder>();
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	Brush.OutlineSettings.Width = Filled ? 0.f : 4.f;
	Brush.OutlineSettings.Color = FLinearColor(1, .98f, .91f, .95f);
	Brush.TintColor = Filled ? FLinearColor(1, .98f, .91f) : FLinearColor(.10f, .075f, .045f, .40f);
	Circle->SetBrush(Brush);
	Circle->SetPadding(FMargin(0));
	Box->SetContent(Circle);
	const auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	auto* FoodSystem = GI ? GI->foodSystem.Get() : nullptr;
	if (Filled && FoodSystem)
	{
		if (auto* Texture = FoodSystem->GetItemIcon(ItemID))
		{
			auto* Icon = WidgetTree->ConstructWidget<UImage>();
			Icon->SetBrushFromTexture(Texture);
			Circle->SetContent(Icon);
			return Box;
		}
	}
	auto* Glyph = WidgetTree->ConstructWidget<UTextBlock>();
	const FString Text = Overflow ? FString::Printf(TEXT("+%d"), Overflow) : !Filled ? TEXT("+")
		: FoodSystem ? FoodSystem->GetItemDisplayName(ItemID).Left(2) : FString::FromInt(ItemID);
	Glyph->SetText(FText::FromString(Text));
	Glyph->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", Filled || Overflow ? 13 : 26));
	Glyph->SetColorAndOpacity(Filled ? FLinearColor(.08f, .06f, .04f) : FLinearColor(1, .98f, .91f));
	Circle->SetHorizontalAlignment(HAlign_Center);
	Circle->SetVerticalAlignment(VAlign_Center);
	Circle->SetContent(Glyph);
	return Box;
}
