#include "UI/MenuNavigation.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/UserWidget.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "CommonActivatableWidget.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Input/CommonUIActionRouterBase.h"


namespace MenuNavigation
{
	void SetMenuWindow(UCanvasPanelSlot* Slot)
	{
		if (!Slot) return;
		// 左右各留 13%、上下各留 9%：窗口居中且不全屏（74% × 82%，接近参考的大面板）。
		// 任务清单由 HUD 独立挂到最上层，不受这里留白变化影响。
		// 改这里的比例即可统一调整所有菜单窗口大小。
		Slot->SetAnchors(FAnchors(1.f - MenuWindowRight, .09f, MenuWindowRight, .91f));
		Slot->SetOffsets(FMargin(0.f));
		Slot->SetAlignment(FVector2D::ZeroVector);
		Slot->SetAutoSize(false);
	}

	void RestoreGameInput(UCommonActivatableWidget& Widget, bool bShowCursor)
	{
		const bool bWasActivated = Widget.IsActivated();
		Widget.DeactivateWidget();
		if (APlayerController* PC = Widget.GetOwningPlayer())
		{
			if (auto* Router = UCommonUIActionRouterBase::Get(Widget);
				bWasActivated && Router && Router->GetActiveInputMode() == ECommonInputMode::Menu)
			{
				// An inactive screen can remain in the viewport and retain the router's last menu config.
				Router->SetActiveUIInputConfig(FUIInputConfig(ECommonInputMode::All, EMouseCaptureMode::NoCapture), &Widget);
			}
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = bShowCursor;
		}
	}

	static FLinearColor Color(const TCHAR* Hex)
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	}

	UImage* Image(UWidgetTree* Tree, const TCHAR* Asset, float Size)
	{
		const FString Path = Asset[0] == TEXT('/') ? FString(Asset)
			: FString::Printf(TEXT("/Game/UI/Navigation/%s.%s"), Asset, Asset);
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

namespace
{
	/** 在控件树（含嵌套 UserWidget）里找持有焦点的按钮并触发点击 */
	bool PressFocusedInTree(UWidgetTree* Tree, const TSharedPtr<SWidget>& Focused)
	{
		if (!Tree)
		{
			return false;
		}
		bool bClicked = false;
		Tree->ForEachWidget([&](UWidget* Widget)
		{
			if (bClicked)
			{
				return;
			}
			if (UButton* B = Cast<UButton>(Widget))
			{
				if (B->GetIsEnabled() && B->TakeWidget() == Focused)
				{
					B->OnClicked.Broadcast();
					bClicked = true;
				}
			}
			else if (UUserWidget* Nested = Cast<UUserWidget>(Widget))
			{
				if (PressFocusedInTree(Nested->WidgetTree, Focused))
				{
					bClicked = true;
				}
			}
		});
		return bClicked;
	}
}

bool UMenuNavigationLibrary::PressFocusedButton(UUserWidget* Host)
{
	if (!Host || !Host->GetOwningLocalPlayer())
	{
		return false;
	}
	TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetUserFocusedWidget(
		Host->GetOwningLocalPlayer()->GetControllerId());
	if (!Focused)
	{
		return false;
	}
	return PressFocusedInTree(Host->WidgetTree, Focused);
}
