#pragma once

#include "Blueprint/UserWidget.h"
#include "CheckoutHintWidget.generated.h"

class AGuestCharacter;

UCLASS()
class SHOOT_API UCheckoutHintWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void ShowCustomer(AGuestCharacter* Customer);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
private:
	TWeakObjectPtr<AGuestCharacter> WaitingCustomer;
	double ArrivalTime = 0;
};
