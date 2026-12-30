// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/DataTable.h"
#include "Data/TrialMethod.h"
#include "MenuData.generated.h"

class AActor;

/**
 * 
 */
USTRUCT(BlueprintType)
 struct  FMenuData : public FTableRowBase
{
	GENERATED_BODY()

	public:
	UPROPERTY(EditAnywhere,BlueprintReadWrite, meta=(ToolTip="菜品所需食材列表：键为食材ItemID（详见DT_Foods数据表），值为该食材所需数量。"), Category = "Shoot|Data")
	TMap<int,int> MenuItems; // int-int 食材ItemID-数量 ItemID查看DT_Foods

	/** 菜品图标（成品图标）：UI 显示菜单 / 订单时使用（按 FoodID 取，见 UFoodSystem::GetFoodIcon）。
	 *  各"食材"的图标不在这里配，请到物品表 DT_ItemInfo（FItemActorInfo::Icon）按食材行配置。 */
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	TObjectPtr<UTexture2D> MenuIcon = nullptr;

	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	FString FoodName;
	//-1:err,-2:not init
	// 行名（RowName）约定就是 FoodID（如 "3"）：行名为纯数字时以行名为准，本字段只做兼容兜底
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	int32 FoodID;
	/** 可制作该菜品的机器 ID（对应 ACookingMachine::MachineID）；
	 *  0 = 通用，任何灶台都能做（因此旧数据不填也不会被卡住） */
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	int32 MachineID = 0;

	/** 需要研究解锁：勾选后（默认不勾）开局不可点单、不可下锅，
	 *  必须在研究炉研究成功（AResearchStove → UBaseGameInstance::UnlockedRecipeIDs）后才会启用。
	 *  用“需要研究”而不是“默认解锁”是为了让旧数据表缺这一列时按 false 加载，保持原行为。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Recipe")
	bool bRequiresResearch = false;

	/** 首次在本行 MachineID 对应设备上做成菜品时解锁菜谱。需要填写明确的设备 ID。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Recipe", meta = (EditCondition = "bRequiresResearch"))
	bool bResearchOnCookingMachine = false;

	/** ForestTrial 研究台从本行 MenuItems 读取试菜材料。选择 Use Existing Recipe 则沿用原有配方入口。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Recipe", meta = (EditCondition = "bRequiresResearch && !bResearchOnCookingMachine"))
	ETrialMethod TrialResearchMethod = ETrialMethod::None;

	/** 研究线索：菜谱图鉴里未解锁菜品显示的文字（不直接写出食材配方，只给方向，如"闻起来像鸡肉和蘑菇"）。
	 *  留空时图鉴显示默认提示，不影响研究本身（研究炉仍按 FResearchRecipe 的 RequiredItems 匹配）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Recipe")
	FText ResearchHint;

	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	float CookingTime;
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	bool CanOverCook;
	/** 单次看锅奖励：仅配置给一种煎锅菜；错过只失去佳品奖励。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Cooking")
	bool bRequiresAttention = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Cooking")
	int32 AttentionUnlockDay = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Cooking", meta = (ClampMin = "0.1", ClampMax = "0.8"))
	float AttentionProgress = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Cooking", meta = (ClampMin = "1.0"))
	float AttentionWindowSeconds = 4.f;
	/** 烹饪完成后生成的成品类（如"番茄炒鸡蛋"菜品对应的成品） */
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Data")
	TSubclassOf<AActor> CookedActorClass;

