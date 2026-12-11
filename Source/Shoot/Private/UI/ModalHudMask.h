#pragma once
#include "CoreMinimal.h"
class UUserWidget;
struct FFridgeHudMask;
namespace ModalHud
{
	TSharedPtr<FFridgeHudMask> Hide(UUserWidget& Page);
	void Update(const TSharedPtr<FFridgeHudMask>& Mask);
}
