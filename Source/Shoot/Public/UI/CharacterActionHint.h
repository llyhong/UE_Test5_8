#pragma once

#include "Blueprint/UserWidget.h"
#include "CharacterActionHint.generated.h"

UCLASS()
class SHOOT_API UCharacterActionHint : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetAction(const FString& Key, const FString& Action);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
private:
	TSharedPtr<SWidget> Badge;
	TSharedPtr<SWidget> KeyCap;
	TSharedPtr<class STextBlock> KeyText;
	TSharedPtr<class STextBlock> ActionText;
};
