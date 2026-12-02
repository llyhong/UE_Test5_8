#pragma once

#include "CoreMinimal.h"
#include "ShopGrowth.generated.h"

class APlayerController;
class AShootCharacter;
class AItemActor;
class UBaseGameInstance;
struct FOrderData;

USTRUCT()
struct FShopDishDays
{
	GENERATED_BODY()
	UPROPERTY(SaveGame)
	TArray<int32> Days;
};

USTRUCT()
struct FShopGrowth
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TArray<int32> ChapterDays;
	UPROPERTY(SaveGame)
	TArray<int32> ResearchIDs;
	UPROPERTY(SaveGame)
	int32 FirstResearchSale = INDEX_NONE;
	UPROPERTY(SaveGame)
	TMap<int32, FShopDishDays> DishDays;
	UPROPERTY(SaveGame)
	TArray<int32> FourStarDays;
	UPROPERTY(SaveGame)
	TArray<int32> AchievementDays;
	UPROPERTY(SaveGame)
	int32 ServiceDay = 0;
	UPROPERTY(SaveGame)
	TArray<int32> ServedDishes;
	UPROPERTY(SaveGame)
	int32 LastRatedDay = 0;
	UPROPERTY(SaveGame)
	int32 LastStars = 0;
	UPROPERTY(SaveGame)
	FString ShopName;
	UPROPERTY(SaveGame)
	bool bInitialized = false;

	bool IsSignature(int32 FoodID) const;
};

namespace ShopGrowth
{
	bool IsKitchen(const UObject* Context);
	int32 CurrentDay(const UBaseGameInstance& GI);
	int32 DailyStars(int32 Score);
	const TCHAR* ChapterName(int32 Index);
	const TCHAR* AchievementName(int32 Index);
	FString DishName(const UBaseGameInstance& GI, int32 FoodID);
	FString NextGoal(const UBaseGameInstance& GI, bool bAfterClosing = false);
	const FShopGrowth* Read(const UObject* Context);
	void InitializeLegacy(UBaseGameInstance& GI);
	void RecordResearch(UBaseGameInstance& GI, int32 FoodID);
	void RecordKitchenService(UBaseGameInstance& GI);
	void RecordSale(UBaseGameInstance& GI, const FOrderData& Order, bool bPaid);
	void RecordHandoff(AShootCharacter* Server, const AItemActor* Dish);
	void RecordClosing(UBaseGameInstance& GI, int32 Stars, int32 Served);
}
