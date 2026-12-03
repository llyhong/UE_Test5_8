#pragma once

#include "Components/SceneComponent.h"
#include "SeatingLabelComponent.generated.h"

class ULocalPlayer;
class UWidgetComponent;

/** A speech bubble or table sign anchored in the scene, drawn once in each local view. */
UCLASS()
class USeatingLabelComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	USeatingLabelComponent();
	void SetLabel(const FText& Text, bool bSpeech);
	void ClearLabel();
private:
	void SyncPlayers();
	void SetContent(UWidgetComponent& View) const;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	UPROPERTY(Transient)
	TMap<TObjectPtr<ULocalPlayer>, TObjectPtr<UWidgetComponent>> Views;
	FText Label;
	bool bSpeechBubble = false;
};
