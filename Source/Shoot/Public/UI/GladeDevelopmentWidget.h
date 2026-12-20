#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GladeDevelopmentWidget.generated.h"

class AKitchenGladeRegion;
class UBorder;
class UProgressBar;
class UTextBlock;

UCLASS()
class SHOOT_API UGladeDevelopmentWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	static void EnsureForPlayer(APlayerController* PC);
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
private:
	void Refresh();
	UPROPERTY() TObjectPtr<UBorder> Card;
	UPROPERTY() TObjectPtr<UTextBlock> Title;
	UPROPERTY() TObjectPtr<UTextBlock> Status;
	UPROPERTY() TObjectPtr<UTextBlock> Counts;
	UPROPERTY() TObjectPtr<UTextBlock> Hint;
	UPROPERTY() TObjectPtr<UProgressBar> ProgressBar;
	TWeakObjectPtr<AKitchenGladeRegion> CurrentRegion;
	float RefreshElapsed = 0.f;
	bool bWasOpen = false;
};
