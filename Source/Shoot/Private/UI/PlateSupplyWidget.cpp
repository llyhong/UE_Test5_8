#include "UI/PlateSupplyWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/CoreStyle.h"

namespace PlateUi
{
	const FLinearColor CardFill = FLinearColor(FColor::FromHex(TEXT("FFFAEE")));
	const FLinearColor CardRim = FLinearColor(FColor::FromHex(TEXT("D4AA60")));
	const FLinearColor Ink = FLinearColor(FColor::FromHex(TEXT("6B4A28")));
	const FLinearColor SubInk = FLinearColor(FColor::FromHex(TEXT("9A7C52")));
	const FLinearColor Divider = FLinearColor(FColor::FromHex(TEXT("E9DCC2")));
	const FLinearColor Ok = FLinearColor(FColor::FromHex(TEXT("5F7C33")));
	const FLinearColor Warn = FLinearColor(FColor::FromHex(TEXT("B0722A")));
	const FLinearColor Bad = FLinearColor(FColor::FromHex(TEXT("B23E2E")));
	const FLinearColor PlateCleanFill = FLinearColor(FColor::FromHex(TEXT("C4E6E0")));
	const FLinearColor PlateCleanRim = FLinearColor(FColor::FromHex(TEXT("2C7A71")));
	const FLinearColor PlateUsedFill = FLinearColor(FColor::FromHex(TEXT("E9DCC0")));
	const FLinearColor PlateUsedRim = FLinearColor(FColor::FromHex(TEXT("AD9464")));

	UTextBlock* Text(UWidgetTree* Tree, const TCHAR* Value, int32 Size, const FLinearColor& Color, bool bBold = false)
	{
		auto* Block = Tree->ConstructWidget<UTextBlock>();
		Block->SetText(FText::FromString(Value));
		Block->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size));
		Block->SetColorAndOpacity(FSlateColor(Color));
		return Block;
	}
}

void UPlateSupplyWidget::SetSupply(int32 InAvailable, int32 InTotal)
{
	Total = FMath::Clamp(InTotal, 0, 10);
	Available = FMath::Clamp(InAvailable, 0, Total);
	RefreshState();
}

TSharedRef<SWidget> UPlateSupplyWidget::RebuildWidget()
{
	if (WidgetTree->RootWidget) return Super::RebuildWidget();
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	auto* CardSize = WidgetTree->ConstructWidget<USizeBox>();
	CardSize->SetWidthOverride(330.f);
	auto* Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(FSlateRoundedBoxBrush(PlateUi::CardFill, 16.f, PlateUi::CardRim, 2.f));
	Card->SetPadding(FMargin(16, 11));
	CardSize->SetContent(Card);
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Card->SetContent(Column);

	auto* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	Header->AddChildToHorizontalBox(PlateUi::Text(WidgetTree, TEXT("餐盘"), 18, PlateUi::Ink, true))
		->SetVerticalAlignment(VAlign_Center);
	auto* Gap = WidgetTree->ConstructWidget<USpacer>();
	Header->AddChildToHorizontalBox(Gap)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TotalText = PlateUi::Text(WidgetTree, TEXT("共 0 只"), 13, PlateUi::SubInk);
	Header->AddChildToHorizontalBox(TotalText)->SetVerticalAlignment(VAlign_Center);
	Column->AddChildToVerticalBox(Header);

	auto* DividerSize = WidgetTree->ConstructWidget<USizeBox>();
	DividerSize->SetHeightOverride(1.f);
	auto* Divider = WidgetTree->ConstructWidget<UBorder>();
	Divider->SetBrush(FSlateRoundedBoxBrush(PlateUi::Divider, 0.f));
	DividerSize->SetContent(Divider);
	Column->AddChildToVerticalBox(DividerSize)->SetPadding(FMargin(0, 7, 0, 8));

	auto* Main = WidgetTree->ConstructWidget<UHorizontalBox>();
	CountText = PlateUi::Text(WidgetTree, TEXT("0"), 36, PlateUi::Ok, true);
	Main->AddChildToHorizontalBox(CountText)->SetVerticalAlignment(VAlign_Center);
	CountUnit = PlateUi::Text(WidgetTree, TEXT("可用"), 15, PlateUi::Ok, true);
	auto* UnitSlot = Main->AddChildToHorizontalBox(CountUnit);
	UnitSlot->SetPadding(FMargin(6, 0, 0, 3));
	UnitSlot->SetVerticalAlignment(VAlign_Center);
	auto* MainGap = WidgetTree->ConstructWidget<USpacer>();
	Main->AddChildToHorizontalBox(MainGap)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	PlateRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Main->AddChildToHorizontalBox(PlateRow)->SetVerticalAlignment(VAlign_Center);
	Column->AddChildToVerticalBox(Main);

	FooterText = PlateUi::Text(WidgetTree, TEXT("可直接装盘"), 13, PlateUi::SubInk);
	FooterText->SetAutoWrapText(true);
	Column->AddChildToVerticalBox(FooterText)->SetPadding(FMargin(0, 6, 0, 0));

	auto* CardSlot = Root->AddChildToCanvas(CardSize);
	CardSlot->SetAnchors(FAnchors(0.f, 1.f));
	CardSlot->SetAlignment(FVector2D(0.f, 1.f));
	CardSlot->SetPosition(FVector2D(22.f, -66.f));
	CardSlot->SetAutoSize(true);
	CardSlot->SetZOrder(19);

	RefreshState();
	return Super::RebuildWidget();
}

void UPlateSupplyWidget::RebuildPlates()
{
	if (!PlateRow) return;
	PlateRow->ClearChildren();
	Plates.Reset();
	for (int32 Index = 0; Index < Total; ++Index)
	{
		auto* PlateSize = WidgetTree->ConstructWidget<USizeBox>();
		PlateSize->SetWidthOverride(24.f);
		PlateSize->SetHeightOverride(14.f);
		auto* Plate = WidgetTree->ConstructWidget<UBorder>();
		PlateSize->SetContent(Plate);
		PlateRow->AddChildToHorizontalBox(PlateSize)->SetPadding(FMargin(2, 0));
		Plates.Add(Plate);
	}
}

void UPlateSupplyWidget::RefreshState()
{
	if (!CountText || !CountUnit || !TotalText || !FooterText) return;
	const bool bEmpty = Available <= 0;
	const bool bLow = Available == 1;
	const FLinearColor Accent = bEmpty ? PlateUi::Bad : bLow ? PlateUi::Warn : PlateUi::Ok;
	CountText->SetText(FText::AsNumber(Available));
	CountText->SetColorAndOpacity(FSlateColor(Accent));
	CountUnit->SetColorAndOpacity(FSlateColor(Accent));
	TotalText->SetText(FText::FromString(FString::Printf(TEXT("共 %d 只"), Total)));
	FooterText->SetText(FText::FromString(bEmpty ? TEXT("请收取空盘，送去清洗")
		: bLow ? TEXT("仅余一只，记得收盘") : TEXT("可直接装盘")));
	FooterText->SetColorAndOpacity(FSlateColor(bEmpty ? PlateUi::Bad : bLow ? PlateUi::Warn : PlateUi::SubInk));
	if (Plates.Num() != Total) RebuildPlates();
	for (int32 Index = 0; Index < Plates.Num(); ++Index)
	{
		const bool bClean = Index < Available;
		Plates[Index]->SetBrush(FSlateRoundedBoxBrush(bClean ? PlateUi::PlateCleanFill : PlateUi::PlateUsedFill,
			7.f, bClean ? PlateUi::PlateCleanRim : PlateUi::PlateUsedRim, 2.f));
	}
}
