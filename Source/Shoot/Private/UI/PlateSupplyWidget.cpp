#include "UI/PlateSupplyWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

namespace PlateUi
{
	const FLinearColor CardFill = FLinearColor(FColor::FromHex(TEXT("FFFAEE")));
	const FLinearColor CardRim = FLinearColor(FColor::FromHex(TEXT("D4AA60")));
	const FLinearColor Ink = FLinearColor(FColor::FromHex(TEXT("6B4A28")));
	const FLinearColor Ok = FLinearColor(FColor::FromHex(TEXT("5F7C33")));
	const FLinearColor Warn = FLinearColor(FColor::FromHex(TEXT("B0722A")));
	const FLinearColor Bad = FLinearColor(FColor::FromHex(TEXT("B23E2E")));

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

	auto* Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(FSlateRoundedBoxBrush(PlateUi::CardFill, 12.f, PlateUi::CardRim, 1.f));
	Card->SetPadding(FMargin(11.f, 4.f));
	auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Card->SetContent(Row);
	Row->AddChildToHorizontalBox(PlateUi::Text(WidgetTree, TEXT("可用餐盘"), 14, PlateUi::Ink))
		->SetVerticalAlignment(VAlign_Center);
	CountText = PlateUi::Text(WidgetTree, TEXT(""), 16, PlateUi::Ok, true);
	auto* CountSlot = Row->AddChildToHorizontalBox(CountText);
	CountSlot->SetVerticalAlignment(VAlign_Center);
	CountSlot->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));

	auto* CardSlot = Root->AddChildToCanvas(Card);
	CardSlot->SetAnchors(FAnchors(0.f, 1.f));
	CardSlot->SetAlignment(FVector2D(0.f, 1.f));
	CardSlot->SetPosition(FVector2D(22.f, -66.f));
	CardSlot->SetAutoSize(true);
	CardSlot->SetZOrder(19);

	RefreshState();
	return Super::RebuildWidget();
}

void UPlateSupplyWidget::RefreshState()
{
	if (!CountText) return;
	FString Status = FString::Printf(TEXT("%d/%d"), Available, Total);
	FLinearColor Color = PlateUi::Ok;
	if (Available == 0)
	{
		Status += TEXT(" · 去洗盘");
		Color = PlateUi::Bad;
	}
	else if (Available == 1)
	{
		Color = PlateUi::Warn;
	}
	CountText->SetText(FText::FromString(Status));
	CountText->SetColorAndOpacity(FSlateColor(Color));
}
