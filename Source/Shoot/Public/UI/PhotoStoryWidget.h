#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Game/PhotoStory.h"
#include "Data/TutorialSpotlight.h"
#include "PhotoStoryWidget.generated.h"

class ACameraActor;

struct FPhotoLine
{
	const TCHAR* Picture;
	const TCHAR* Speaker;
	const TCHAR* Text;
	const TCHAR* Action = TEXT("继续");
	const TCHAR* Alternative = nullptr;
	const TCHAR* Hint = nullptr;
	bool bSecondCorrect = false;
};

UCLASS()
class SHOOT_API UPhotoStoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Play(EPhotoScene InScene, bool bAlbum);
	void PlayGuide(FName Cue, class ATutorialTaskManager& Manager);
	void Stop();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	void BuildScript();
	void ShowLine();
	void Advance(bool bSecond);
	void FinishDialogue(bool bSkip);
	void SetUpShot();
	void EndShot();
	void TickOpeningReveal(float Delta);
	int32 DrawGuide(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const;
	FName GuideCue;
	FString GuideName;
	FString GuideText;
	FString GuideHint;
	FTutorialSpotlight Spotlight;
	TWeakObjectPtr<ATutorialTaskManager> GuideManager;
	TWeakObjectPtr<USceneComponent> SpotlightAnchor;
	float RetryAt = 0.f;
	bool bRetryTarget = false;
	void BindSpotlight();
	void UpdateGuideCamera();
	float GuidePanStart = 0.f;
	FVector GuideEye = FVector::ZeroVector;
	FVector GuideViewOffset = FVector::ZeroVector;
	bool GetSpotlightPosition(FVector& Out) const;
	FSlateBrush SpotlightMask;

	EPhotoScene Scene = EPhotoScene::Home;
	FString Title;
	TArray<FPhotoLine> Lines;
	int32 Index = 0;
	float Elapsed = 0;
	float RevealTime = -1.f;
	bool bFastReveal = false;
	bool bReadingAlbum = false;
	bool bPlaying = false;
	bool bHint = false;
	bool bSecondSelected = false;
	bool bPreviousCursor = false;
	FSlateBrush Picture;
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> Art;
	TMap<TWeakObjectPtr<UUserWidget>, ESlateVisibility> HiddenHud;
	TMap<TWeakObjectPtr<UUserWidget>, float> FadingHud;
	TWeakObjectPtr<ACameraActor> Camera;
	TWeakObjectPtr<AActor> PreviousTarget;
	FVector FocusPoint;
	FVector CameraOffset;
};
