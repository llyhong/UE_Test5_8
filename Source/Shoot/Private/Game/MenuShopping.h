#pragma once
#include "CoreMinimal.h"
class AOrderSystem;

namespace MenuShopping
{
	constexpr int32 RoastApple = 1014;
	constexpr int32 StewedApple = 1015;
	constexpr int32 ForestSoup = 1016;
	constexpr bool IsForestDish(int32 ID) { return ID == RoastApple || ID == StewedApple || ID == ForestSoup; }
	constexpr int32 TomatoSoup = 1002;
	constexpr int32 Tomato = 0;
	constexpr int32 SoupBatchSize = 2;
	int32 Portions(UWorld* World, const TMap<int32,int32>& Ingredients);
	int32 Stock(UWorld* World, int32 ItemID);
	int32 TomatoesMissing(const AOrderSystem& Orders);
	bool BuyTomatoes(AOrderSystem& Orders, FString& Result);
}
