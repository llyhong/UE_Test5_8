// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/StaticMesh.h"
#include "PlantInfo.generated.h"

class AItemActor;

/**
 * 单个生长阶段配置（可在 DataTable 中按数组顺序配置多个阶段，如：种子 -> 发芽 -> 结果）
 */
USTRUCT(BlueprintType)
struct FPlantGrowthStage
{
	GENERATED_BODY()

public:
	/** 阶段名（如：种子 / 发芽 / 结果），用于 UI 显示 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Growth")
	FName StageName = NAME_None;

	/** 该阶段所需的生长时间（秒），受 FPlantInfo::GrowthSpeed 影响 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Growth")
	float StageDuration = 5.f;

	/** 该阶段显示的模型（可直接在编辑器选择，留空则保持上一阶段模型） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Growth")
	TObjectPtr<UStaticMesh> StageMesh;

	/** 该阶段的缩放 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Growth")
	FVector StageScale = FVector::OneVector;
};

/**
 * 植物配置数据表行：浇水 / 驱虫 / 生长阶段 / 生长速度 / 果实 均通过此 Struct 配置
 * 在编辑器中使用 DataTable（RowType = "PlantInfo"）即可批量配置不同植物。
 */
USTRUCT(BlueprintType)
struct FPlantInfo : public FTableRowBase
{
	GENERATED_BODY()

public:
	// ========== 独立野外采摘（不走浇水、虫害、照料或熟度） ==========
	/** 默认启用，旧数据表行无需补填；关闭后使用原种植逻辑。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|WildHarvest")
	bool bWildHarvest = true;

	/** 成功采摘后再次可采的秒数；运行时也保证至少 1 秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|WildHarvest",
		meta = (EditCondition = "bWildHarvest", ClampMin = "1.0", Units = "s"))
	float WildRespawnSeconds = 120.f;

	/** 整株作物采空后的显示阶段；挂果植株保持最后阶段，仅移除果实。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|WildHarvest",
		meta = (EditCondition = "bWildHarvest && !bShowFruitOnPlant", ClampMin = "0"))
	int32 WildDepletedStageIndex = 0;

	/** 交互球与角色胶囊外额外允许的距离（厘米），避免边缘判定抖动。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|WildHarvest",
		meta = (EditCondition = "bWildHarvest", ClampMin = "0.0", Units = "cm"))
	float WildHarvestRangeTolerance = 20.f;

	// ========== 生长阶段（可配置，按数组顺序推进） ==========
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Growth")
	TArray<FPlantGrowthStage> GrowthStages;

	/** 生长速度倍率（>1 更快，<1 更慢） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Growth")
	float GrowthSpeed = 1.f;

	// ========== 浇水 ==========
	/** 是否需要浇水（缺水分时停止生长） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Water")
	bool bRequiresWater = true;

	/** 水分上限 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Water")
	float WaterMax = 100.f;

	/** 每秒消耗的水量（缺水分则停止生长） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Water")
	float WaterConsumeRate = 1.f;

	/** 需水窗口模式（默认关闭，保持原有“浇一次水长到结果”的玩法）：
	 *  true  = 每个生长阶段开始时土壤是干的，阶段进度到达 ThirstWindowProgress 时打开一次“口渴窗口”；
	 *          窗口内浇水会立即满足并恢复全速生长，错过则本阶段剩余时间按 ThirstGrowthPenalty 减速。
	 *          窗口期间生长暂停，给玩家明确的“现在该浇水了”节奏。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Water|Thirst")
	bool bUseThirstWindows = false;

	/** 口渴窗口打开的进度阈值（0..1，占当前阶段时长的比例） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Water|Thirst",
		meta = (EditCondition = "bUseThirstWindows", ClampMin = "0.05", ClampMax = "1.0"))
	float ThirstWindowProgress = 0.65f;

	/** 口渴窗口持续时间（秒）：窗口内未浇水则视为错过，之后本阶段减速生长 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Water|Thirst",
		meta = (EditCondition = "bUseThirstWindows", ClampMin = "1.0", Units = "s"))
	float ThirstWindowSeconds = 8.f;

	/** 错过口渴窗口后的生长速度倍率（1=不惩罚，0.5=半速长完本阶段） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Water|Thirst",
		meta = (EditCondition = "bUseThirstWindows", ClampMin = "0.05", ClampMax = "1.0"))
	float ThirstGrowthPenalty = 0.5f;

	// ========== 照料连击 ==========
	/** 是否启用照料连击：收获前 CareComboWindowSeconds 内浇过水（若本周期生过虫，还需及时驱虫）则产量加成 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Care")
	bool bEnableCareCombo = true;

	/** 照料连击的有效时间窗（秒）：浇水/驱虫时间距收获不超过该值才算连击 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Care",
		meta = (EditCondition = "bEnableCareCombo", ClampMin = "1.0", Units = "s"))
	float CareComboWindowSeconds = 30.f;

	/** 照料连击触发时额外增加的产量（果实数量） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Care",
		meta = (EditCondition = "bEnableCareCombo", ClampMin = "0"))
	int32 CareComboBonusYield = 1;

	// ========== 驱虫 ==========
	/** 是否会生虫（生虫时停止生长，需要驱虫） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Pest")
	bool bCanGetPest = true;

	/** 每隔多少秒可能生虫（<=0 表示不会随机生虫，只能手动测试/外部触发） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Pest")
	float PestInterval = 30.f;

	// ========== 果实 ==========
	/** 按 E 时是否摇树并掉落果实；果实类型和数量复用 FruitClass / FruitCount。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Fruit")
	bool bShakeToDropFruit = false;

	/** 两次摇树之间的间隔，避免连续按键重复生成果实。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Fruit", meta = (EditCondition = "bShakeToDropFruit", ClampMin = "0.0", Units = "s"))
	float ShakeCooldown = 1.5f;

	/** 是否在植物上显示果实模型：false 时不会在树上长出可见果实（如番茄/玉米这类整株模型本身就是成熟形态的作物），
	 *  但成熟后依然可以采摘并获得果实，熟度 / 品质 / 采摘逻辑完全不变。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Fruit")
	bool bShowFruitOnPlant = true;

	/** 结出的果实类型（采摘时按此类型产出，必须配置才能采摘） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Fruit")
	TSubclassOf<AItemActor> FruitClass = nullptr;

	/** 成熟时结出的果实数量 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Fruit")
	int32 FruitCount = 1;

	/** 果实挂点（植物模型上的插槽名）。多个果实时按 “基础名_索引” 自动对齐到对应插槽（如 Fruit_0 / Fruit_1 / Fruit_2…）；不足时回退到基础名。
	 *  仅在 bShowFruitOnPlant=true 时有效（不显示果实时无需挂点）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Fruit", meta = (EditCondition = "bShowFruitOnPlant"))
	FName FruitAttachSocket = NAME_None;

	/** 被玩家摘果后是否自动重新开始结果（循环生长，否则摘一次后停止） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Fruit")
	bool bAutoRefruit = false;

	/** 自动重新结果时，每隔多少秒再长出一个果实（秒）。<=0 表示摘后立即一次性重新结满；>0 表示逐个生长（每隔该秒数长一个） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Fruit")
	float RefruitInterval = 0.f;

	/** 摘果后，重新开始成长（重置回第一阶段）之前需要等待的秒数；0=立即重新开始（无延迟）。
	 *  延迟期间植被保持“已收获/等待”状态，不重新生长也不可再次采摘。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Fruit")
	float RegrowDelayAfterHarvest = 0.f;

	// ========== 熟度（结果阶段内的“成熟 / 熟过头”子阶段） ==========
	/** 是否启用熟度子阶段：结果后继续计时，区分“成熟”与“熟过头”，从而决定采摘品质 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Ripeness")
	bool bEnableRipeness = true;

	/** 进入结果阶段后，经过多久（秒）达到“成熟”（此窗口内采摘 = 佳品） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Ripeness", meta = (EditCondition = "bEnableRipeness", ClampMin = "0"))
	float RipeTime = 8.f;

	/** 进入结果阶段后，经过多久（秒）达到“熟过头”（此窗口后采摘 = 次品） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Ripeness", meta = (EditCondition = "bEnableRipeness", ClampMin = "0"))
	float OverripeTime = 25.f;
};