	// ========== 用餐结束后留在桌上的空碟 / 空碗模型 ==========
	/** 客人吃完留下的空碟模型；留空则保留成品原本的网格。
	 *  例：煎鸡蛋 / 番茄炒蛋用 cc0_plate，炖番茄（番茄汤）用 bowl。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Plate", meta = (ToolTip = "客人吃完后留在桌上的空碟/空碗模型；留空则沿用成品原网格"))
	TSoftObjectPtr<UStaticMesh> EmptyPlateMesh = nullptr;

	/** 空碟模型挂到成品 ItemMesh 上时的缩放（默认 1，1，1） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Plate")
	FVector EmptyPlateScale = FVector::OneVector;

	/** 空碟模型相对成品 ItemMesh 的位置偏移（默认不偏移） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Plate")
	FVector EmptyPlateLocationOffset = FVector::ZeroVector;

	// ========== 订单属性（原 ULevelOrderCfg::Orders / FOrderData 里的字段，已合并到菜品行） ==========
	/** 售价：完成含本菜品的订单时获得的金钱 / 分数（原 FOrderData::Price）。
	 *  多道菜组成的订单价格 = 各菜品 Price 之和（由 UOrderHandle::GetOrderPrice 实时汇总） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Order")
	int32 Price = 0;

	/** 最长等待时间（秒）：超时算订单失败（原 FOrderData::MaxWaitTime）。
	 *  多道菜组成的订单取其中的最大值（由 UOrderHandle::GetOrderMaxWaitTime 实时汇总） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Order")
	float MaxWaitTime = 60.f;

	/** 出现在本关订单池里的权重：越大越容易被点到；<=0 表示这道菜不会出现在订单里
	 *  （原 FOrderData::Probabilitys）。全为 0 时订单系统退化为均匀随机 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Order")
	float Probabilitys = 1.f;

	/** 最早出现的营业日（UTimeSystem::Day，从 1 开始）：当前天数小于该值时，
	 *  这道菜不会进订单池（例如番茄类菜设定为第 2 天）。0/1 = 第一天就可以点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Order")
	int32 UnlockDay = 0;

	/** 野外专属菜品：本菜需要野外食材（DT_ItemInfo 里 bWildOnly=true 的食材）。
	 *  勾选后这道菜不会进常规订单池，只在备料窗口内作为「限时高价订单」发放（见第 16 节）。
	 *  默认 false，旧菜品不受影响。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Order|Wild")
	bool bRequiresWildIngredient = false;

	// ========== 成品品质奖励（上菜时按成品品质额外结算，叠加在基础菜价/声誉之上） ==========
	/** 佳品：额外金钱（在订单基础金钱之外） */
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Quality")
	int32 PremiumBonusMoney = 0;
	/** 佳品：额外声誉 */
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Quality")
	int32 PremiumBonusReputation = 0;
	/** 次品：额外金钱（可设为负数表示扣钱） */
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Quality")
	int32 InferiorBonusMoney = 0;
	/** 次品：额外声誉（可设为负数表示扣声誉） */
	UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Shoot|Quality")
	int32 InferiorBonusReputation = 0;

	bool UsesMachineResearch() const
	{
		return bRequiresResearch && bResearchOnCookingMachine && MachineID > 0;
	}

	int GetNumOfItems() const
	{
		int sum = 0;
		for (const TPair<int, int>& foodMat : MenuItems) //遍历当前容器食材
		{
			sum += foodMat.Value;
		}
		return sum;
	}

	/** MenuItems 里第一个食材的 ItemID（没有食材时返回 INDEX_NONE）。用于只显示一个"主图标"的场景 */
	int32 GetFirstItemID() const
	{
		for (const TPair<int, int>& Item : MenuItems)
		{
			return Item.Key;
		}
		return INDEX_NONE;
	}

	/** MenuItems 的食材 ItemID 列表（与 FItemActorInfo::Icon 的键一一对应） */
	TArray<int32> GetItemIDs() const
	{
		TArray<int32> Out;
		Out.Reserve(MenuItems.Num());
		for (const TPair<int, int>& Item : MenuItems)
		{
			Out.Add(Item.Key);
		}
		return Out;
	}

	/** 从行名解析菜品 ID：行名为纯数字（约定 RowName == FoodID）时返回该值，否则返回 INDEX_NONE */
	static int32 GetFoodIDFromRowName(FName RowName)
	{
		const FString RowNameStr = RowName.ToString();
		return RowNameStr.IsNumeric() ? FCString::Atoi(*RowNameStr) : INDEX_NONE;
	}

	/** 本行的菜品 ID：行名为数字时以行名为准，否则退回 FoodID 字段（兼容未改行名的旧数据） */
	int32 ResolveFoodID(FName RowName) const
	{
		const int32 RowNameID = GetFoodIDFromRowName(RowName);
		return RowNameID != INDEX_NONE ? RowNameID : FoodID;
	}
};

// 注：原 FLevelInfo 已合并进 FLevelGoalRow（见 Game/LevelGoalData.h），本文件不再单独定义。
// FLevelGoalRow 现在同时承载“关卡目标条件”与“关卡入口/选择信息”（LevelPath / LevelDes / BackgroundTexture 等）。
