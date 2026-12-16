#include "UI/PhotoStoryWidget.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Game/BaseGameInstance.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Machine/StorageWarehouse.h"
#include "MySaveGame.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SSpacer.h"

namespace
{
	// Shared 1600 x 900 design coordinates for both the story and the in-world guide.
	const FSlateRect SkipBounds(1376.f, 7.f, 1572.f, 53.f);
	constexpr float CoveredAt = .45f;
}

TSharedRef<SWidget> UPhotoStoryWidget::RebuildWidget()
{
	return SNew(SSpacer);
}

void UPhotoStoryWidget::Play(EPhotoScene InScene, bool bAlbum)
{
	auto* PC = GetOwningPlayer();
	if (!PC || UGameplayStatics::IsGamePaused(this)) return;
	Scene = InScene;
	bReadingAlbum = bAlbum;
	if (GuideCue.IsNone()) BuildScript();
	if (Lines.IsEmpty() || !UGameplayStatics::SetGamePaused(this, true)) return;

	bPlaying = true;
	bPreviousCursor = PC->bShowMouseCursor;
	if (auto* Viewport = UGameViewportSubsystem::Get())
	{
		for (TObjectIterator<UUserWidget> It; It; ++It)
		{
			if (It->GetWorld() == GetWorld() && Viewport->IsWidgetAdded(*It) && It->IsVisible())
			{
				HiddenHud.Add(*It, It->GetVisibility());
				It->SetVisibility(ESlateVisibility::Hidden);
			}
		}
	}
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	AddToViewport(2000);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
	ShowLine();
}

void UPhotoStoryWidget::Stop()
{
	if (!bPlaying) return;
	bPlaying = false;
	EndShot();
	for (const auto& Entry : FadingHud)
		if (Entry.Key.IsValid()) Entry.Key->SetRenderOpacity(Entry.Value);
	FadingHud.Reset();
	for (const auto& Entry : HiddenHud)
		if (Entry.Key.IsValid() && Entry.Key->GetVisibility() == ESlateVisibility::Hidden)
			Entry.Key->SetVisibility(Entry.Value);
	HiddenHud.Reset();
	if (auto* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = bPreviousCursor;
		UGameplayStatics::SetGamePaused(this, false);
	}
	RemoveFromParent();
}

void UPhotoStoryWidget::NativeDestruct()
{
	Stop();
	Super::NativeDestruct();
}

void UPhotoStoryWidget::ShowLine()
{
	EndShot();
	bSecondSelected = bHint = false;
	Elapsed = 0;
	if (!GuideCue.IsNone()) return;
	FString Key(Lines[Index].Picture);
	if (Key == TEXT("Menu"))
	{
		const int32 Known = int32(Scene) - int32(EPhotoScene::Meat) + (bReadingAlbum ? 0 : 1);
		Key += FString::FromInt(FMath::Clamp(Known, 1, 3));
	}
	if (Key == TEXT("Table") && Scene == EPhotoScene::Photograph) Key = TEXT("Frame");
	if (Key == TEXT("Fridge"))
	{
		SetUpShot();
		Key = TEXT("Book");
	}
	if (!Camera.IsValid() && !Art.Contains(Key))
	{
		const FString Path = FPaths::ProjectContentDir() / TEXT("PhotoStory") / (Key + TEXT(".jpg"));
		Art.Add(Key, FImageUtils::ImportFileAsTexture2D(Path));
	}
	Picture.SetResourceObject(Art.FindRef(Key));
	Picture.DrawAs = ESlateBrushDrawType::Image;
}

void UPhotoStoryWidget::Advance(bool bSecond)
{
	if (!bPlaying) return;
	const FPhotoLine& Line = Lines[Index];
	if (Line.Alternative && Line.bSecondCorrect != bSecond)
	{
		bHint = true;
		return;
	}
	if (Index + 1 < Lines.Num())
	{
		++Index;
		ShowLine();
		return;
	}
	FinishDialogue(false);
}

void UPhotoStoryWidget::FinishDialogue(bool bSkip)
{
	auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GuideCue.IsNone())
	{
		if (GI && GI->curSaveGameData)
		{
			GI->curSaveGameData->PhotoStory.ReadGuides.AddUnique(GuideCue);
			GI->SaveGameData();
		}
		Stop();
		return;
	}
	if (!bReadingAlbum && GI && GI->curSaveGameData && GI->curSaveGameData->PhotoStory.Finish(Scene))
		GI->SaveGameData();
	if (!bReadingAlbum && Scene == EPhotoScene::Home)
	{
		bFastReveal = bSkip;
		RevealTime = 0.f;
		if (auto* PC = GetOwningPlayer()) PC->bShowMouseCursor = false;
		return;
	}
	Stop();
}

