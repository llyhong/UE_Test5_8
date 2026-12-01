#include "UI/ShopGrowthSign.h"
#include "Game/ShopGrowth.h"
#include "Game/BaseGameInstance.h"
#include "Game/FoodSystem.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UShopGrowthSign::RebuildWidget()
{
	if (WidgetTree->RootWidget) return Super::RebuildWidget();
	Frame = WidgetTree->ConstructWidget<UBorder>();
	WidgetTree->RootWidget = Frame;
	Frame->SetPadding(FMargin(14, 8));
	Frame->SetVerticalAlignment(VAlign_Center);
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(Column);
	auto MakeLabel = [&](int32 Size, const TCHAR* Type)
	{
		auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetFont(FCoreStyle::GetDefaultFontStyle(FName(Type), Size));
		Label->SetJustification(ETextJustify::Center);
		Column->AddChildToVerticalBox(Label)->SetPadding(FMargin(0, 1));
		return Label;
	};
	Caption = MakeLabel(26, TEXT("Regular"));
	auto* ArtBox = WidgetTree->ConstructWidget<USizeBox>();
	ArtBox->SetWidthOverride(92);
	ArtBox->SetHeightOverride(92);
	Illustration = WidgetTree->ConstructWidget<UImage>();
	ArtBox->SetContent(Illustration);
	Column->AddChildToVerticalBox(ArtBox)->SetHorizontalAlignment(HAlign_Center);
	Title = MakeLabel(30, TEXT("Bold"));
	return Super::RebuildWidget();
}

void UShopGrowthSign::SetDoor(int32 Rank, const FString& Name, bool bOpen)
{
	if (!Frame) return;
	const FString Key = FString::Printf(TEXT("%d:%d:%s"), Rank, bOpen, *Name);
	if (DisplayKey == Key) return;
	DisplayKey = Key;
	const FLinearColor Beige(FColor::FromHex(TEXT("FFEDBF")));
	const FLinearColor Edge(FColor::FromHex(Rank >= 3 ? TEXT("F9C953") : TEXT("A76A40")));
	const FLinearColor Wood(FColor::FromHex(Rank >= 2 ? TEXT("542E23") : TEXT("7A4729")));
	Frame->SetBrush(FSlateRoundedBoxBrush(Wood, 20, Edge, Rank >= 3 ? 12.f : 5.f));
	Illustration->SetVisibility(ESlateVisibility::Collapsed);
	CastChecked<USizeBox>(Illustration->GetParent())->SetVisibility(ESlateVisibility::Collapsed);
	const FString TitleText = Rank >= 2 ? (Name.IsEmpty() ? TEXT("林间小店") : Name)
		: (bOpen ? TEXT("营业中") : TEXT("今日打烊"));
	Title->SetText(FText::FromString(TitleText));
	Caption->SetText(FText::FromString(Rank >= 2 ? ShopGrowth::ChapterName(Rank) : TEXT("林间小店")));
	Title->SetColorAndOpacity(FSlateColor(Beige));
	Caption->SetColorAndOpacity(FSlateColor(Beige));
}

void UShopGrowthSign::SetMenu(const UBaseGameInstance& GI, int32 FoodID)
{
	if (!Frame) return;
	const bool bSignature = ShopGrowth::Read(&GI) && ShopGrowth::Read(&GI)->IsSignature(FoodID);
	const FString Key = FString::Printf(TEXT("Dish:%d:%d"), FoodID, bSignature);
	if (DisplayKey == Key) return;
	DisplayKey = Key;
	const FLinearColor Ink(FColor::FromHex(TEXT("5D3925")));
	Frame->SetBrush(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("FFF0C8"))), 10,
		FLinearColor(FColor::FromHex(TEXT("9A663D"))), 6.f));
	Caption->SetText(FText::FromString(bSignature ? TEXT("本店招牌 · 自研菜单") : TEXT("自研菜单")));
	Title->SetText(FText::FromString(ShopGrowth::DishName(GI, FoodID)));
	Caption->SetColorAndOpacity(FSlateColor(Ink));
	Title->SetColorAndOpacity(FSlateColor(Ink));
	if (GI.foodSystem)
	{
		auto* Texture = GI.foodSystem->GetFoodIcon(FoodID);
		Illustration->SetBrushFromTexture(Texture);
		CastChecked<USizeBox>(Illustration->GetParent())->SetVisibility(Texture ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}
