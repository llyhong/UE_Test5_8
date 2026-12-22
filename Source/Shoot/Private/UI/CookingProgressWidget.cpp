#include "UI/CookingProgressWidget.h"

#include "Machine/CookingMachine.h"
#include "Item/ItemActor.h"
#include "ShootCharacter.h"
#include "Game/BaseGameInstance.h"
#include "Game/FoodSystem.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Components/WidgetComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ConvexVolume.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SSpacer.h"

TSharedRef<SWidget> UCookingProgressWidget::RebuildWidget()
{
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	ForceVolatile(true);
	return SNew(SSpacer);
}

bool UCookingProgressWidget::ShouldShowTimer() const
{
	const ACookingMachine* Pot = Machine.Get();
	return Pot && !Pot->IsHidden() && Pot->IsCooking && !Pot->IsFinish && !Pot->OnFire
		&& Pot->GetRequiredCookTime() > KINDA_SMALL_NUMBER;
}

int32 UCookingProgressWidget::GetRemainingSeconds() const
{
	const ACookingMachine* Pot = Machine.Get();
	return Pot ? FMath::CeilToInt(FMath::Max(0.f, Pot->GetRequiredCookTime() - Pot->CurCookingTime - Pot->OverCookTime)) : 0;
}

float UCookingProgressWidget::GetProgressFraction() const
{
	const ACookingMachine* Pot = Machine.Get();
	return Pot && Pot->GetRequiredCookTime() > KINDA_SMALL_NUMBER
		? FMath::Clamp((Pot->CurCookingTime + Pot->OverCookTime) / Pot->GetRequiredCookTime(), 0.f, 1.f) : 0.f;
}

bool UCookingProgressWidget::IsShowingIngredients() const
{
	const ACookingMachine* Pot = Machine.Get();
	return ShouldShowTimer() || (Pot && SlotCapacity > 0 && !Pot->IsHidden() && !Pot->IsCooking
		&& !Pot->IsFinish && !Pot->OnFire && !Pot->Repairing && !Pot->IsWaitingForPlate());
}

void UCookingProgressWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (!Machine.IsValid()) return;

	TArray<TPair<int32, int32>> Entries;
	for (const TPair<int32, int32>& Entry : Machine->FoodMaterial)
	{
		if (Entry.Value > 0) Entries.Add(Entry);
	}
	// Keep filled slots in place when the next ingredient has a lower item ID.
	auto Rank = [this](int32 ID)
	{
		const int32 Index = IngredientEntries.IndexOfByPredicate([ID](const auto& E) { return E.Key == ID; });
		return Index == INDEX_NONE ? MAX_int32 : Index;
	};
	Entries.Sort([&](const auto& A, const auto& B)
	{
		const int32 L = Rank(A.Key), R = Rank(B.Key);
		return L == R ? A.Key < B.Key : L < R;
	});
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	const int32 UnlockCount = GI ? GI->UnlockedRecipeIDs.Num() : 0;
	if (SlotCapacity != INDEX_NONE && Entries == IngredientEntries && LastUnlockCount == UnlockCount) return;
	LastUnlockCount = UnlockCount;
	SlotCapacity = Machine->GetIngredientSlotCapacity();
	IngredientEntries = MoveTemp(Entries);
	IngredientTextures.Reset();
	for (int32 Index = 0; Index < FMath::Min(5, IngredientEntries.Num()); ++Index)
	{
		IngredientTextures.Add(GI && GI->foodSystem ? GI->foodSystem->GetItemIcon(IngredientEntries[Index].Key) : nullptr);
	}
}