void UPhotoStoryWidget::TickOpeningReveal(float Delta)
{
	// Slate time keeps moving while the restaurant and player input are paused.
	RevealTime += Delta * (bFastReveal ? 4.f : 1.f);
	// A skip can start on the fridge shot. Restore the player camera under the veil.
	if (RevealTime >= CoveredAt && Camera.IsValid()) EndShot();
	constexpr float HudStart = 1.55f;
	constexpr float FinishAt = 2.1f;
	if (RevealTime < HudStart) return;
	for (const auto& Entry : HiddenHud)
	{
		if (auto* Hud = Entry.Key.Get(); Hud && Hud->GetVisibility() == ESlateVisibility::Hidden)
		{
			FadingHud.Add(Entry.Key, Hud->GetRenderOpacity());
			Hud->SetVisibility(Entry.Value);
		}
	}
	HiddenHud.Reset();
	const float Alpha = FMath::SmoothStep(HudStart, FinishAt, RevealTime);
	for (const auto& Entry : FadingHud)
		if (Entry.Key.IsValid()) Entry.Key->SetRenderOpacity(Entry.Value * Alpha);
	if (RevealTime >= FinishAt) Stop();
}

void UPhotoStoryWidget::SetUpShot()
{
	auto* PC = GetOwningPlayer();
	if (!PC || !PC->PlayerCameraManager || GetWorld()->GetGameInstance()->GetNumLocalPlayers() > 1) return;
	auto* Fridge = Cast<AStorageWarehouse>(UGameplayStatics::GetActorOfClass(this, AStorageWarehouse::StaticClass()));
	auto* Mesh = Fridge ? Fridge->WarehouseMesh.Get() : nullptr;
	if (!Mesh) return;
	FocusPoint = Mesh->Bounds.Origin - FVector(0, 0, 25);
	CameraOffset = Mesh->GetRightVector() * 375 + FVector(0, 0, 95);
	PreviousTarget = PC->GetViewTarget();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FocusPoint + CameraOffset,
		(-CameraOffset).Rotation(), Params);
	if (!Camera.IsValid()) return;
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	Camera->GetCameraComponent()->SetFieldOfView(55.f);
	PC->SetViewTarget(Camera.Get());
	PC->PlayerCameraManager->UpdateCamera(0.f);
}

void UPhotoStoryWidget::EndShot()
{
	if (!Camera.IsValid()) return;
	if (auto* PC = GetOwningPlayer(); PC && PC->GetViewTarget() == Camera.Get())
	{
		if (!GuideCue.IsNone() && !bPlaying && !GetWorld()->bIsTearingDown)
		{
			PC->SetViewTargetWithBlend(PreviousTarget.IsValid() ? PreviousTarget.Get() : PC->GetPawn(),
				.32f, VTBlend_EaseInOut, 2.f, true);
			Camera->SetLifeSpan(.45f);
			Camera.Reset();
			return;
		}
		PC->SetViewTarget(PreviousTarget.IsValid() ? PreviousTarget.Get() : PC->GetPawn());
		if (PC->PlayerCameraManager) PC->PlayerCameraManager->UpdateCamera(0.f);
	}
	Camera->Destroy();
	Camera.Reset();
}

void UPhotoStoryWidget::NativeTick(const FGeometry& Geometry, float Delta)
{
	Super::NativeTick(Geometry, Delta);
	if (bPlaying && RevealTime >= 0.f)
	{
		TickOpeningReveal(Delta);
		return;
	}
	Elapsed += Delta;
	if (!GuideCue.IsNone())
	{
		if ((bRetryTarget || !SpotlightAnchor.IsValid()) && Elapsed >= RetryAt) BindSpotlight();
		if (Index == 1) UpdateGuideCamera();
		return;
	}
	if (Camera.IsValid() && GetOwningPlayer() && GetOwningPlayer()->PlayerCameraManager)
	{
		const float T = FMath::SmoothStep(0.f, 3.f, Elapsed);
		Camera->SetActorLocation(FocusPoint + CameraOffset * (1.f - .16f * T));
		GetOwningPlayer()->PlayerCameraManager->UpdateCamera(0.f);
	}
}

FReply UPhotoStoryWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (!bPlaying || RevealTime >= 0.f || Event.IsRepeat()) return FReply::Handled();
	const FKey Key = Event.GetKey();
	if (!bReadingAlbum && (Key == EKeys::F || Key == EKeys::Gamepad_FaceButton_Top))
	{
		FinishDialogue(true);
		return FReply::Handled();
	}
	if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) bSecondSelected = false;
	if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right) bSecondSelected = true;
	if (Key == EKeys::SpaceBar || Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
		Advance(bSecondSelected);
	else if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (bReadingAlbum) Stop();
		else if (Index > 0) { --Index; ShowLine(); }
	}
	return FReply::Handled();
}

