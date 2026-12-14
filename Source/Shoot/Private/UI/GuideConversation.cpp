#include "UI/PhotoStoryWidget.h"
#include "Game/TutorialTaskManager.h"
#include "Machine/GateCounter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "ImageUtils.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"

void UPhotoStoryWidget::PlayGuide(FName Cue, ATutorialTaskManager& Manager)
{
	GuideCue = Cue;
	GuideName = Manager.GetGuideName();
	GuideText = Manager.GetGuideLine();
	GuideHint = Manager.GetFocusHint().ToString();
	FVector Target;
	if (Manager.GetFocusTargetLocation(Target))
		SpotlightTarget = Target + FVector(0,0,52);

	const TCHAR* Reply = TEXT("接下来呢？");
	if (Cue == TEXT("MenuSign"))
	{
		GuideText = TEXT("等等，先别急着开门。还记得你外婆每天早上写的那块牌子吗？");
		Reply = TEXT("牌子在哪儿？");
		GuideHint = TEXT("看，入口旁那块就是。走到门牌旁按 E，看看「今日菜单」。");
		if (auto* Gate = Cast<AGateCounter>(UGameplayStatics::GetActorOfClass(this, AGateCounter::StaticClass())))
			if (Gate->GateMesh && Gate->GateMesh->GetStaticMesh()) SpotlightTarget = Gate->GateMesh->Bounds.Origin;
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

int32 UPhotoStoryWidget::DrawGuide(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const
{
	const FVector2f Size(Geometry.GetLocalSize());
	const float S = FMath::Min(Size.X / 1280.f, Size.Y / 720.f);
	if (S <= 0.f) return Layer;
	const float W = Size.X / S, H = Size.Y / S;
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
	const bool bProjected = SpotlightTarget.IsSet() && SpotlightMask.GetResourceObject()
		&& Width > 0 && Height > 0 && UGameplayStatics::ProjectWorldToScreen(PC, SpotlightTarget.GetValue(), Screen, false);

	const float X = bProjected ? Screen.X * W / Width : 0;
	const float Y = bProjected ? Screen.Y * H / Height : 0;
	const bool bOnScreen = X > 0 && X < W && Y > 0 && Y < H;
	const FLinearColor Shade(0,0,0, .68f);
	if (Index == 1 && bOnScreen)
	{
		const float R = 101.f + 4.f * FMath::Sin(Elapsed * 3.f);
		Box(0,0,W,Y-R,Solid,Shade);
		Box(0,Y+R,W,H-Y-R,Solid,Shade);
		Box(0,Y-R,X-R,R*2,Solid,Shade);
		Box(X+R,Y-R,W-X-R,R*2,Solid,Shade);
		Box(X-R,Y-R,R*2,R*2,&SpotlightMask,White);
	}
	else Box(0,0,W,H,Solid,FLinearColor(0,0,0,.33f));
	const float Left = (W-1020)*.5f;
	const float Top = bOnScreen && Y > H-353 ? 45.f : H-237.f;
	static const FSlateRoundedBoxBrush Panel(FLinearColor::White, 8.f);
	Box(Left,Top,1020,192,&Panel,Ink);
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