int32 UCookingProgressWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
	const ACookingMachine* WaitingPot = Machine.Get();
	const bool bWaiting = WaitingPot && (WaitingPot->IsWaitingForOutputSpace() || WaitingPot->IsWaitingForPlate());
	if (!IsShowingIngredients() && !bWaiting) return Layer;
	const ACookingMachine* Pot = Machine.Get();
	const ULocalPlayer* Player = GetOwningLocalPlayer();
	FSceneViewProjectionData View;
	if (!Player || !Player->ViewportClient || !Player->ViewportClient->Viewport
		|| !Player->GetProjectionData(Player->ViewportClient->Viewport, View)) return Layer;

	const FVector2D Size = Geometry.GetLocalSize();
	const FVector Anchor = Pot->ProgressWidgetComp->GetComponentLocation();
	const FVector4 Clip = View.ComputeViewProjectionMatrix().TransformFVector4(FVector4(Anchor, 1));
	if (Clip.W <= 0) return Layer;
	if (Size.X < 48 || Size.Y < 48) return Layer;
	FConvexVolume Frustum;
	GetViewFrustumBounds(Frustum, View.ComputeViewProjectionMatrix(), true);
	bool bHasMesh = false;
	bool bMeshVisible = false;
	TInlineComponentArray<UStaticMeshComponent*> Parts(Pot);
	for (const UStaticMeshComponent* Part : Parts)
	{
		if (!Part->GetStaticMesh() || !Part->IsVisible() || Part->bHiddenInGame) continue;
		bHasMesh = true;
		bMeshVisible |= Frustum.IntersectBox(Part->Bounds.Origin, Part->Bounds.BoxExtent);
	}
	if (bHasMesh ? !bMeshVisible : FMath::Abs(Clip.X / Clip.W) > 1 || FMath::Abs(Clip.Y / Clip.W) > 1) return Layer;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CookingTimerVisibility), false, Pot);
	if (GetOwningPlayer()->GetPawn()) Query.AddIgnoredActor(GetOwningPlayer()->GetPawn());
	// Tossed ingredients remain separate actors. Their pickup UI quads can cross
	// the timer anchor even when the pot itself is clearly visible.
	for (const AItemActor* Ingredient : Pot->FoodActors) Query.AddIgnoredActor(Ingredient);
	if (Pot->GetWorld()->GetPhysicsScene() && Pot->GetWorld()->LineTraceTestByChannel(View.ViewOrigin, Anchor, ECC_Visibility, Query)) return Layer;
	FVector2D Center = Size * FVector2D(0.5 + Clip.X / Clip.W * 0.5, 0.5 - Clip.Y / Clip.W * 0.5) - FVector2D(0, 16);
	Center.X = FMath::Clamp(Center.X, 24.0, Size.X - 24.0);
	Center.Y = FMath::Clamp(Center.Y, 24.0, Size.Y - 24.0);
	const double SlotCenterY = Center.Y;
	const bool bTimer = ShouldShowTimer();
	// Anchor slots to the pot in both states. Make room for the timer above
	// them (or below near the top of the screen), without moving the food.
	if (bTimer) Center.Y += Center.Y >= 78.0 ? -54.0 : 54.0;

	const bool bAlert = Pot->IsAttentionAvailable();
	const FLinearColor Ink(0.035f, 0.04f, 0.045f, 0.94f);
	const FLinearColor Cream(0.98f, 0.95f, 0.86f);
	FLinearColor Accent = bAlert ? FLinearColor(1.f, 0.42f, 0.09f) : FLinearColor(0.95f, 0.78f, 0.35f);
	if (bAlert) Accent.A = 0.78f + 0.22f * (0.5f + 0.5f * FMath::Sin(Pot->GetWorld()->GetTimeSeconds() * 7.5f));
	const FLinearColor Tint = Style.GetColorAndOpacityTint();
	auto At = [&](FVector2D Offset, FVector2D Dimensions)
	{
		return Geometry.ToPaintGeometry(FVector2f(Dimensions), FSlateLayoutTransform(FVector2f(Center + Offset)));
	};
	static const FSlateRoundedBoxBrush Disk(FLinearColor::White, 24.f);
	auto Arc = [&](float Fraction, const FLinearColor& Color)
	{
		if (Fraction <= 0) return;
		TArray<FVector2D> Points;
		const int32 Segments = FMath::Max(1, FMath::CeilToInt(64 * Fraction));
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const double Angle = -UE_HALF_PI + UE_TWO_PI * Fraction * Index / Segments;
			Points.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * 21);
		}
		FSlateDrawElement::MakeLines(Elements, ++Layer, At(FVector2D::ZeroVector, FVector2D(48)), Points,
			ESlateDrawEffect::None, Color * Tint, true, 3.f);
	};

	const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	auto Text = [&](const FString& Label, FVector2D Position, int32 FontSize, const FLinearColor& Color, bool bCenter)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", FontSize);
		const FVector2D Bounds = Measure->Measure(Label, Font);
		if (bCenter) Position -= Bounds * 0.5;
		FSlateDrawElement::MakeText(Elements, ++Layer, At(Position, Bounds), Label, Font, ESlateDrawEffect::None, Color * Tint);
	};
	if (bWaiting)
	{
		const FString Label = Pot->IsWaitingForOutputSpace() ? TEXT("出餐台已满 · 请先取餐") : TEXT("等待干净餐盘");
		const FVector2D Bounds = Measure->Measure(Label, FCoreStyle::GetDefaultFontStyle("Regular", 13)) + FVector2D(20, 12);
		static const FSlateRoundedBoxBrush WaitingPill(FLinearColor::White, 10.f);
		FSlateDrawElement::MakeBox(Elements, ++Layer, At(-Bounds * 0.5, Bounds), &WaitingPill, ESlateDrawEffect::None, Ink * Tint);
		Text(Label, FVector2D::ZeroVector, 13, Cream, true);
		return Layer;
	}
	if (bTimer)
	{
		FSlateDrawElement::MakeBox(Elements, ++Layer, At(FVector2D(-24), FVector2D(48)), &Disk, ESlateDrawEffect::None, Ink * Tint);
		Arc(1.f, FLinearColor(0.23f, 0.24f, 0.25f));
		Arc(GetProgressFraction(), Accent);
	}
	if (bAlert)
	{
		const TArray<FVector2D> Spatula{FVector2D(-8, 11), FVector2D(2, 1), FVector2D(-2, -3),
			FVector2D(7, -12), FVector2D(13, -6), FVector2D(4, 3), FVector2D(2, 1)};
		FSlateDrawElement::MakeLines(Elements, ++Layer, At(FVector2D::ZeroVector, FVector2D(48)), Spatula,
			ESlateDrawEffect::None, Cream * Tint, true, 2.5f);
		const AShootCharacter* Character = GetOwningPlayer() ? Cast<AShootCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
		const bool bAtMachine = Character && Character->GetCookMachineItem() == Pot;
		const FString Hint = bAtMachine ? (Character->GetPickingItem() ? TEXT("空手翻面") : TEXT("待翻面")) : TEXT("翻面");
		const FVector2D HintSize = Measure->Measure(Hint, FCoreStyle::GetDefaultFontStyle("Regular", 12)) + FVector2D(16, 8);
		const bool bPutLeft = Center.X + 30 + HintSize.X > Size.X;
		const FVector2D HintPosition(bPutLeft ? -30 - HintSize.X : 30, -HintSize.Y * 0.5);
		static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 10.f);
		FSlateDrawElement::MakeBox(Elements, ++Layer, At(HintPosition, HintSize), &Pill, ESlateDrawEffect::None, Ink * Tint);
		Text(Hint, HintPosition + HintSize * 0.5, 12, Cream, true);
	}
	else if (bTimer)
	{
		const int32 Seconds = GetRemainingSeconds();
		Text(FString::Printf(TEXT("%ds"), Seconds), FVector2D::ZeroVector, Seconds >= 100 ? 11 : 14, Cream, true);
		if (Pot->HasPerformedAttention())
		{
			const TArray<FVector2D> Check{FVector2D(10, 17), FVector2D(13, 20), FVector2D(19, 13)};
			FSlateDrawElement::MakeLines(Elements, ++Layer, At(FVector2D::ZeroVector, FVector2D(48)), Check,
				ESlateDrawEffect::None, FLinearColor(0.48f, 0.86f, 0.55f) * Tint, true, 2.f);
		}
	}

	// One socket per ingredient unit: two eggs occupy two circles. Keep longer
	// recipes compact by reserving the last visible socket for an overflow count.
	int32 Filled = 0;
	for (const auto& Entry : IngredientEntries) Filled += Entry.Value;
	const int32 Total = FMath::Max(SlotCapacity, Filled);
	if (Total <= 0) return Layer;
	constexpr float Diameter = 46.f, Step = 50.f;
	const int32 Available = FMath::Clamp(FMath::FloorToInt((Size.X - Diameter) / Step) + 1, 1, 5);
	const int32 Visible = FMath::Min(Total, Available);
	const double Width = Diameter + (Visible - 1) * Step;
	const double Left = FMath::Clamp(Center.X - Width * .5, 0.0, Size.X - Width) - Center.X;
	const double RowTop = SlotCenterY - Center.Y - Diameter * .5;
	static const FSlateRoundedBoxBrush FilledSlot(FLinearColor(1, .98f, .91f), Diameter / 2);
	static const FSlateRoundedBoxBrush EmptySlot(FLinearColor(.10f, .075f, .045f, .40f), Diameter / 2,
		FLinearColor(1, .98f, .91f, .95f), 4.f);
	static const FSlateRoundedBoxBrush Shadow(FLinearColor(0, 0, 0, .35f), Diameter / 2);
	int32 EntryIndex = 0, UsedFromEntry = 0;
	for (int32 Index = 0; Index < Visible; ++Index)
	{
		const FVector2D Pos(Left + Index * Step, RowTop);
		const FVector2D Mid = Pos + FVector2D(Diameter * .5);
		const bool bOverflow = Index == Visible - 1 && Total > Visible;
		const bool bFilled = bTimer && Index < Filled;
		auto Circle = [&](const FSlateRoundedBoxBrush& Brush, FVector2D Offset)
		{
			FSlateDrawElement::MakeBox(Elements, ++Layer, At(Pos + Offset, FVector2D(Diameter)), &Brush,
				ESlateDrawEffect::None, Brush.TintColor.GetSpecifiedColor() * Tint);
		};
		Circle(Shadow, FVector2D(0, 2));
		Circle(bFilled && !bOverflow ? FilledSlot : EmptySlot, FVector2D::ZeroVector);
		if (bOverflow)
		{
			Text(FString::Printf(TEXT("+%d"), Total - Index), Mid, 13, Cream, true);
		}
		else if (bFilled)
		{
			if (IngredientTextures.IsValidIndex(EntryIndex) && IngredientTextures[EntryIndex])
			{
				FSlateBrush Icon;
				Icon.SetResourceObject(IngredientTextures[EntryIndex]);
				Icon.DrawAs = ESlateBrushDrawType::Image;
				FSlateDrawElement::MakeBox(Elements, ++Layer, At(Pos, FVector2D(Diameter)), &Icon,
					ESlateDrawEffect::None, Tint);
			}
			else
			{
				// A missing icon should still be distinguishable from an empty slot.
				const auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
				const int32 ID = IngredientEntries[EntryIndex].Key;
				const FString Name = GI && GI->foodSystem ? GI->foodSystem->GetItemDisplayName(ID) : FString::FromInt(ID);
				Text(Name.Left(2), Mid, 12, Ink, true);
			}
			if (++UsedFromEntry == IngredientEntries[EntryIndex].Value) { ++EntryIndex; UsedFromEntry = 0; }
		}
		else
		{
			const auto PlusGeometry = At(Mid, FVector2D(Diameter));
			for (FVector2D Axis : {FVector2D(8, 0), FVector2D(0, 8)})
				FSlateDrawElement::MakeLines(Elements, ++Layer, PlusGeometry, {-Axis, Axis},
					ESlateDrawEffect::None, Cream * Tint, true, 4.f);
		}
	}

	return Layer;
}