FReply UPhotoStoryWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bPlaying || RevealTime >= 0.f) return FReply::Handled();
	if (Event.GetEffectingButton() == EKeys::RightMouseButton && bReadingAlbum)
		Stop();
	else if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const FVector2D Size = Geometry.GetLocalSize();
		const float Scale = FMath::Min(Size.X / 1600., Size.Y / 900.);
		const FVector2D Point = (Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) - Size * .5) / Scale + FVector2D(800,450);
		if (!bReadingAlbum && SkipBounds.ContainsPoint(FVector2f(Point))) FinishDialogue(true);
		else if (!Lines[Index].Alternative) Advance(false);
		else if (Point.Y >= 812 && Point.Y <= 876)
		{
			if (Point.X >= 930 && Point.X <= 1190) Advance(false);
			else if (Point.X >= 1210 && Point.X <= 1470) Advance(true);
		}
	}
	return FReply::Handled();
}

int32 UPhotoStoryWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	if (!bPlaying || !Lines.IsValidIndex(Index)) return Layer;
	const FVector2f Size(Geometry.GetLocalSize());
	const float Scale = FMath::Min(Size.X / 1600.f, Size.Y / 900.f);
	const FVector2f Origin = Size * .5f - FVector2f(800,450) * Scale;
	const auto Place = [&](float X, float Y, float W, float H)
	{
		return Geometry.ToPaintGeometry(FVector2f(W,H), FSlateLayoutTransform(Scale, Origin + FVector2f(X,Y) * Scale));
	};
	const auto Rect = [&](float X, float Y, float W, float H, FLinearColor Color)
	{
		FSlateDrawElement::MakeBox(Elements, ++Layer, Place(X,Y,W,H), FCoreStyle::Get().GetBrush("WhiteBrush"),
			ESlateDrawEffect::None, Color);
	};
	const auto Label = [&](float X, float Y, const FString& Text, int32 Pt, FLinearColor Color)
	{
		FSlateDrawElement::MakeText(Elements, ++Layer, Place(X,Y,1400,64), Text,
			FCoreStyle::GetDefaultFontStyle("Regular", Pt), ESlateDrawEffect::None, Color);
	};
	const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(22,44,43));
	const FLinearColor Paper = FLinearColor::FromSRGBColor(FColor(255,249,226));
	const FLinearColor Gold = FLinearColor::FromSRGBColor(FColor(255,203,111));
	const auto DrawSkip = [&]()
	{
		if (bReadingAlbum || RevealTime >= 0.f) return;
		static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 23.f);
		FSlateDrawElement::MakeBox(Elements, ++Layer, Place(SkipBounds.Left, SkipBounds.Top,
			SkipBounds.GetSize().X, SkipBounds.GetSize().Y), &Pill, ESlateDrawEffect::None,
			FLinearColor::FromSRGBColor(FColor(51,78,73)));
		Label(SkipBounds.Left + 22, 14, TEXT("F  ·  跳过剧情"), 17, Paper);
	};
	if (!GuideCue.IsNone())
	{
		Layer = DrawGuide(Geometry, Elements, Layer);
		DrawSkip();
		return Layer;
	}
	const auto DrawVeil = [&](float Alpha)
	{
		if (Alpha > 0.f)
		{
			FLinearColor Tint = FLinearColor::FromSRGBColor(FColor(63, 44, 31));
			Tint.A = Alpha;
			FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(),
				FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Tint);
		}
	};
	if (RevealTime >= CoveredAt)
	{
		DrawVeil(1.f - FMath::SmoothStep(CoveredAt, 1.35f, RevealTime));
		return Layer;
	}
	const FPhotoLine& Line = Lines[Index];
	if (!Camera.IsValid())
	{
		Rect(-2000,-1000,5600,2900,Ink);
		if (Picture.GetResourceObject())
		{
			const float Push = 26 * FMath::SmoothStep(0.f, 5.f, Elapsed);
			FSlateDrawElement::MakeBox(Elements, ++Layer, Place(-Push,-Push*.42f,1600+2*Push,680+Push*.85f),
				&Picture, ESlateDrawEffect::None);
		}
	}
	Rect(-2000,-1000,5600,1060,Ink);
	Label(108,12,Title,19,Paper);
	Label(bReadingAlbum ? 1380 : 1210,12,FString::Printf(TEXT("%02d  /  %02d"), Index+1, Lines.Num()),18,Gold);
	DrawSkip();
	Rect(-2000,658,5600,1300,Ink);
	Rect(110,658,110,5,Gold);
	Label(110,676,Line.Speaker,21,Gold);
	FString Body(bHint ? Line.Hint : Line.Text);
	Label(110,721,Body.Left(39),24,Paper);
	Label(110,765,Body.Mid(39),24,Paper);
	const auto Option = [&](float X, const TCHAR* Text, bool Selected)
	{
		Rect(X,812,260,64,Selected ? Gold : Paper);
		Label(X+21,826,Text,18,Ink);
	};
	if (Line.Alternative)
	{
		Option(930, Line.Action, !bSecondSelected);
		Option(1210, Line.Alternative, bSecondSelected);
	}
	else Option(1210, Line.Action, true);
	if (RevealTime >= 0.f) DrawVeil(FMath::SmoothStep(0.f, CoveredAt, RevealTime));
	return Layer;
}
