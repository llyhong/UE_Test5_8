#pragma once

#include "Blueprint/UserWidget.h"
#include "PanEdgeHintWidget.generated.h"

class ACookingMachine;

UCLASS()
class SHOOT_API UPanEdgeHintWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	TWeakObjectPtr<ACookingMachine> Machine;
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
};
