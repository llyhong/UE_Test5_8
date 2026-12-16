#include "UI/PhotoStoryWidget.h"
#include "Game/TutorialTaskManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "ImageUtils.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"

namespace
{
	constexpr float GuidePanelHeight = 192.f;
	constexpr float GuidePanelInset = GuidePanelHeight + 45.f;
}

void UPhotoStoryWidget::PlayGuide(FName Cue, ATutorialTaskManager& Manager)
{
	GuideCue = Cue;
	GuideName = Manager.GetGuideName();
	GuideText = Manager.GetGuideLine();
	GuideHint = Manager.GetFocusHint().ToString();
	GuideManager = &Manager;
	if (Manager.SpotlightTable)
		if (const auto* Row = Manager.SpotlightTable->FindRow<FTutorialSpotlight>(Cue, TEXT("Guide"), false))
			Spotlight = *Row;
	BindSpotlight();

	const TCHAR* Reply = TEXT("接下来呢？");
	if (Cue == TEXT("MenuSign"))
	{
		GuideText = TEXT("等等，先别急着开门。还记得你外婆每天早上写的那块牌子吗？");
		Reply = TEXT("牌子在哪儿？");
		GuideHint = TEXT("看，入口旁那块就是。走到门牌旁按 E，看看「今日菜单」。");
	}
	else if (Cue == TEXT("Welcome")) Reply = TEXT("请进！");
	else if (Cue == TEXT("EggBox")) Reply = TEXT("鸡蛋在哪儿？");
	else if (Cue == TEXT("Discover")) Reply = TEXT("从哪儿开始？");
	else if (Cue == TEXT("ListDish")) Reply = TEXT("怎么上架？");
	if (GuideHint.IsEmpty()) GuideHint = GuideText;
	Lines.Add({nullptr, nullptr, nullptr, Reply});
	Lines.Add({nullptr, nullptr, nullptr, TEXT("知道了")});
	auto LoadBrush = [this](FSlateBrush& Brush, const FString& Stem)
	{
		const FString File = FPaths::ProjectContentDir() / TEXT("PhotoStory") / (Stem + TEXT(".png"));
		auto* Texture = FImageUtils::ImportFileAsTexture2D(File);
		Art.Add(Stem, Texture);
		Brush.SetResourceObject(Texture);
		Brush.DrawAs = ESlateBrushDrawType::Image;
	};
	LoadBrush(Picture, GuideName);
	LoadBrush(SpotlightMask, TEXT("Spotlight"));
	Play(EPhotoScene::Home, false);
}

void UPhotoStoryWidget::BindSpotlight()
{
	const auto* Manager = GuideManager.Get();
	if (!Manager) return;
	AActor* Target = Manager->GetFocusActor();
	bRetryTarget = false;
	if (!Spotlight.TargetName.IsNone())
	{
		const auto* Pawn = GetOwningPlayerPawn();
		if (auto* Named = Spotlight.FindNamedActor(GetWorld(), Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector))
			Target = Named;
		else bRetryTarget = true;
	}
	SpotlightAnchor = Spotlight.FindAnchor(Target);
	if (!SpotlightAnchor.IsValid() && IsValid(Target))
	{
		SpotlightAnchor = Target->GetRootComponent();
		bRetryTarget = true;
	}
	if (RetryAt == 0.f)
		UE_LOG(LogTemp, Log, TEXT("[GuideFocus] %s -> %s (%s), component %s, radius %.0f"),
			*GuideCue.ToString(), *GetNameSafe(Target), Target ? *Target->GetActorNameOrLabel() : TEXT("-"),
			*GetNameSafe(SpotlightAnchor.Get()), Spotlight.Radius);
	RetryAt = Elapsed + .5f;
}

bool UPhotoStoryWidget::GetSpotlightPosition(FVector& Out) const
{
	if (const auto* Anchor = SpotlightAnchor.Get(); Anchor && Anchor->IsRegistered())
	{
		Out = Spotlight.GetCenter(*Anchor);
		return true;
	}
	if (!GuideManager.IsValid() || !GuideManager->GetFocusTargetLocation(Out)) return false;
	Out += Spotlight.Offset;
	return true;
}

void UPhotoStoryWidget::UpdateGuideCamera()
{
	auto* PC = GetOwningPlayer();
	FVector Target;
	if (!PC || !PC->PlayerCameraManager || GetGameInstance()->GetNumLocalPlayers() != 1 ||
		!GetSpotlightPosition(Target)) return;
	if (!Camera.IsValid())
	{
		int32 Width, Height;
		PC->GetViewportSize(Width, Height);
		if (Width <= 0 || Height <= 0) return;
		FVector2D P;
		const float Scale = FMath::Min(Width/1280.f,Height/720.f);
		const float ClearHeight = Height - GuidePanelInset * Scale;
		const float Margin = (Spotlight.Radius * 1.15f + 12.f) * Scale;
		if (UGameplayStatics::ProjectWorldToScreen(PC, Target, P, false) &&
			P.X > Margin && P.X < Width-Margin && P.Y > Margin && P.Y < ClearHeight-Margin) return;

		FRotator Rotation;
		PC->GetPlayerViewPoint(GuideEye, Rotation);
		// Keep the same top-down view and distance as the player's camera.
		const FVector Forward = Rotation.Vector();
		const float Depth = PC->GetPawn() ? FVector::DotProduct(PC->GetPawn()->GetActorLocation()-GuideEye, Forward) : 900.f;
		// Frame the target in the space above the fixed dialogue panel.
		FVector RayOrigin, RayDirection;
		if (!PC->DeprojectScreenPositionToWorld(Width * .5f, ClearHeight * .5f, RayOrigin, RayDirection))
			RayDirection = Forward;
		GuideViewOffset = -RayDirection * (FMath::Max(Depth, 350.f) / FMath::Max(.1, FVector::DotProduct(RayDirection, Forward)));
		PreviousTarget = PC->GetViewTarget();
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), GuideEye, Rotation, Params);
		if (!Camera.IsValid()) return;
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Camera->GetCameraComponent()->SetFieldOfView(PC->PlayerCameraManager->GetFOVAngle());
		GuidePanStart = Elapsed;
		PC->SetViewTarget(Camera.Get());
	}
	const float Blend = FMath::SmoothStep(0.f, .32f, Elapsed - GuidePanStart);
	Camera->SetActorLocation(FMath::Lerp(GuideEye, Target + GuideViewOffset, Blend));
	PC->PlayerCameraManager->UpdateCamera(0.f);
}

