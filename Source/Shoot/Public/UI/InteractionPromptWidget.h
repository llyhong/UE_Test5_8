#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InteractionPromptWidget.generated.h"

UCLASS()
class SHOOT_API UInteractionPromptWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetTossHint(const FString& Text, bool bReady);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
};
