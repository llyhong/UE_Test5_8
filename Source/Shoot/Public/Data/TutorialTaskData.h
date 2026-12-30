// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "TutorialTaskData.generated.h"

/** 新手任务类型：决定进度如何统计、箭头指向哪类物体 */
UENUM(BlueprintType)
enum class ETutorialTaskType : uint8
{
	/** 清理就餐区散落物（垃圾/积水）：进度 = 已清理数量 */
	CleanTrash UMETA(DisplayName = "清理垃圾"),
	/** 接待客人：进度 = 完成订单数（服务客人数） */
	ServeGuests UMETA(DisplayName = "接待客人"),
	/** 拾取某物品（如鸡蛋）：背包/手上拿到过就算 */
	PickupItem UMETA(DisplayName = "拾取物品"),
	/** 采摘某食材：bRequireBasket 区分“带篮子/不带篮子” */
	HarvestQuest UMETA(DisplayName = "采摘食材"),
	/** 把食材投入研究炉：进度 = 炉内该食材数量 */
	ResearchItem UMETA(DisplayName = "投入研究"),
	/** 把食材存进仓库/冰箱：进度 = 仓库内该食材数量 */
	StoreToWarehouse UMETA(DisplayName = "存入仓库"),
	/** 赚钱：进度 = 本关累计收入（LevelBP::MoneyEarnedThisLevel 按当天起点做差） */
	EarnMoney UMETA(DisplayName = "赚取金钱"),
	AcceptOrder UMETA(DisplayName = "接受订单"),
	AddToCooker UMETA(DisplayName = "投入锅中"),
	CookDish UMETA(DisplayName = "完成烹饪"),
	CollectDish UMETA(DisplayName = "端起成品"),
	EquipBasket UMETA(DisplayName = "拿起篮子"),
	ResearchRecipe UMETA(DisplayName = "研究解锁菜谱"),
	OpenBusiness UMETA(DisplayName = "开门营业"),
	StockSupplies UMETA(DisplayName = "检查备料"),
	ReturnPlate UMETA(DisplayName = "归还空碟"),
	RefrigerateMeal UMETA(DisplayName = "冷藏成品"),
	RetrieveMeal UMETA(DisplayName = "取出冷藏成品"),
	CollectReheatedMeal UMETA(DisplayName = "取回复热成品"),
	ViewDailyMenu UMETA(DisplayName = "查看今日菜单"),
	DiscoverDish UMETA(DisplayName = "发现新菜"),
	ListDiscoveredDish UMETA(DisplayName = "上架自研菜"),
	ServeDiscoveredDish UMETA(DisplayName = "端出自研菜"),
	/** 保留旧任务表中的枚举值，运行时跳过此任务。 */
	ConnectPower UMETA(Hidden),
	/** 擦拭餐桌上的初始脏迹：进度 = 带 TargetActorTag 的餐桌中已擦干净的数量。
	 *  追加在末尾，避免改变旧任务表已序列化的枚举数值。 */
	CleanTable UMETA(DisplayName = "清理桌子"),
	/** 把客人带到空椅并按 E 安排入座：由 OfferSeat 成功事件推进 */
	SeatGuest UMETA(DisplayName = "安排顾客入座"),
	/** 在收银台按 E 收取账单：由 CollectTableBill 成功事件推进 */
	CollectBill UMETA(DisplayName = "收取账单"),
	/** 到商人 NPC 打开商城页面：由 ANPC::OpenNPCPage 成功事件推进 */
	OpenShop UMETA(DisplayName = "打开商城"),
	/** 在商城购买食材：按 TargetItemID 累加购买数量 */
	BuyIngredient UMETA(DisplayName = "购买食材"),
	/** 拿起商人旁生成的货物箱 BP_ItemBox */
	PickupSupplyBox UMETA(DisplayName = "拿起货物"),
	/** 把货物箱搬到冰箱并按 E 存入箱内食材 */
	StoreSupplyBox UMETA(DisplayName = "搬运货物箱入库"),
	/** 将指定菜品（TargetItemID）加入今日菜单 */
	AddDishToMenu UMETA(DisplayName = "加入菜单"),
	/** 在商城购买指定设备（TargetItemID = EconomyShopItemIDs，如 2005 榨汁机）；枚举值只能末尾追加 */
	BuyEquipment UMETA(DisplayName = "购买设备"),
	/** 打开冰箱界面查看库存：由 AShootCharacter::OpenFridge 成功打开时推进；枚举值只能末尾追加 */
	ViewFridgeInventory UMETA(DisplayName = "查看冰箱库存"),
};

/**
 * 新手任务数据表行结构（RowStruct = FTutorialTaskRow）。
 * 一天可以配多行，按 StepOrder 排序显示；同一天的任务依次开放，箭头指向当前未完成的任务。
 * 目标物件通过 Actor 标签（TargetActorTag）指定，避免写死关卡坐标：
 *  - ResearchItem  → 标签打在研究炉上（留空则找任意 AResearchStove）
 *  - StoreToWarehouse → 标签打在冰箱/仓库上（留空则找任意 AStorageWarehouse）
 *  - HarvestQuest → 标签打在野外的植株/区域上（留空则找任意可采的目标作物）
 */
USTRUCT(BlueprintType)
struct FTutorialTaskRow : public FTableRowBase
{
	GENERATED_BODY()

public:
	/** 第几天（对应 UTimeSystem::Day，从 1 开始） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	int32 Day = 1;

	/** 同一天内的显示顺序（小的在前） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	int32 StepOrder = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	ETutorialTaskType TaskType = ETutorialTaskType::CleanTrash;

	/** 需要完成的数量 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial", meta = (ClampMin = "1"))
	int32 TargetCount = 1;

	/** 目标食材/物品 ID（DT_ItemInfo 行名对应的 ItemID；CleanTrash/ServeGuests 不需要） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	int32 TargetItemID = -1;

	/** HarvestQuest 专用：true = 必须带着篮子采（进篮子），false = 空手采 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	bool bRequireBasket = false;

	/** 目标物件标签：打在研究炉 / 冰箱仓库 / 植株区域等 Actor 上 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	FName TargetActorTag = NAME_None;

	/** 投锅和烹饪任务指定设备；0 时按菜谱推断，旧煎蛋任务使用煎锅。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	int32 TargetMachineID = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	bool bShowNavigation = true;

	/** 显示时扣除之前已完成的单数，例如累计 3 单显示剩下两单的 0/2。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial", meta = (ClampMin = "0"))
	int32 DisplayProgressOffset = 0;

	/** 任务清单里只显示文案，不追加 0/1 进度（如“清理高亮的桌子”） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	bool bHideProgressCount = false;

	/** 进度用全角括号显示，如“采集6个番茄（0/6）” */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	bool bParenthesizedProgress = false;

	/** 引导面板题目（如「今日菜单：」）；同一阶段只在该阶段首行配置，留空则不覆盖 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	FText DayTitle;

	/** 任务列表文案，如“清理地板上的垃圾” */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	FText Description;

	/** 箭头指引文案，如“去研究炉把番茄放进去” */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	FText HintText;

	/** 第一天的任意擦桌任务启用此项时，全部擦桌任务完成后自动开门。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial", meta = (EditCondition = "TaskType == ETutorialTaskType::CleanTable", DisplayName = "擦完桌子后自动开门"))
	bool bAutoOpenBusinessAfterCleaning = false;

	/** Optional teaching order sequence for the business opened by this task. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial", meta = (EditCondition = "TaskType == ETutorialTaskType::OpenBusiness"))
	TArray<int32> TeachingOrderFoodIDs;
};
