// Fill out your copyright notice in the Description page of Project Settings.

#include "Game/EconomySystem.h"
#include "Game/BaseGameInstance.h"
#include "MySaveGame.h"
#include "Game/FoodSystem.h"
#include "Game/ShopGrowth.h"

void UEconomySystem::Init()
{
	ResolvedConfig = DefaultConfig;
	if (ConfigTable)
	{
		if (const FEconomyConfigRow* Row = ConfigTable->FindRow<FEconomyConfigRow>(ConfigRowName, TEXT("EconomySystem::Init")))
		{
			ResolvedConfig = *Row;
		}
	}
	Load();
}

void UEconomySystem::Load()
{
	if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetOuter()))
	{
		if (GI->curSaveGameData)
		{
			Money = GI->curSaveGameData->Money;
			Reputation = GI->curSaveGameData->Reputation;
			OwnedProps = GI->curSaveGameData->PropMap;
			PaidIngredientUnits = GI->curSaveGameData->PaidIngredientUnits;
		}
	}
}

void UEconomySystem::Save()
{
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetOuter()))
	{
		if (GI->curSaveGameData)
		{
			GI->curSaveGameData->Money = Money;
			GI->curSaveGameData->Reputation = Reputation;
			GI->curSaveGameData->PropMap = OwnedProps;
			GI->curSaveGameData->PaidIngredientUnits = PaidIngredientUnits;
			GI->SaveGameData();
		}
	}
}

int32 UEconomySystem::OnOrderCompleted(int32 OrderPrice, bool bWildOrder, bool bOverReheated)
{
	return SettleDishes(OrderPrice, bWildOrder, bOverReheated, {});
}

int32 UEconomySystem::SettleDishes(int32 OrderPrice, bool bWildOrder, bool bOverReheated,
	const TArray<int32>& FoodIDs)
{
	AddReputation(bOverReheated ? -1 : ResolvedConfig.ReputationGainOnComplete);

	int32 Gain = ResolvedConfig.MoneyPerOrder + FMath::RoundToInt(OrderPrice * ResolvedConfig.MoneyPriceMultiplier);
	Gain = FMath::Max(Gain, ResolvedConfig.MinMoneyOnComplete);


	// The shop already charged purchased units. Charge only the ratio that used free/wild stock.
	float UnpaidRatio = 1.f;
	if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetOuter()); GI && GI->foodSystem && !FoodIDs.IsEmpty())
	{
		int32 RequiredUnits = 0;
		int32 PaidUnits = 0;
		for (const int32 FoodID : FoodIDs)
		{
			for (const TPair<int32, int32>& Ingredient : GI->foodSystem->GetMenuData(FoodID).MenuItems)
			{
				const int32 Quantity = FMath::Max(0, Ingredient.Value);
				RequiredUnits += Quantity;
				if (int32* Paid = PaidIngredientUnits.Find(Ingredient.Key))
				{
					const int32 Used = FMath::Min(*Paid, Quantity);
					PaidUnits += Used;
					*Paid -= Used;
					if (*Paid == 0) PaidIngredientUnits.Remove(Ingredient.Key);
				}
			}
		}
		if (RequiredUnits > 0)
		{
			UnpaidRatio = FMath::Clamp(1.f - float(PaidUnits) / RequiredUnits, 0.f, 1.f);
		}
	}
	const float Rate = bWildOrder ? ResolvedConfig.WildIngredientCostRate : ResolvedConfig.IngredientCostRate;
	const int32 Cost = FMath::RoundToInt(FMath::Max(0, OrderPrice) * FMath::Clamp(Rate, 0.f, 1.f) * UnpaidRatio);
	AddMoney(Gain, EMoneySource::OrderComplete);
	if (Cost > 0 && !SpendMoney(Cost, EMoneySource::IngredientCost))
	{
		AddUnpaidBill(Cost);
	}
	return Gain;
}

void UEconomySystem::OnOrderFailed()
{
	const int32 Loss = ResolvedConfig.ReputationLossOnOrderTimeout > 0
		? ResolvedConfig.ReputationLossOnOrderTimeout
		: ResolvedConfig.ReputationLossOnFail;
	AddReputation(-Loss);
}

void UEconomySystem::AddUnpaidBill(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}
	UnpaidBills += Amount;
	UE_LOG(LogTemp, Warning, TEXT("[Economy] 未付账单 +%d（今日累计 %d）"), Amount, UnpaidBills);
}

int32 UEconomySystem::TakeUnpaidBills()
{
	const int32 Result = UnpaidBills;
	UnpaidBills = 0;
	return Result;
}

void UEconomySystem::AddReputation(int32 Delta)
{
	Reputation = FMath::Max(0, Reputation + Delta);
	OnReputationChanged.Broadcast(Reputation, Delta);
	Save();
}

void UEconomySystem::AddMoney(int32 Delta, EMoneySource Source)
{
	Money = FMath::Max(0, Money + Delta);
	OnMoneyChanged.Broadcast(Money, Delta, Source);
	UE_LOG(LogTemp, Warning, TEXT("AddMoney: %d"), Money);
	Save();
}

bool UEconomySystem::SpendMoney(int32 Amount, EMoneySource Source)
{
	if (Amount <= 0)
	{
		return true;
	}
	if (Money < Amount)
	{
		return false;
	}
	Money -= Amount;
	OnMoneyChanged.Broadcast(Money, -Amount, Source);
	Save();
	return true;
}

bool UEconomySystem::BuyItem(int32 ItemID, int32 Cost)
{
	if (!SpendMoney(Cost, EMoneySource::ShopPurchase))
	{
		return false;
	}
	OwnedProps.FindOrAdd(ItemID)++;
	if (ItemID == EconomyShopItemIDs::Juicer)
		if (auto* GI = Cast<UBaseGameInstance>(GetOuter()); GI && GI->curSaveGameData)
			GI->curSaveGameData->JuicerMenuDay = ShopGrowth::CurrentDay(*GI) + 1;
	Save();
	return true;
}

int32 UEconomySystem::GetOwnedItemCount(int32 ItemID) const
{
	const int32* p = OwnedProps.Find(ItemID);
	return p ? *p : 0;
}

void UEconomySystem::RecordIngredientPurchase(const TMap<int32, int32>& ItemQuantities)
{
	for (const TPair<int32, int32>& Entry : ItemQuantities)
	{
		if (Entry.Key >= 0 && Entry.Value > 0)
		{
			PaidIngredientUnits.FindOrAdd(Entry.Key) += Entry.Value;
		}
	}
	Save();
}

TArray<FEconomyShopItem> UEconomySystem::GetShopItems() const
{
	TArray<FEconomyShopItem> Result;
	if (ShopItemsTable)
	{
		static const FString Ctx(TEXT("EconomySystem::GetShopItems"));
		for (const TPair<FName, uint8*>& Row : ShopItemsTable->GetRowMap())
		{
			if (const FEconomyShopItem* Item = reinterpret_cast<FEconomyShopItem*>(Row.Value))
			{
				Result.Add(*Item);
			}
		}
	}
	else
	{
		Result = DefaultShopItems;
	}
	return Result;
}
