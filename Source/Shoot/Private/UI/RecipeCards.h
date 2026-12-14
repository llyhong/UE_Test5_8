#pragma once
#include "CoreMinimal.h"
class UWidgetTree;
class UButton;
class UCanvasPanel;
class UTexture2D;
namespace RecipeCards
{
	UCanvasPanel* Build(UWidgetTree* Tree, UButton* Button, const FString& Name, UTexture2D* Icon, bool bKnown, bool bCurrent);
}
