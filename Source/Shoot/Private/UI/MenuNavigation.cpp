#include "UI/MenuNavigation.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"

namespace MenuNavigation
{
	static FLinearColor Color(const TCHAR* Hex)
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	}

	UImage* Image(UWidgetTree* Tree, const TCHAR* Asset, float Size)
	{
		const FString Path = FString::Printf(TEXT("/Game/UI/Navigation/%s.%s"), Asset, Asset);
		auto* Icon = Tree->ConstructWidget<UImage>();
		FSlateBrush Brush;
		Brush.SetResourceObject(LoadObject<UTexture2D>(nullptr, *Path));
		Brush.SetImageSize(FVector2D(Size));
		Brush.TintColor = FSlateColor::UseForeground();
		Icon->SetBrush(Brush);
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Icon;
	}

	void StyleIcon(UButton* Button, bool bSelected)
	{
		const auto Ink = Color(TEXT("493B30"));
		const auto Cream = Color(TEXT("FFF4D5"));
		const auto Gold = Color(TEXT("F0C758"));
		FButtonStyle Style;
		Style.SetNormal(FSlateRoundedBoxBrush(bSelected ? Gold : Ink, 32.f));
		Style.SetHovered(FSlateRoundedBoxBrush(bSelected ? Gold : Color(TEXT("635042")), 32.f));
		Style.SetPressed(FSlateRoundedBoxBrush(Gold, 32.f));
		Style.SetNormalForeground(bSelected ? Ink : Cream);
		Style.SetHoveredForeground(bSelected ? Ink : Gold);
		Style.SetPressedForeground(Ink);
		Style.SetNormalPadding(FMargin(6));
		Style.SetPressedPadding(FMargin(6,8,6,4));
		Button->SetStyle(Style);
	}

	void IconButton(UWidgetTree* Tree, UButton* Button, const TCHAR* Asset, const FText& Hint)
	{
		Button->SetContent(Image(Tree, Asset, 34.f));
		auto* Slot = CastChecked<UButtonSlot>(Button->GetContent()->Slot);
		Slot->SetHorizontalAlignment(HAlign_Center);
		Slot->SetVerticalAlignment(VAlign_Center);
		Slot->SetPadding(FMargin(0));
		Button->SetToolTipText(Hint);
		StyleIcon(Button, false);
	}

	void Back(UWidgetTree* Tree, UButton* Button, const FText& Hint)
	{
		IconButton(Tree, Button, TEXT("Back"), Hint);
	}

	FButtonStyle TabStyle(bool bSelected)
	{
		const auto Ink = Color(TEXT("503E30"));
		FButtonStyle Style;
		Style.SetNormal(FSlateNoResource());
		Style.SetHovered(FSlateNoResource());
		Style.SetPressed(FSlateNoResource());
		Style.SetNormalForeground(bSelected ? Ink : Color(TEXT("807663")));
		Style.SetHoveredForeground(bSelected ? Ink : Color(TEXT("AB7926")));
		Style.SetPressedForeground(Ink);
		Style.SetNormalPadding(FMargin(0));
		Style.SetPressedPadding(FMargin(0));
		return Style;
	}
}

#include "UI/MenuNavigationLibrary.h"

void UMenuNavigationLibrary::ApplyBackIcon(UButton* Button, FText ActionLabel)
{
	if (Button)
		if (auto* Tree = Button->GetTypedOuter<UWidgetTree>())
			MenuNavigation::Back(Tree, Button, ActionLabel);
}