int32 UPhotoStoryWidget::DrawGuide(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const
{
	const FVector2f Size(Geometry.GetLocalSize());
	const float S = FMath::Min(Size.X / 1280.f, Size.Y / 720.f);
	if (S <= 0.f) return Layer;
	const float W = Size.X / S, H = Size.Y / S;
	const float Top = H - GuidePanelInset;
	const auto Box = [&](float X, float Y, float Width, float Height, const FSlateBrush* Brush, FLinearColor Tint)
	{
		if (Width <= 0 || Height <= 0) return;
		FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(FVector2f(Width,Height),
			FSlateLayoutTransform(S, FVector2f(X,Y) * S)), Brush, ESlateDrawEffect::None, Tint);
	};
	const auto Text = [&](float X, float Y, const FString& Value, int32 Pt, FLinearColor Color)
	{
		FSlateDrawElement::MakeText(Elements, ++Layer, Geometry.ToPaintGeometry(FVector2f(960,50),
			FSlateLayoutTransform(S, FVector2f(X,Y) * S)), Value,
			FCoreStyle::GetDefaultFontStyle("Regular", Pt), ESlateDrawEffect::None, Color);
	};
	const FLinearColor Gold = FLinearColor::FromSRGBColor(FColor(255,206,110));
	const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(22,44,43));
	const FLinearColor White = FLinearColor::White;
	const auto* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
	auto* PC = GetOwningPlayer();
	int32 Width = 0, Height = 0;
	if (PC) PC->GetViewportSize(Width, Height);
	FVector2D Screen = FVector2D::ZeroVector;
	FVector Target;
	const bool bHasTarget = Width > 0 && Height > 0 && SpotlightMask.GetResourceObject() && GetSpotlightPosition(Target);
	const bool bProjected = bHasTarget && UGameplayStatics::ProjectWorldToScreen(PC, Target, Screen, false);

	const float X = bProjected ? Screen.X * W / Width : 0;
	const float Y = bProjected ? Screen.Y * H / Height : 0;
	const bool bOnScreen = bProjected && X >= 0 && X <= W && Y >= 0 && Y < Top;
	const float Radius = FMath::Clamp(Spotlight.Radius, 24.f, 220.f);
	const FLinearColor Shade(0,0,0, .68f);
	if (Index == 1 && bOnScreen)
	{
		const float R = Radius * (1.28f + .05f * FMath::Sin(Elapsed * 3.f));
		Box(0,0,W,Y-R,Solid,Shade);
		Box(0,Y+R,W,H-Y-R,Solid,Shade);
		Box(0,Y-R,X-R,R*2,Solid,Shade);
		Box(X+R,Y-R,W-X-R,R*2,Solid,Shade);
		Box(X-R,Y-R,R*2,R*2,&SpotlightMask,White);
	}
	else Box(0,0,W,H,Solid,FLinearColor(0,0,0,.33f));
	if (Index == 1 && bHasTarget && !bOnScreen)
	{
		FVector2f Direction(X-W*.5f, Y-Top*.5f);
		if (!bProjected)
		{
			FVector Eye;
			FRotator View;
			PC->GetPlayerViewPoint(Eye,View);
			const FVector Relative = View.UnrotateVector(Target-Eye);
			Direction = FVector2f(Relative.Y,-Relative.Z);
		}
		if (!Direction.Normalize()) Direction = FVector2f(0,1);
		const float Edge = FMath::Max(FMath::Abs(Direction.X)/(W*.5f-50), FMath::Abs(Direction.Y)/(Top*.5f-65));
		const FVector2f Center = FVector2f(W,Top)*.5f + Direction/Edge;
		const FVector2f Side(-Direction.Y,Direction.X);
		const TArray<FVector2f> Points = {Center-Direction*9+Side*15, Center+Direction*9, Center-Direction*9-Side*15};
		FSlateDrawElement::MakeLines(Elements, ++Layer, Geometry.ToPaintGeometry(FVector2f(W,H), FSlateLayoutTransform(S)),
			Points, ESlateDrawEffect::None, Gold, true, 6.f);
	}
	const float Left = (W-1020)*.5f;
	static const FSlateRoundedBoxBrush Panel(FLinearColor::White, 8.f);
	Box(Left,Top,1020,GuidePanelHeight,&Panel,Ink);
	Box(Left+25,Top+25,142,142,&Picture,White);
	Text(Left+193,Top+17,GuideName,21,Gold);
	const FString& Body = Index == 0 ? GuideText : GuideHint;
	Text(Left+193,Top+59,Body.Left(30),19,White);
	Text(Left+193,Top+94,Body.Mid(30),19,White);
	Box(Left+793,Top+133,198,44,&Panel,Gold);
	const FString Answer(Lines[Index].Action);
	Text(Left+892-Answer.Len()*10.5f,Top+141,Answer,16,Ink);
	return Layer;
}
