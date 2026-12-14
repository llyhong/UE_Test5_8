#pragma once

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

// A decorative layer around the result model, in the recipe book's design coordinates.
class SDishSparkles final : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDishSparkles) : _Burnt(false) {}
		SLATE_ARGUMENT(bool, Burnt)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		bBurnt = Args._Burnt;
		StartTime = FSlateApplication::Get().GetCurrentTime();
		ForceVolatile(true);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(560,330); }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const float Age = FSlateApplication::Get().GetCurrentTime() - StartTime;
		const FVector2f Center = FVector2f(Geometry.GetLocalSize()) * .5f;
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		Vertices.Reserve(20 * 9);
		Indices.Reserve(20 * 24);

		if (bBurnt)
		{
			// Soft wisps rise above the dish. Small flakes drift out as the smoke fades.
			for (int32 I = 0; I < 18; ++I)
			{
				const bool bSmoke = I < 7;
				const float Phase = FMath::Frac(Age * (bSmoke ? .36f : .54f) + I * .38197f);
				const float Sway = FMath::Sin(Phase * 5.f + I) * Phase * 28.f;
				const FVector2f P = Center + FVector2f((I % 5 - 2) * 18.f + Sway,-18.f - Phase * 124.f);
				const float Radius = bSmoke ? 9.f + 19.f * Phase : 1.8f + (I % 3);
				const float Alpha = FMath::Sin(PI * Phase) * (bSmoke ? .40f : .75f);
				const SlateIndex First = Vertices.Num();
				auto Add = [&](FVector2f Pos,float Opacity)
				{
					const FColor Tint = FLinearColor(.12f,.095f,.08f,Opacity).ToFColor(true);
					Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
						Geometry.GetAccumulatedRenderTransform(),Pos,FVector2f(.5f,.5f),Tint));
				};
				Add(P,Alpha);
				const int32 Sides = bSmoke ? 12 : 4;
				for (int32 J = 0; J < Sides; ++J)
				{
					const float Angle = UE_TWO_PI * J / Sides + I;
					Add(P + FVector2f(FMath::Cos(Angle),FMath::Sin(Angle)*.82f)*Radius,bSmoke ? 0.f : Alpha*.75f);
					Indices.Append({First,SlateIndex(First+1+J),SlateIndex(First+1+(J+1)%Sides)});
				}
			}
		}
		else
		{
		auto Star = [&](FVector2f Offset, float Radius, float Opacity)
			{
				const FVector2f Position = Center + Offset;
				const SlateIndex First = Vertices.Num();
				const FColor Core = FLinearColor(1.f,.96f,.72f,Opacity).ToFColor(true);
				const FColor Tip = FLinearColor(1.f,.58f,.12f,Opacity * .72f).ToFColor(true);
				auto Vertex = [&](FVector2f Point, FColor Tint)
				{
					Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
						Geometry.GetAccumulatedRenderTransform(), Point, FVector2f(.5f,.5f), Tint));
				};
				Vertex(Position,Core);
				static const FVector2f Points[] = {{0,-1},{.18f,-.18f},{.8f,0},{.18f,.18f},
					{0,1},{-.18f,.18f},{-.8f,0},{-.18f,-.18f}};
				for (int32 I = 0; I < 8; ++I)
				{
					Vertex(Position + Points[I] * Radius, Tip);
					Indices.Append({First, SlateIndex(First + 1 + I), SlateIndex(First + 1 + (I+1)%8)});
				}
			};

			// One expanding burst; the idle glints then take over at staggered intervals.
			const float Burst = FMath::Clamp(Age / 1.45f, 0.f, 1.f);
			if (Burst < 1.f)
			{
				const float Travel = FMath::InterpEaseOut(0.f,1.f,Burst,2.f);
				const float Brightness = FMath::Sin(PI * Burst);
				for (int32 I = 0; I < 12; ++I)
				{
					const float Angle = I * UE_TWO_PI / 12.f + .20f;
					const FVector2f Offset(FMath::Cos(Angle) * (110.f + 124.f * Travel),
						FMath::Sin(Angle) * (80.f + 69.f * Travel));
					Star(Offset, (8.f + 4.f * (I%3)) * (.5f + .5f * Brightness), Brightness);
				}
			}

			const FVector2f Glints[] = {{-151,-76},{161,40},{-56,139},{119,-110},{-169,48},{55,-140}};
			for (int32 I = 0; I < UE_ARRAY_COUNT(Glints); ++I)
			{
				const float Phase = FMath::Frac(Age * .34f + I * .382f);
				if (Phase >= .52f) continue;
				const float Pulse = FMath::Square(FMath::Sin(PI * Phase / .52f));
				Star(Glints[I] - FVector2f(0,14.f * Phase), 5.f + 10.f * Pulse, Pulse * .95f);
			}
		}
		const auto Resource = FSlateApplication::Get().GetRenderer()->GetResourceHandle(
			*FCoreStyle::Get().GetBrush("WhiteBrush"));
		FSlateDrawElement::MakeCustomVerts(Elements,Layer,Resource,Vertices,Indices,nullptr,0,0);
		return Layer;
	}

private:
	bool bBurnt = false;
	double StartTime = 0;
};
