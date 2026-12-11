// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Interaction/InteractionConfig.h"
#include "GameFramework/Actor.h"
#include "ResearchStove.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UWidgetComponent;
class ULocalPlayer;
class AItemActor;
class AShootCharacter;
class UResearchProgressWidget;

UENUM(BlueprintType)
enum class ETrialMethod : uint8 { Roast, Boil, Fry };

/** 一条研究配方：投入指定食材（ItemID-数量）后研究一段时间，完成即解锁对应菜谱（FoodID） */
USTRUCT(BlueprintType)
struct FResearchRecipe
{
	GENERATED_BODY()

	/** 需要投入的食材：键 = 食材 ItemID（见 DT_ItemInfo），值 = 所需数量 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Research")
	TMap<int32, int32> RequiredItems;

	/** 研究成功后解锁的菜谱（菜品 FoodID，见 DT_Foods） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Research")
	int32 UnlockFoodID = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Research")
	ETrialMethod Method = ETrialMethod::Roast;

	/** 该配方的研究耗时（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Research", meta = (ClampMin = "0"))
	float ResearchTime = 5.f;

	/** 配方名称（仅用于显示 / 日志，便于排查） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Research")
	FString RecipeName;
};

/**
 * 研究炉：专门负责研究新菜谱。
 * 玩家手持食材靠近按 E 投入炉中；食材组合凑齐某条研究配方后，需要玩家空手在炉前按 E 手动开始研究
 * （不再是自动开始），研究计时结束后解锁该配方对应的菜谱（FoodID，写入 UBaseGameInstance::UnlockedRecipeIDs 并广播），
 * 同时播放"首次发现"演出：角色面朝镜头举手，成品模型在双手之间旋转 3 秒。
 *
 * 在关卡中摆放此 Actor 并在 Recipes 里配置配方即可；靠近时由重叠球把自身注册到玩家
 * （AShootCharacter::OverlappingResearchStove）。
 */
UCLASS(Blueprintable)
class SHOOT_API AResearchStove : public AActor
{
	GENERATED_BODY()

public:
	AResearchStove();
	DECLARE_MULTICAST_DELEGATE_TwoParams(FTrialResult,int32,const FString&);
	FTrialResult TrialResult;
	UPROPERTY(Transient) TObjectPtr<class UResearchCartVisual> CartVisual;
	static constexpr int32 TrayCapacity = 4;
	ETrialMethod Method = ETrialMethod::Roast;
	bool IsJournal() const { return ActorHasTag(TEXT("RecipeJournal")); }
	// 纯册子（只开食谱、不能当研究炉）。合并型食谱册（厨房研究炉）不打 JournalOnly。
	bool IsJournalOnly() const { return IsJournal() && ActorHasTag(TEXT("JournalOnly")); }

	// 研究失败退还机制：投料只暂存（实物隐藏保留 / 库存来源记 ID），研究成功才真正消耗。
	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<class AItemActor>> HeldFoodActors;
	// (ItemID, bFromBasket) — 册内选料路径的来源记录（非反射类型，普通成员）
	TArray<TPair<int32,bool>> HeldFoodStock;
	/** 失败/清炉退还：恢复暂存实物或按记录生成等价实物，丢在炉前供玩家捡回 */
	void RefundHeldFoods();
	/** 成功消耗：销毁暂存实物、清空来源记录 */
	void ConsumeHeldFoods();
	TWeakObjectPtr<AShootCharacter> Experimenter;
	bool OpenStation(AShootCharacter* Cook);
	// Used only for the ingredient on the tray, never for previewing a finished dish.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> SampleMesh;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** 炉子外观模型（可在蓝图/实例上选择网格） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Components")
	UStaticMeshComponent* StoveMesh;

	/** 交互范围：玩家进入后注册为可投入食材的研究炉 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Components")
	USphereComponent* InteractionSphere;

	// ============ 交互判定尺度（统一标准，见 InteractionConfig.h） ============
	/** 交互判定半径。C++ 在 OnConstruction（编辑器视口）与 BeginPlay（运行时）都会强制应用，
	 *  会覆盖组件上残留的旧值；要单独调这台设备就改这里，不要直接改组件上的半径 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Interaction", meta = (ClampMin = "10.0"))
	float InteractionRadius = InteractionDistance::Counter;

	/** 判定球心相对 Actor 原点的高度：抬到物体中部，否则贴地的球只在脚踝高度有判定 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Interaction")
	float InteractionCenterHeight = InteractionDistance::CenterHeight;

	/** 编辑器里改上面的值时立即写进组件，关卡视口中即可看到真实判定球 */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** 把 InteractionRadius（× Shoot.InteractScale 倍率）写进交互组件；OnConstruction/BeginPlay/运行时改倍率都会调用，必须幂等 */
	UFUNCTION()
	void ApplyInteractionScale();

