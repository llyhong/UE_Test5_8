#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"

class UWidgetTree;
class UButton;
class UImage;
class UCommonActivatableWidget;

namespace MenuNavigation
{
	UImage* Image(UWidgetTree* Tree, const TCHAR* Asset, float Size);
	void IconButton(UWidgetTree* Tree, UButton* Button, const TCHAR* Asset, const FText& Hint);
	void Back(UWidgetTree* Tree, UButton* Button, const FText& Hint = NSLOCTEXT("MenuNavigation", "Back", "返回"));
	void StyleIcon(UButton* Button, bool bSelected);
	FButtonStyle TabStyle(bool bSelected);
	void RestoreGameInput(UCommonActivatableWidget& Widget, bool bShowCursor);
}
