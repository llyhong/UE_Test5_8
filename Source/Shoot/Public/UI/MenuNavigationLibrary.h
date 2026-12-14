#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "MenuNavigationLibrary.generated.h"

class UButton;

UCLASS()
class SHOOT_API UMenuNavigationLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Use the same back action artwork in designer-built and native menus. */
	UFUNCTION(BlueprintCallable, Category="UI|Navigation")
	static void ApplyBackIcon(UButton* Button, FText ActionLabel);
};
