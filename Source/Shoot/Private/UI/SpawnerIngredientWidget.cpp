#include "UI/SpawnerIngredientWidget.h"
#include "Item/FoodSpawner.h"
#include "ShootCharacter.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Interaction/InteractionConfig.h"
#include "Styling/CoreStyle.h"

namespace
{
	UTextBlock* Label(UWidgetTree& Tree, const FString& Text, int32 FontSize)
	{
		auto* Widget = Tree.ConstructWidget<UTextBlock>();
		Widget->SetText(FText::FromString(Text));
		Widget->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", FontSize));
		Widget->SetColorAndOpacity(FLinearColor(0.16f, 0.22f, 0.18f));
		Widget->SetJustification(ETextJustify::Center);
		return Widget;
	}
}

void USpawnerIngredientButton::Choose()
{
	if (Menu.IsValid()) Menu->Select(ItemID);
}

void USpawnerIngredientWidget::Open(AFoodSpawner& Target, AShootCharacter& Character)
{
	Spawner = &Target;
	Player = &Character;
	SetIsFocusable(true);
	AddToPlayerScreen(85);
	Refresh();
	if (auto* PC = GetOwningPlayer())
	{
		bPreviousCursor = PC->bShowMouseCursor;
		bInputCaptured = true;
		Character.GetCharacterMovement()->StopMovementImmediately();
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
		SetKeyboardFocus();
	}
}

TSharedRef<SWidget> USpawnerIngredientWidget::RebuildWidget()
{
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	auto* Outside = WidgetTree->ConstructWidget<UButton>();
	FButtonStyle Invisible;
	Invisible.Normal.DrawAs = Invisible.Hovered.DrawAs = Invisible.Pressed.DrawAs = ESlateBrushDrawType::NoDrawType;
	Outside->SetStyle(Invisible);
	Outside->SetIsEnabled(true);
	Outside->OnClicked.AddDynamic(this, &USpawnerIngredientWidget::Close);
	auto* OutsideSlot = Root->AddChildToCanvas(Outside);
	OutsideSlot->SetAnchors(FAnchors(0, 0, 1, 1));
	OutsideSlot->SetOffsets(FMargin(0));
	Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.96f, 0.94f, 0.86f, 0.99f), 14.f));
	Panel->SetPadding(FMargin(14, 10));
	auto* PanelSlot = Root->AddChildToCanvas(Panel);
	PanelSlot->SetZOrder(1);
	PanelSlot->SetAlignment(FVector2D(0.5, 1));
	PanelSlot->SetSize(FVector2D(430, 300));
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(Column);
	Column->AddChild(Label(*WidgetTree, TEXT("更换食材"), 19));
	Status = Label(*WidgetTree, TEXT("选择已有食材，切换不消耗库存"), 11);
	Column->AddChild(Status);
	auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	Scroll->SetAllowOverscroll(false);
	Column->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Grid = WidgetTree->ConstructWidget<UUniformGridPanel>();
	Grid->SetSlotPadding(FMargin(3, 5));
	Scroll->AddChild(Grid);
	Column->AddChild(Label(*WidgetTree, TEXT("F / Esc 关闭 · 点击空白处取消"), 11));
	return Super::RebuildWidget();
}

