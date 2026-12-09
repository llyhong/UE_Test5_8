// Fill out your copyright notice in the Description page of Project Settings.


#include "Game/FoodSystem.h"

void UFoodSystem::InitMenuData(UDataTable* MenuDataTable)
{
	if (!MenuDataTable)
	{
		UE_LOG(LogTemp, Error, TEXT("Failed to load DataTable!"));
		return;
	}
	MenuTables.Empty();
	GEngine->AddOnScreenDebugMessage(-1,2,FColor::Yellow,TEXT("初始化菜单:"));

	// 以行名（RowName）为索引：约定行名就是菜品 FoodID（如 "3"），
	// 这样查表与数据表行顺序完全无关；行名不是纯数字时退回读行内的 FoodID 字段。
	for (const TPair<FName, uint8*>& Pair : MenuDataTable->GetRowMap())
	{
		FMenuData* MenuRow = reinterpret_cast<FMenuData*>(Pair.Value);
		if (!MenuRow)
		{
			continue;
		}

		const int32 FoodID = MenuRow->ResolveFoodID(Pair.Key);
		if (FoodID < 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[FoodSystem] 菜品行 %s 无法确定 FoodID（行名不是数字且 FoodID 字段未填），已跳过"),
				*Pair.Key.ToString());
			continue;
		}

		if (FMenuData::GetFoodIDFromRowName(Pair.Key) != INDEX_NONE && MenuRow->FoodID != FoodID)
		{
			// 行名与行内字段不一致时以行名为准，提醒一下方便修正数据表
			UE_LOG(LogTemp, Warning, TEXT("[FoodSystem] 菜品行 %s 的行名与 FoodID 字段(%d)不一致，按行名 %d 处理"),
				*Pair.Key.ToString(), MenuRow->FoodID, FoodID);
		}

		MenuTables.Add(FoodID, MenuRow);
	}
}

void UFoodSystem::InitItemInfoTable(UDataTable* ItemDataTable)
{
	ItemInfoTable = ItemDataTable;
	ItemTables.Empty();
	IndexedItemInfoTable = nullptr;
	if (!ItemInfoTable)
	{
		return;
	}

	// 与菜品表同一套约定：行名是纯数字即为 ItemID，否则退回行内 ItemID 字段
	for (const TPair<FName, uint8*>& Pair : ItemInfoTable->GetRowMap())
	{
		FItemActorInfo* ItemRow = reinterpret_cast<FItemActorInfo*>(Pair.Value);
		if (!ItemRow)
		{
			continue;
		}

		const int32 ItemID = ItemRow->ResolveItemID(Pair.Key);
		if (ItemID < 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[FoodSystem] 物品行 %s 无法确定 ItemID（行名不是数字且 ItemID 字段未填），已跳过"),
				*Pair.Key.ToString());
			continue;
		}

		ItemTables.Add(ItemID, ItemRow);
	}

	IndexedItemInfoTable = ItemInfoTable;
}

 FMenuData UFoodSystem::GetMenuData(int32 FoodID)
{
	FMenuData** data = MenuTables.Find(FoodID);
	if (data == nullptr || *data == nullptr)
	{
		auto err = FMenuData();
		err.FoodID =-1;
		return err;
	}

	// 返回值里的 FoodID 统一成查表用的键：行名与字段不一致时也不会拿到错误 ID
	FMenuData Row = **data;
	Row.FoodID = FoodID;
	return Row;
}

FItemActorInfo* UFoodSystem::FindItemRow(int32 ItemID)
{
	if (ItemID < 0)
	{
		return nullptr;
	}

	// 蓝图里直接改了 ItemInfoTable（或还没初始化过）时，补一次索引构建
	if (ItemInfoTable && IndexedItemInfoTable != ItemInfoTable)
	{
		InitItemInfoTable(ItemInfoTable);
	}

	FItemActorInfo* const* Row = ItemTables.Find(ItemID);
	return Row ? *Row : nullptr;
}

UTexture2D* UFoodSystem::GetItemIcon(int32 ItemID)
{
	if (FItemActorInfo* Row = FindItemRow(ItemID))
	{
		return Row->Icon.Get();
	}
	return nullptr;
}