	/** 交互提示控件（如“按 E 投入食材研究”）：靠近时显示，离开隐藏；Widget Class 由蓝图配置 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Components")
	TObjectPtr<UWidgetComponent> TipsWidget;

	/** 可研究的配方列表（在蓝图/实例上配置） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Research")
	TArray<FResearchRecipe> Recipes;

	/** 研究完成后是否清空炉内食材（默认 true） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Research")
	bool bClearAfterResearch = true;

	/** 当前炉内已投入的食材（ItemID 列表，含重复项以计数量） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Research")
	TArray<int32> StoredItemIDs;

	/** 是否正在研究中 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Research")
	bool bResearching = false;

	/** 研究剩余时间（秒） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Research")
	float ResearchRemainTime = 0.f;

	/** 本次研究总时长（秒）：进度条按 Remain/Total 显示 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Research")
	float ResearchTotalTime = 0.f;

	/** 研究炉头顶的世界空间进度条（C++ 控件）：炉内有食材或正在研究时可见 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Components")
	UWidgetComponent* ProgressWidgetComp = nullptr;

	/** 当前正在研究的配方索引（未研究时为 INDEX_NONE） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Research")
	int32 ActiveRecipeIndex = INDEX_NONE;

	/**
	 * 玩家投入一个食材到炉中（食材被消耗销毁）。
	 * 配方凑齐后不会自动开始研究，需要玩家在炉前按 E（TryStartMatchingResearch）。
	 * @return true 表示投入成功；false 表示失败（无效食材/研究中/无 ItemID）
	 */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Research")
	bool AddFood(AItemActor* Food);

	/** 玩家确认开始研究：炉内食材正好匹配某条未解锁配方时才启动计时。
	 *  @return false 表示配方没凑齐 / 正在研究 */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Research")
	bool TryStartMatchingResearch();

	/** 清空炉内食材（正在研究则同时取消研究） */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Research")
	void ClearFoods();

	/** 当前投入的食材是否匹配某条配方（返回索引；无匹配返回 INDEX_NONE）。已解锁的配方不再匹配 */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Research")
	int32 FindMatchingRecipeIndex() const;

	/** Checks the physical capacity only; recipe matching happens when cooking finishes. */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Research")
	bool CanAcceptItem(int32 ItemID) const;

	/**
	 * 按炉内现有食材，找"离达成最近"的一条未解锁配方，并给出还缺的食材数量。
	 * @return false 表示没有可研究配方（没配配方 / 全部已解锁）
	 */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Research")
	bool GetMissingItemsForBestRecipe(TMap<int32, int32>& OutMissingItems, int32& OutRecipeIndex) const;

	/** 投入成功通知（蓝图可做特效/音效/UI） */
	UFUNCTION(BlueprintImplementableEvent, Category = "Shoot|Research")
	void OnFoodAdded(int32 ItemID, int32 TotalCount);

	/** 开始研究通知（蓝图可播放研究动画/进度条，Duration 为总时长） */
	UFUNCTION(BlueprintImplementableEvent, Category = "Shoot|Research")
	void OnResearchStart(int32 UnlockFoodID, float Duration);

	/** 研究完成并解锁菜谱通知 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Shoot|Research")
	void OnResearchComplete(int32 UnlockFoodID);

	/** 研究/投入失败通知。Reason: "NoFood" / "NoItemID" / "Busy" / "NoRecipe"（该食材凑不出任何配方，不会被投入） */
	UFUNCTION(BlueprintImplementableEvent, Category = "Shoot|Research")
	void OnResearchFailed(const FString& Reason);

	UFUNCTION()
	void OnInteractionOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnInteractionEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

protected:
	/** 玩家确认后开始研究 */
	void StartResearch(int32 RecipeIndex);

	/** 研究计时结束：解锁菜谱 */
	void FinishResearch();

	/** 写入 GameInstance 解锁菜谱并广播 */
	void UnlockRecipe(int32 FoodID);

	/** 该菜谱是否已解锁（GameInstance 查不到时按未解锁，保持研究炉可用） */
	bool IsRecipeAlreadyUnlocked(int32 FoodID) const;

	/** 把"还缺 XX×N"拼成一句提示；查不到物品名时用 ItemID 兜底 */
	FString DescribeMissingItems(const TMap<int32, int32>& MissingItems) const;

	/** 向所有本地玩家弹一张提示卡（多人同屏各自一份） */
	void NotifyLocalPlayers(const FString& Title, const FString& Body, FLinearColor Accent) const;

	/** 刷新炉顶进度条：研究期间显示并更新，其余时间隐藏 */
	void UpdateProgressWidget();

	UPROPERTY()
	TObjectPtr<UResearchProgressWidget> ProgressWidget = nullptr;

	/** 当前占用提示控件的本地玩家（多人分屏隔离用） */
	UPROPERTY()
	TObjectPtr<ULocalPlayer> LocalPlayer;
};
