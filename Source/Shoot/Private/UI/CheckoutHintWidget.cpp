#include "UI/CheckoutHintWidget.h"
#include "NPC/GuestCharacter.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "SceneView.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SSpacer.h"

TSharedRef<SWidget> UCheckoutHintWidget::RebuildWidget()
{
	ForceVolatile(true);
	return SNew(SSpacer);
}

void UCheckoutHintWidget::ShowCustomer(AGuestCharacter* Customer, bool bCanCollect)
{
	if (Customer && WaitingCustomer.Get() != Customer)
		ArrivalTime = GetWorld()->GetTimeSeconds();
	WaitingCustomer = Customer;
	bShowKey = bCanCollect;
	SetVisibility(Customer ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

int32 UCheckoutHintWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
	const AGuestCharacter* Guest = WaitingCustomer.Get();
	if (!Guest || Guest->GuestState != EGuestState::WaitingToPay || !Guest->HasUnpaidBill()) return Layer;
	const ULocalPlayer* Player = GetOwningLocalPlayer();
	FSceneViewProjectionData View;
	if (!Player || !Player->ViewportClient || !Player->ViewportClient->Viewport ||
		!Player->GetProjectionData(Player->ViewportClient->Viewport, View)) return Layer;

	const FVector2D Size = Geometry.GetLocalSize();
	const FVector2D Badge(166, 44);
	const FVector2D Center = Size * 0.5;
	const FVector2D Limit = Center - Badge * 0.5 - FVector2D(16, FMath::Min(100., Size.Y * 0.14));
	if (Limit.X <= 0 || Limit.Y <= 0) return Layer;
	const FVector Anchor = Guest->GetActorLocation() + FVector(0, 0, 144);
	const FVector4 Clip = View.ComputeViewProjectionMatrix().TransformFVector4(FVector4(Anchor, 1));
	FVector2D Offset(Clip.X * Center.X, -Clip.Y * Center.Y);
	if (Clip.W > 0) Offset /= Clip.W;
	const double Overflow = FMath::Max(FMath::Abs(Offset.X) / Limit.X, FMath::Abs(Offset.Y) / Limit.Y);
	const bool bEdge = Clip.W <= 0 || Overflow > 1.;
	const FVector2D Direction = Offset.IsNearlyZero() ? FVector2D(0, 1) : Offset.GetSafeNormal();
	if (bEdge)
		Offset = Direction / FMath::Max(FMath::Abs(Direction.X) / Limit.X, FMath::Abs(Direction.Y) / Limit.Y);
	const FVector2D Origin = Center + Offset - Badge * 0.5;
	auto At = [&](FVector2D Position, FVector2D Dimensions)
	{
		return Geometry.ToPaintGeometry(FVector2f(Dimensions), FSlateLayoutTransform(FVector2f(Origin + Position)));
	};
	static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 15.f);
	static const FSlateRoundedBoxBrush Coin(FLinearColor::White, 16.f);
	const FLinearColor Gold(1.f, 0.63f, 0.12f);
	const FLinearColor Ink(0.095f, 0.043f, 0.014f, 0.98f);
	const double Age = GetWorld()->GetTimeSeconds() - ArrivalTime;
	const float Halo = Age < 1.6 ? FMath::Abs(FMath::Sin(Age * UE_PI / 0.8)) * 4 : 0;
	FSlateDrawElement::MakeBox(Elements, ++Layer, At(FVector2D(-Halo), Badge + 2 * FVector2D(Halo)), &Pill, ESlateDrawEffect::None, Gold);
	FSlateDrawElement::MakeBox(Elements, ++Layer, At(FVector2D(2), Badge - FVector2D(4)), &Pill, ESlateDrawEffect::None, Ink);
	FSlateDrawElement::MakeBox(Elements, ++Layer, At(FVector2D(9,7), FVector2D(30)), &Coin, ESlateDrawEffect::None, Gold);
	static const FSlateFontInfo Bold = FCoreStyle::GetDefaultFontStyle("Bold", 19);
	if (bEdge)
	{
		const FVector2D Icon(24,22), Side(-Direction.Y, Direction.X);
		const TArray<FVector2D> Shaft{Icon - Direction * 8, Icon + Direction * 7};
		const TArray<FVector2D> Head{Icon + Side * 6, Icon + Direction * 7, Icon - Side * 6};
		FSlateDrawElement::MakeLines(Elements, ++Layer, At(FVector2D::ZeroVector, Badge), Shaft, ESlateDrawEffect::None, Ink, true, 2.5f);
		FSlateDrawElement::MakeLines(Elements, ++Layer, At(FVector2D::ZeroVector, Badge), Head, ESlateDrawEffect::None, Ink, true, 2.5f);
	}
	else
	{
		FSlateDrawElement::MakeText(Elements, ++Layer, At(FVector2D(16,6), FVector2D(25,34)), bShowKey ? TEXT("E") : TEXT("¥"), Bold, ESlateDrawEffect::None, Ink);
	}
	const FText Label = bShowKey ? (bEdge ? NSLOCTEXT("Checkout", "CollectEdge", "E 收钱") : NSLOCTEXT("Checkout", "Collect", "收钱")) : NSLOCTEXT("Checkout", "Waiting", "客人等结账");
	FSlateDrawElement::MakeText(Elements, ++Layer, At(FVector2D(46,6), FVector2D(118,34)), Label,
		FCoreStyle::GetDefaultFontStyle("Bold", 17), ESlateDrawEffect::None, FLinearColor::White);
	return Layer;
}
