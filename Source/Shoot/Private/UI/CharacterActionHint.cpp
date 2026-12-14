#include "UI/CharacterActionHint.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SWidget> UCharacterActionHint::RebuildWidget()
{
	static const FSlateRoundedBoxBrush KeyBrush(FLinearColor(0.08f, 0.054f, 0.038f, 0.97f), 5.f,
		FLinearColor(0.88f, 0.78f, 0.62f), 1.5f);
	static const FSlateRoundedBoxBrush ActionBrush(FLinearColor(0.045f, 0.032f, 0.026f, 0.95f), 15.f);
	const FLinearColor Cream(1.f, 0.95f, 0.84f);
	KeyCap = SNew(SBorder).BorderImage(&KeyBrush).Padding(FMargin(7, 1))
		[ SAssignNew(KeyText, STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).ColorAndOpacity(Cream) ];
	Badge = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[KeyCap.ToSharedRef()]
		+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
		[ SNew(SBorder).BorderImage(&ActionBrush).Padding(FMargin(15, 4))
			[ SAssignNew(ActionText, STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 16)).ColorAndOpacity(Cream) ] ];
	return SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top)[Badge.ToSharedRef()];
}

void UCharacterActionHint::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Badge.Reset();
	KeyCap.Reset();
	KeyText.Reset();
	ActionText.Reset();
}

void UCharacterActionHint::SetAction(const FString& Key, const FString& Action)
{
	if (!KeyCap || !ActionText) return;
	KeyCap->SetVisibility(Key.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	if (KeyText->GetText().ToString() != Key) KeyText->SetText(FText::FromString(Key));
	if (ActionText->GetText().ToString() != Action) ActionText->SetText(FText::FromString(Action));
}

void UCharacterActionHint::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const APlayerController* PC = GetOwningPlayer();
	const APawn* Pawn = GetOwningPlayerPawn();
	FVector2D Screen;
	if (!PC || !Pawn || !PC->ProjectWorldLocationToScreen(Pawn->GetActorLocation(), Screen, false))
	{
		Badge->SetVisibility(EVisibility::Hidden);
		return;
	}
	FVector2D Anchor;
	USlateBlueprintLibrary::ScreenToWidgetLocal(this, Geometry, Screen, Anchor);
	const FVector2D View = Geometry.GetLocalSize();
	const FVector2D Extent = Badge->GetDesiredSize();
	if (Anchor.X < 0 || Anchor.X > View.X || Anchor.Y < 0 || Anchor.Y > View.Y || Extent.X + 12 > View.X)
	{
		Badge->SetVisibility(EVisibility::Hidden);
		return;
	}
	constexpr double CharacterSideOffset = 76.0;
	const double Right = Anchor.X + CharacterSideOffset;
	const double X = Right + Extent.X <= View.X - 6 ? Right : Anchor.X - CharacterSideOffset - Extent.X;
	const double Y = Anchor.Y - Extent.Y * 0.5;
	Badge->SetRenderTransform(FSlateRenderTransform(FVector2f(
		FMath::Clamp(X, 6., View.X - Extent.X - 6.), FMath::Clamp(Y, 6., FMath::Max(6., View.Y - Extent.Y - 6.)))));
	Badge->SetVisibility(EVisibility::HitTestInvisible);
}
