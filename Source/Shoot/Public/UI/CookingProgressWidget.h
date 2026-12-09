#pragma once

#include "Blueprint/UserWidget.h"
#include "CookingProgressWidget.generated.h"

class ACookingMachine;
class UTexture2D;

UCLASS()
class SHOOT_API UCookingProgressWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<ACookingMachine> Machine;
	int32 GetRemainingSeconds() const;
	float GetProgressFraction() const;
	bool IsShowingIngredients() const;
	bool ShouldShowTimer() const;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	int32 SlotCapacity = INDEX_NONE;
	int32 LastUnlockCount = INDEX_NONE;
	TArray<TPair<int32, int32>> IngredientEntries;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> IngredientTextures;
};
