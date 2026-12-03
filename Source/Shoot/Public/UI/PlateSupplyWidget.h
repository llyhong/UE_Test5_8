#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PlateSupplyWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UTextBlock;

/** 左下角餐盘余量卡片：显示可用数量、五个餐盘图标与一句状态提示。 */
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
	void RebuildPlates();

	UPROPERTY()
	TObjectPtr<UTextBlock> CountText;
	UPROPERTY()
	TObjectPtr<UTextBlock> CountUnit;
	UPROPERTY()
	TObjectPtr<UTextBlock> TotalText;
	UPROPERTY()
	TObjectPtr<UTextBlock> FooterText;
	UPROPERTY()
	TObjectPtr<UHorizontalBox> PlateRow;
	UPROPERTY()
	TArray<TObjectPtr<UBorder>> Plates;

	int32 Available = 0;
	int32 Total = 0;
};