UTexture2D* UFoodSystem::GetItemFoodIcon(int32 ItemID)
{
	// 食材图标与物品图标已合并为 Icon（DT_FoodID / DT_ItemInfo 同一字段）
	return GetItemIcon(ItemID);
}

FString UFoodSystem::GetItemDisplayName(int32 ItemID)
{
	// 显示名只用于文字反馈（研究炉缺料提示等）：没配就退回 ItemID，不要为此打断流程
	if (const FItemActorInfo* Row = FindItemRow(ItemID))
	{
		if (!Row->DisplayName.IsEmpty())
		{
			return Row->DisplayName;
		}
		if (!Row->ItemDes.IsEmpty())
		{
			return Row->ItemDes;
		}
	}
	return FString::Printf(TEXT("食材%d"), ItemID);
}

TArray<int32> UFoodSystem::GetAllFoodIDs() const
{
	TArray<int32> FoodIDs;
	FoodIDs.Reserve(MenuTables.Num());
	for (const TPair<int32, FMenuData*>& Pair : MenuTables)
	{
		if (Pair.Value)
		{
			FoodIDs.Add(Pair.Key);
		}
	}
	FoodIDs.Sort();
	return FoodIDs;
}

UTexture2D* UFoodSystem::GetFoodIcon(int32 FoodID)
{
	FMenuData** data = MenuTables.Find(FoodID);
	if (!data || !*data)
	{
		return nullptr;
	}
	// 成品图标优先（菜品表 MenuIcon）；没配时退回第一个食材的图标，兼容只配了食材图标的旧数据
	if (UTexture2D* Icon = (*data)->MenuIcon.Get())
	{
		return Icon;
	}
	return GetItemFoodIcon((*data)->GetFirstItemID());
}

UTexture2D* UFoodSystem::GetFoodItemIcon(int32 FoodID, int32 ItemID)
{
	FMenuData** data = MenuTables.Find(FoodID);
	if (!data || !*data || !(*data)->MenuItems.Contains(ItemID))
	{
		return nullptr;
	}
	// 食材图标：菜品 MenuItems 的 key 就是食材 ItemID，直接到 DT_FoodID（FItemActorInfo）按 ItemID 取
	return GetItemFoodIcon(ItemID);
}

TArray<int32> UFoodSystem::GetFoodItemIDs(int32 FoodID) const
{
	FMenuData* const* data = MenuTables.Find(FoodID);
	return (data && *data) ? (*data)->GetItemIDs() : TArray<int32>();
}

TArray<int32> UFoodSystem::GetFoodIDsByMachine(int32 MachineID) const
{
	TArray<int32> FoodIDs;
	for (const TPair<int32, FMenuData*>& Pair : MenuTables)
	{
		if (!Pair.Value)
		{
			continue;
		}

		// 菜品的 MachineID 为 0 = 通用；MachineID<=0 时不过滤（返回全部）
		if (MachineID <= 0 || Pair.Value->MachineID == 0 || Pair.Value->MachineID == MachineID)
		{
			FoodIDs.Add(Pair.Key);
		}
	}
	return FoodIDs;
}

bool UFoodSystem::IsRecipeDefaultUnlocked(int32 FoodID) const
{
	FMenuData* const* Data = MenuTables.Find(FoodID);
	// 查不到行时按已解锁处理：数据缺失本身不应该把所有菜锁死
	return (Data && *Data) ? !(*Data)->bRequiresResearch : true;
}

ABaseFoodActor* UFoodSystem::CreateFoodActor(int32 FoodID, const FVector& SpawnLocation)
{
	UClass* LoadedClass = LoadObject<UClass>(nullptr, *FString::Printf(TEXT("/Game/_Demo/Blueprints/Cooking/Food/BP_Food_%d.BP_Food_%d_C"),FoodID,FoodID));
	if (LoadedClass)
	{
		// 生成在调用方给的位置（一般是盘子上方）。挂点接不上时至少不会停在地图原点、
		// 沉到地板下面去。
		ABaseFoodActor* NewActor = GetWorld()->SpawnActor<ABaseFoodActor>(LoadedClass, SpawnLocation, FRotator::ZeroRotator);
		return NewActor;
	}
	GEngine->AddOnScreenDebugMessage(-1,2,FColor::Red,TEXT("无效食物ID "));
	return nullptr;
}
