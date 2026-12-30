#pragma once

#include "CoreMinimal.h"
#include "TrialMethod.generated.h"

UENUM(BlueprintType)
enum class ETrialMethod : uint8
{
	Roast,
	Boil,
	Fry,
	None UMETA(DisplayName = "Use Existing Recipe"),
	/** 榨果汁：研究所试菜台用榨汁机研究果汁配方；追加在末尾以保持旧枚举值不变 */
	Juice UMETA(DisplayName = "Juice")
};
