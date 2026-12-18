#pragma once

#include "CoreMinimal.h"
#include "Dialogue/DialogueProvider.h"
#include "Engine/DataTable.h"
#include "GameFramework/Character.h"
#include "UI/PlayerMenuWidget.h"
#include "NPC.generated.h"

class UInteractionDialogueComponent;
class UDialogueWidget;

UENUM(BlueprintType)
enum class ENPCType : uint8
{
	General UMETA(DisplayName = "普通 NPC"),
	Upgrade UMETA(DisplayName = "升级"),
	Shopkeeper UMETA(DisplayName = "商城老板")
};

UENUM(BlueprintType)
enum class ENPCPageMode : uint8
{
	ByType UMETA(DisplayName = "按 NPC 类型"),
	Specific UMETA(DisplayName = "指定页面"),
	None UMETA(DisplayName = "仅对话")
};

UENUM(BlueprintType)
enum class ENPCInteractionMode : uint8
{
	ByType UMETA(DisplayName = "按 NPC 类型"),
	Dialogue UMETA(DisplayName = "先对话"),
	Direct UMETA(DisplayName = "直接打开页面")
};

/** 使用行名区分同一类型的不同角色。 */
USTRUCT(BlueprintType)
struct SHOOT_API FNPCProfileRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="NPC")
	ENPCType NPCType = ENPCType::General;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="NPC")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue", meta=(MultiLine=true))
	FText Greeting;

	/** 留空时使用角色蓝图的模型、动画和变换。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance")
	TSoftClassPtr<UAnimInstance> AnimClass;

	/** 模型相对角色胶囊的变换。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance")
	FTransform MeshTransform = FTransform(FRotator(0, -90, 0), FVector(0, 0, -88));

	/** 按类型时，升级打开小店成长簿，商城老板打开商城，普通 NPC 只对话。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Page")
	ENPCPageMode PageMode = ENPCPageMode::ByType;

	/** 商城老板默认直接开页面，其他类型先对话。页面不可用时回到对话。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Page")
	ENPCInteractionMode InteractionMode = ENPCInteractionMode::ByType;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Page", meta=(EditCondition="PageMode == ENPCPageMode::Specific"))
	EPlayerMenuTab Page = EPlayerMenuTab::Shop;

	/** 不填时使用目标页签的名称。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Page")
	FText PageButtonLabel;

	/** 留空时沿用通用的“取消”。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FText CloseButtonLabel;

	TOptional<EPlayerMenuTab> ResolvePage(const UObject* Context) const;
	bool OpensDirectly() const;
};

/** 站立交互角色。普通对话和商城直接用此类，有额外业务时再派生。 */
UCLASS(Blueprintable)
class SHOOT_API ANPC : public ACharacter, public IDialogueProvider
{
	GENERATED_BODY()

public:
	ANPC();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Shoot|Components")
	TObjectPtr<UInteractionDialogueComponent> DialogueComponent;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shoot|NPC", meta=(RowType="/Script/Shoot.NPCProfileRow"))
	FDataTableRowHandle NPCProfile;

	UFUNCTION(BlueprintPure, Category="Shoot|NPC")
	FNPCProfileRow GetNPCProfile() const;

	UFUNCTION(BlueprintCallable, Category="Shoot|NPC")
	bool OpenNPCPage(APawn* Interactor);

	virtual FString GetInteractionLabel() const override;
	virtual bool TryDirectInteraction(APawn* Interactor) override;
	virtual FDialogueData RequestDialogueData_Implementation(APawn* Interactor) override;
	virtual void HandleDialogueButton_Implementation(APawn* Interactor, int32 ButtonID) override;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;
	virtual void AppendDialogueButtons(FDialogueData& Data) const {}

private:
	// 软引用让 CommonUI 在加载对话蓝图前完成初始化。
	UPROPERTY()
	TSoftClassPtr<UDialogueWidget> DefaultDialogueWidget;

	void ApplyAppearance();
};
