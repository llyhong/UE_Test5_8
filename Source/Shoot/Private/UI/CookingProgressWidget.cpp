#include "UI/CookingProgressWidget.h"

#include "Machine/CookingMachine.h"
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
	const APlayerController* PC = GetOwningPlayer();
	const AShootCharacter* Character = PC ? Cast<AShootCharacter>(PC->GetPawn()) : nullptr;
	return ShouldShowTimer() && Character && Character->GetCookMachineItem() == Machine.Get();
}

void UCookingProgressWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (!IsShowingIngredients()) return;

	TArray<TPair<int32, int32>> Entries;
	for (const TPair<int32, int32>& Entry : Machine->FoodMaterial)
	{
		if (Entry.Value > 0) Entries.Add(Entry);
	}
	Entries.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
	if (Entries == IngredientEntries) return;
	IngredientEntries = MoveTemp(Entries);
	IngredientTextures.Reset();
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	for (int32 Index = 0; Index < FMath::Min(4, IngredientEntries.Num()); ++Index)
	{
		IngredientTextures.Add(GI && GI->foodSystem ? GI->foodSystem->GetItemIcon(IngredientEntries[Index].Key) : nullptr);
	}
}

int32 UCookingProgressWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
	if (!ShouldShowTimer()) return Layer;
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
	if (Pot->GetWorld()->GetPhysicsScene() && Pot->GetWorld()->LineTraceTestByChannel(View.ViewOrigin, Anchor, ECC_Visibility, Query)) return Layer;
	FVector2D Center = Size * FVector2D(0.5 + Clip.X / Clip.W * 0.5, 0.5 - Clip.Y / Clip.W * 0.5) - FVector2D(0, 16);
	Center.X = FMath::Clamp(Center.X, 24.0, Size.X - 24.0);
	Center.Y = FMath::Clamp(Center.Y, 24.0, Size.Y - 24.0);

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
	FSlateDrawElement::MakeBox(Elements, ++Layer, At(FVector2D(-24), FVector2D(48)), &Disk, ESlateDrawEffect::None, Ink * Tint);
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
	Arc(1.f, FLinearColor(0.23f, 0.24f, 0.25f));
	Arc(GetProgressFraction(), Accent);

	const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	auto Text = [&](const FString& Label, FVector2D Position, int32 FontSize, const FLinearColor& Color, bool bCenter)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", FontSize);
		const FVector2D Bounds = Measure->Measure(Label, Font);
		if (bCenter) Position -= Bounds * 0.5;
		FSlateDrawElement::MakeText(Elements, ++Layer, At(Position, Bounds), Label, Font, ESlateDrawEffect::None, Color * Tint);
	};
	if (bAlert)
	{
		const TArray<FVector2D> Spatula{FVector2D(-8, 11), FVector2D(2, 1), FVector2D(-2, -3),
			FVector2D(7, -12), FVector2D(13, -6), FVector2D(4, 3), FVector2D(2, 1)};
		FSlateDrawElement::MakeLines(Elements, ++Layer, At(FVector2D::ZeroVector, FVector2D(48)), Spatula,
			ESlateDrawEffect::None, Cream * Tint, true, 2.5f);
		const AShootCharacter* Character = GetOwningPlayer() ? Cast<AShootCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
		const FString Hint = IsShowingIngredients() ? (Character->GetPickingItem() ? TEXT("空手翻面") : TEXT("E 翻面")) : TEXT("翻面");
		const FVector2D HintSize = Measure->Measure(Hint, FCoreStyle::GetDefaultFontStyle("Regular", 12)) + FVector2D(16, 8);
		const bool bPutLeft = Center.X + 30 + HintSize.X > Size.X;
		const FVector2D HintPosition(bPutLeft ? -30 - HintSize.X : 30, -HintSize.Y * 0.5);
		static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 10.f);
		FSlateDrawElement::MakeBox(Elements, ++Layer, At(HintPosition, HintSize), &Pill, ESlateDrawEffect::None, Ink * Tint);
		Text(Hint, HintPosition + HintSize * 0.5, 12, Cream, true);
	}
	else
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

	if (IsShowingIngredients() && !IngredientEntries.IsEmpty())
	{
		const int32 Count = FMath::Min(4, IngredientEntries.Num());
		const bool bMore = IngredientEntries.Num() > Count;
		const float Width = Count * 28.f + (bMore ? 26.f : 0.f);
		const float Start = FMath::Clamp(Center.X - Width * 0.5, 2.0, FMath::Max(2.0, Size.X - Width - 2.0)) - Center.X;
		const float RowY = (bAlert && Center.Y >= 60) || Center.Y + 58 > Size.Y ? -58.f : 30.f;
		static const FSlateRoundedBoxBrush Tile(FLinearColor::White, 5.f);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D Position(Start + Index * 28.f, RowY);
			FSlateDrawElement::MakeBox(Elements, ++Layer, At(Position, FVector2D(26)), &Tile, ESlateDrawEffect::None, Ink * Tint);
			if (IngredientTextures.IsValidIndex(Index) && IngredientTextures[Index])
			{
				FSlateBrush Icon;
				Icon.SetResourceObject(IngredientTextures[Index]);
				Icon.ImageSize = FVector2D(22);
				Icon.DrawAs = ESlateBrushDrawType::Image;
				FSlateDrawElement::MakeBox(Elements, ++Layer, At(Position + FVector2D(2), FVector2D(22)), &Icon,
					ESlateDrawEffect::None, Tint);
			}
			else Text(TEXT("?"), Position + FVector2D(13), 12, Cream, true);
			if (IngredientEntries[Index].Value > 1)
			{
				FSlateDrawElement::MakeBox(Elements, ++Layer, At(Position + FVector2D(10, 15), FVector2D(17, 13)), &Tile,
					ESlateDrawEffect::None, Ink * Tint);
				Text(FString::Printf(TEXT("%d"), IngredientEntries[Index].Value), Position + FVector2D(18, 21), 9, Cream, true);
			}
		}
		if (bMore) Text(FString::Printf(TEXT("+%d"), IngredientEntries.Num() - Count), FVector2D(Start + Count * 28.f + 13, RowY + 13), 10, Cream, true);
	}
	return Layer;
}
