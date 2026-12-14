#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PlateSupplyWidget.generated.h"

class UTextBlock;

/** 左下角单行显示可用餐盘，耗尽时提示洗盘。 */
UCLASS()
class UPlateSupplyWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetSupply(int32 InAvailable, int32 InTotal);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void RefreshState();

	UPROPERTY()
	TObjectPtr<UTextBlock> CountText;

	int32 Available = 0;
	int32 Total = 0;
};
