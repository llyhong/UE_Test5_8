// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "Engine/DataTable.h"
#include "DataClass.generated.h"
// 定义结构体
USTRUCT(BlueprintType) // BlueprintType 使其可用于蓝图
struct FPlayerInfo
{
	GENERATED_BODY() // 必须包含的宏

	// 定义属性
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|PlayerInfo")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|PlayerInfo")
	int32 ModelID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|PlayerInfo")
	int32 Coin;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|PlayerInfo")
	int32 UserID;

};

/**
 * 订单（一单菜单）——只描述"这一单点了哪些菜"，不存任何可派生数值。
 *
 * FoodIDs 的每个元素 = 菜品表 MenuDataTable（FMenuData / 菜品行 RowName）的 FoodID，
 * 不再是"食材 ItemID"；食材由菜品行 FMenuData::MenuItems 决定。
 *
 * 以下信息一律实时按菜品表派生，不再另存字段：
 *   UOrderHandle::GetOrderPrice()        = 各菜品 FMenuData::Price 之和
 *   UOrderHandle::GetOrderMaxWaitTime()  = 接单时的最长菜品等待时间 × 关卡等待倍率
 *   UOrderHandle::GetOrderDisplayName()  = 各菜品 FMenuData::FoodName 拼接（多菜用 "+" 连接）
 *   UOrderHandle::GetMachineImageIDs()   = 各菜品 FMenuData::MachineID 去重列表
 */
USTRUCT(BlueprintType)
struct  FOrderData 
{
	GENERATED_BODY()
public:
	/** 本单包含的菜品 ID：每一项都是菜品表（MenuDataTable / FMenuData）的 FoodID。
	 *  一般 1 道；自定义套餐（ULevelOrderCfg::Orders）可多道。 */
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	TArray<int32> FoodIDs;
};

USTRUCT(BlueprintType)
struct  FAppearOrder 
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	int AppearOrderID;
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	float AppearTime;
};

USTRUCT(BlueprintType) // BlueprintType 使其可用于蓝图
struct FFoodInfo  : public FTableRowBase
{
	GENERATED_BODY() // 必须包含的宏
	
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	int32 MachineImageID;
	// 定义属性
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data")
	TObjectPtr<UTexture2D> MachineIcon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data")
	TArray<TObjectPtr<UTexture2D>> OriFoodIcon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data")
	FString Title;
};

UCLASS(BlueprintType)
class ULevelOrderCfg : public UDataAsset 
{
	GENERATED_BODY()
public:
	/** 可选的"自定义套餐"：需要一单多道菜时才配（只填 FoodIDs，每项 = 菜品表的 FoodID）。
	 *  留空则订单池完全由菜品表（MenuDataTable）里 Probabilitys>0 的菜品各成一单。
	 *  菜品基础数值从菜单表派生，等待容忍和迟到规则由关卡配置。 */
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	TArray<FOrderData> Orders;
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	TArray<FAppearOrder> AppearTimes;
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data", meta = (ClampMin = "1"))
	int MaxWaitOrderNum = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Patience", meta = (ClampMin = "0.1"))
	float OrderWaitTimeMultiplier = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Patience", meta = (ClampMin = "0.0", Units = "s"))
	float LateServeGraceSeconds = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Patience", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LateServePriceMultiplier = 0.8f;

	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	float TargetScore;

	/** 新手引导：按天覆盖的“前 N 单”出单顺序（key=天数；FoodIDs = 该天前几单依次点的菜品 FoodID，
	 *  每个 FoodID 一单）。序列内的单优先于常规出单逻辑（配置顺序/随机池），发完后当天剩余订单回退常规逻辑。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Tutorial")
	TMap<int32, FOrderData> DayFoodSequences;

	/** 新手引导：这些天里所有客人耐心值视为无限（订单不会迟到/超时），如 {1, 2}。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Tutorial")
	TArray<int32> InfinitePatienceDays;

	/** 教学之后使用每日自选菜单，固定序列仅保留给教学。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Menu")
	bool bEnableDailyMenu = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Menu", meta = (ClampMin = "1", ClampMax = "6"))
	int32 DailyMenuCapacity = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Menu", meta = (ClampMin = "1.0"))
	float SystemRecommendationPriceMultiplier = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Menu", meta = (ClampMin = "1.0"))
	float ChefRecommendationWeightMultiplier = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Menu")
	int32 FixedTutorialThroughDay = 1;

	/** 首日教学的练习单数，营业结束时间由营业钟决定。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Data|Tutorial", meta = (ClampMin = "0"))
	int32 FirstDayServiceTarget = 0;
};

// UCLASS(BlueprintType)
// class UOriFoodInfo : public UDataAsset
// {
// 	GENERATED_BODY()
// public:
// 	UPROPERTY(EditAnywhere,BlueprintReadWrite)
// 	int MachineImageID;
// 	UPROPERTY(EditAnywhere,BlueprintReadWrite)
// 	TArray<FFoodInfo> Orders;
// };
