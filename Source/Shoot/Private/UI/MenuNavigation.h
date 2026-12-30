#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"

class UWidgetTree;
class UButton;
class UImage;
class UCommonActivatableWidget;
class UCanvasPanelSlot;

namespace MenuNavigation
{
	inline constexpr float MenuWindowRight = .87f;
	/** 菜单窗口：把铺满整屏的层收进屏幕居中的窗口，四周留出 HUD 的每日任务 / 订单列表 */
	void SetMenuWindow(UCanvasPanelSlot* Slot);
	UImage* Image(UWidgetTree* Tree, const TCHAR* Asset, float Size);
	void IconButton(UWidgetTree* Tree, UButton* Button, const TCHAR* Asset, const FText& Hint);
	void Back(UWidgetTree* Tree, UButton* Button, const FText& Hint = NSLOCTEXT("MenuNavigation", "Back", "返回"));
	void StyleIcon(UButton* Button, bool bSelected);
	FButtonStyle TabStyle(bool bSelected);
	void RestoreGameInput(UCommonActivatableWidget& Widget, bool bShowCursor);
}