void USpawnerIngredientWidget::Refresh()
{
	if (!Spawner.IsValid() || !Grid) return;
	const auto Options = Spawner->GetIngredientOptions(Player.Get());
	FString Signature = FString::FromInt(Spawner->GetSelectedIngredientID());
	for (const auto& Option : Options) Signature += FString::Printf(TEXT("|%d:%d"), Option.ItemID, Option.Quantity);
	if (Signature == LastSignature) return;
	LastSignature = Signature;
	Grid->ClearChildren();
	Status->SetText(FText::FromString(Options.IsEmpty() ? TEXT("还没有可取用的食材，先收集或补货") : TEXT("选择已有食材，切换不消耗库存")));
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		const auto& Option = Options[Index];
		auto* Button = WidgetTree->ConstructWidget<USpawnerIngredientButton>();
		Button->Menu = this;
		Button->ItemID = Option.ItemID;
		Button->SetIsEnabled(Option.Quantity != 0);
		Button->SetToolTipText(FText::FromString(Option.Name));
		Button->OnClicked.AddDynamic(Button, &USpawnerIngredientButton::Choose);
		const bool bCurrent = Option.ItemID == Spawner->GetSelectedIngredientID();
		FButtonStyle Style;
		Style.Normal = FSlateRoundedBoxBrush(bCurrent ? FLinearColor(.55f, .72f, .58f) : FLinearColor(.86f, .86f, .76f), 8.f);
		Style.Hovered = FSlateRoundedBoxBrush(FLinearColor(.67f, .81f, .64f), 8.f);
		Style.Pressed = FSlateRoundedBoxBrush(FLinearColor(.46f, .66f, .48f), 8.f);
		Button->SetStyle(Style);
		auto* Content = WidgetTree->ConstructWidget<UVerticalBox>();
		Button->SetContent(Content);
		auto* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(56);
		Size->SetHeightOverride(48);
		auto* Icon = WidgetTree->ConstructWidget<UImage>();
		Icon->SetBrushFromTexture(Option.Icon);
		Size->SetContent(Icon);
		Content->AddChildToVerticalBox(Size)->SetHorizontalAlignment(HAlign_Center);
		Content->AddChild(Label(*WidgetTree, Option.Name, 11));
		const FString Count = Option.Quantity < 0 ? TEXT("无限") : FString::Printf(TEXT("×%d"), Option.Quantity);
		Content->AddChild(Label(*WidgetTree, bCurrent ? Count + TEXT(" · 当前") : Count, 10));
		Grid->AddChildToUniformGrid(Button, Index / 5, Index % 5);
	}
}

void USpawnerIngredientWidget::Select(int32 ItemID)
{
	if (Spawner.IsValid() && Player.IsValid() && Spawner->SelectIngredient(ItemID, Player.Get())) Close();
	else
	{
		LastSignature.Reset();
		Refresh();
		if (Status) Status->SetText(FText::FromString(TEXT("食材库存已变化，请重新选择")));
	}
}

void USpawnerIngredientWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (!Spawner.IsValid() || !Player.IsValid() || Spawner->IsDayLocked() || Spawner->IsHidden()
		|| !Spawner->bIngredientUnlocked || Player->CharacterState == ECharacterState::ECS_Dead
		|| Player->GetInteractionDistanceTo(Spawner.Get()) > 240.f * InteractionScale::Get())
	{
		Close();
		return;
	}
	FVector2D Position;
	if (Panel && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(GetOwningPlayer(), Spawner->GetSelectionAnchor(), Position, true))
	{
		const auto Size = Geometry.GetLocalSize();
		if (Size.X > 0 && Size.Y > 0)
		{
			const FVector2D PanelSize(FMath::Min(430.0, FMath::Max(220.0, Size.X - 16)), FMath::Min(300.0, FMath::Max(140.0, Size.Y - 16)));
			Position.X = FMath::Clamp(Position.X, PanelSize.X * .5 + 8, Size.X - PanelSize.X * .5 - 8);
			Position.Y = FMath::Clamp(Position.Y, PanelSize.Y + 8, Size.Y - 8);
			auto* PositionSlot = CastChecked<UCanvasPanelSlot>(Panel->Slot);
			PositionSlot->SetSize(PanelSize);
			PositionSlot->SetPosition(Position);
		}
	}
	else if (Panel) { Close(); return; }
	RefreshElapsed += DeltaTime;
	if (RefreshElapsed >= .25f) { RefreshElapsed = 0.f; Refresh(); }
}

FReply USpawnerIngredientWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::F || Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::Gamepad_FaceButton_Right)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void USpawnerIngredientWidget::RestoreInput()
{
	if (!bInputCaptured) return;
	bInputCaptured = false;
	if (auto* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = bPreviousCursor;
	}
}

void USpawnerIngredientWidget::Close()
{
	RestoreInput();
	if (Player.IsValid()) Player->CloseSpawnerSelection();
	else RemoveFromParent();
}

void USpawnerIngredientWidget::NativeDestruct()
{
	RestoreInput();
	Super::NativeDestruct();
}
