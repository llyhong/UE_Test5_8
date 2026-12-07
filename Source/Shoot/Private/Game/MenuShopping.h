#pragma once
#include "CoreMinimal.h"
class AOrderSystem;

namespace MenuShopping
{
	constexpr int32 TomatoSoup = 1002;
	constexpr int32 Tomato = 0;
	constexpr int32 SoupBatchSize = 2;
	int32 Stock(UWorld* World, int32 ItemID);
	int32 TomatoesMissing(const AOrderSystem& Orders);
	bool BuyTomatoes(AOrderSystem& Orders, FString& Result);
}
