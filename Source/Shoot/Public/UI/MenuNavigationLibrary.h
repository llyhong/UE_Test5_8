#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "MenuNavigationLibrary.generated.h"

class UButton;
class UUserWidget;

UCLASS()
class SHOOT_API UMenuNavigationLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Use the same back action artwork in designer-built and native menus. */
	UFUNCTION(BlueprintCallable, Category="UI|Navigation")
	static void ApplyBackIcon(UButton* Button, FText ActionLabel);

	/**
	 * 手柄 A 键支持：普通 SButton 不响应手柄确认键。
	 * 找到当前持有 Slate 焦点的 UButton（含嵌套 UserWidget 的子树）并广播其 OnClicked。
	 * 返回是否找到并触发了按钮。
	 */
	UFUNCTION(BlueprintCallable, Category="UI|Navigation")
	static bool PressFocusedButton(UUserWidget* Host);
};
