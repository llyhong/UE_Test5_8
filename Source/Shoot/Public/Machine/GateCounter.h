#pragma once

#include "CoreMinimal.h"
#include "Interaction/InteractionConfig.h"
#include "GameFramework/Actor.h"
#include "Blueprint/UserWidget.h"
#include "CommonActivatableWidget.h"
#include "GateCounter.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UWidgetComponent;
class ULocalPlayer;
class AShootCharacter;
class UTimeSystem;

/**
 * 大门交互台：玩家靠近后由重叠球注册到角色（AShootCharacter::OverlappingGate），
 * 在范围内按拾取键（PickAction）触发开门营业（调用 UTimeSystem::OpenBusiness）。
 * 仅在营业时段（OpenHour~CloseHour，默认傍晚 17 点 ~ 晚上 22 点）内开门才成功，
 * 否则提示“未到营业时间”。开门后场景灯饰点亮、客人开始到来。
 */
UCLASS(Blueprintable)
class SHOOT_API AGateCounter : public AActor
{
	GENERATED_BODY()

public:
	AGateCounter();

	virtual void BeginPlay() override;

	/** 外观模型（门 / 招牌等），蓝图可替换 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Components")
	TObjectPtr<UStaticMeshComponent> GateMesh;

	/** 交互范围：玩家进入后注册为可开门 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Components")
	TObjectPtr<USphereComponent> InteractionSphere;

	// ============ 交互判定尺度（统一标准，见 InteractionConfig.h） ============
	/** 交互判定半径。C++ 在 OnConstruction（编辑器视口）与 BeginPlay（运行时）都会强制应用，
	 *  会覆盖组件上残留的旧值；要单独调这台设备就改这里，不要直接改组件上的半径 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Interaction", meta = (ClampMin = "10.0"))
	float InteractionRadius = InteractionDistance::Gate;

	/** 判定球心相对 Actor 原点的高度：抬到物体中部，否则贴地的球只在脚踝高度有判定 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Interaction")
	float InteractionCenterHeight = InteractionDistance::CenterHeight;

	/** 编辑器里改上面的值时立即写进组件，关卡视口中即可看到真实判定球 */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** 把 InteractionRadius（× Shoot.InteractScale 倍率）写进交互组件；OnConstruction/BeginPlay/运行时改倍率都会调用，必须幂等 */
	UFUNCTION()
	void ApplyInteractionScale();

	/** 交互提示控件（如“按 E 开门营业”）：靠近时显示，离开隐藏；蓝图可在组件上配置 Widget Class */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shoot|Components")
	TObjectPtr<UWidgetComponent> TipsWidget;

	/** 调试：靠近时打印重叠注册信息，便于排查“靠近没反应” */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Gate|Debug")
	bool bDebug = false;

	/** 玩家按 E 开门营业：成功返回 true（已营业也返回 true），未到营业时间返回 false */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Gate")
	bool OpenBusiness();
	bool OpenMenu(APlayerController* Player);
	UTimeSystem* GetTimeSystem() const;

	/** 开门结果通知（蓝图可播放特效 / 音效 / 飘字）：bSuccess=true 已开始营业，false 未到营业时间 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Shoot|Gate")
	void OnOpenResult(bool bSuccess);

	UFUNCTION()
	void OnInteractionOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnInteractionEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

protected:
	/** 当前占用提示控件的本地玩家（多人分屏隔离用，避免提示被其它玩家误显示） */
	UPROPERTY()
	TObjectPtr<ULocalPlayer> LocalPlayer;
};


class AOrderSystem;
class UFieldCatalogWidget;
class UWidgetComponent;

UCLASS()
class SHOOT_API UDailyMenuPosters : public UUserWidget
{
	GENERATED_BODY()
public:
	UDailyMenuPosters(const FObjectInitializer& Initializer);
	void Draw(const TArray<int32>& Dishes, int32 Recommended, AOrderSystem* System = nullptr);
protected:
	UPROPERTY() TObjectPtr<UTexture2D> ChefThumb;
	UPROPERTY() TObjectPtr<UTexture2D> PosterFrame;
	virtual TSharedRef<SWidget> RebuildWidget() override;
};

UCLASS(Blueprintable)
class SHOOT_API ADailyMenuWall : public AActor
{
	GENERATED_BODY()
public:
	ADailyMenuWall();
protected:
	virtual void BeginPlay() override;
private:
	void BindOrders();
	void RefreshPosters();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Menu Wall", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> WallMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Menu Wall", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UWidgetComponent> Posters;
	UPROPERTY() TWeakObjectPtr<AOrderSystem> Orders;
	FTimerHandle BindTimer;
	TArray<int32> Displayed;
	int32 DisplayedRecommendation = INDEX_NONE;
	int32 DisplayedSystemRecommendation = INDEX_NONE;
	float DisplayedPriceMultiplier = 0.f;
	bool bHasDrawn = false;
};

UCLASS()
class SHOOT_API UGateMenuWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()
public:
	bool Open(AGateCounter* Entrance, AOrderSystem* System);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry&, const FKeyEvent&) override;
	virtual void NativeDestruct() override;
private:
	void Refresh();
	void ToggleDish(int32 ID);
	void RecommendDish(int32 ID);
	void ApplyBusinessAction();
	UFUNCTION() void OnBusinessChanged(bool bOpen);
	TWeakObjectPtr<AGateCounter> Gate;
	UPROPERTY() TObjectPtr<class UTextBlock> BusinessLabel;
	UPROPERTY() TObjectPtr<class UTextBlock> Feedback;
	UPROPERTY() TObjectPtr<class URecipeChoiceButton> BusinessButton;
	bool bShowingClose = false;
	void Close();
	TWeakObjectPtr<AOrderSystem> Orders;
	FTimerHandle SupplyRefreshTimer;
	UPROPERTY() TObjectPtr<UFieldCatalogWidget> Catalog;
	TSharedPtr<struct FFridgeHudMask> HudMask;
};
