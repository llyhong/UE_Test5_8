#include "NPC/NPC.h"

#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dialogue/DialogueComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "ShootCharacter.h"
#include "UI/DialogueWidget.h"
#include "UI/ShopGrowthWidget.h"
#include "Game/TutorialTaskManager.h"
#include "Data/TutorialTaskData.h"

TOptional<EPlayerMenuTab> FNPCProfileRow::ResolvePage(const UObject* Context) const
{
	EPlayerMenuTab Target = Page;
	if (PageMode == ENPCPageMode::None) return {};
	if (PageMode == ENPCPageMode::ByType)
	{
		switch (NPCType)
		{
		case ENPCType::Shopkeeper: Target = EPlayerMenuTab::Shop; break;
		case ENPCType::Upgrade: Target = EPlayerMenuTab::Growth; break;
		default: return {};
		}
	}
	if (Target >= EPlayerMenuTab::Count || (Target == EPlayerMenuTab::Growth && !UShopGrowthWidget::CanOpen(Context))) return {};
	return Target;
}

bool FNPCProfileRow::OpensDirectly() const
{
	return InteractionMode == ENPCInteractionMode::Direct ||
		(InteractionMode == ENPCInteractionMode::ByType && NPCType == ENPCType::Shopkeeper);
}

ANPC::ANPC()
{
	PrimaryActorTick.bCanEverTick = false;
	GetCharacterMovement()->SetMovementMode(MOVE_None);

	// 沿用旧升级蓝图的子对象名，保留已有的交互半径和对话控件覆盖。
	DialogueComponent = CreateDefaultSubobject<UInteractionDialogueComponent>(TEXT("DialogueComponent"));
	DefaultDialogueWidget = FSoftObjectPath(TEXT("/Game/_Demo/Blueprints/UI_2D/Dialogue/WBP_DialogueWidget.WBP_DialogueWidget_C"));

	NPCProfile.DataTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/DT_NPCProfiles.DT_NPCProfiles"), nullptr, LOAD_NoWarn);
	NPCProfile.RowName = TEXT("General");
}

FNPCProfileRow ANPC::GetNPCProfile() const
{
	if (NPCProfile.DataTable && !NPCProfile.RowName.IsNone())
	{
		if (const auto* Row = NPCProfile.GetRow<FNPCProfileRow>(TEXT("ANPC::GetNPCProfile")))
		{
			return *Row;
		}
	}
	FNPCProfileRow Fallback;
	Fallback.DisplayName = DialogueComponent->DefaultTitle;
	Fallback.Greeting = NSLOCTEXT("NPC", "Welcome", "欢迎，选择你要进行的操作：");
	return Fallback;
}

void ANPC::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyAppearance();
}

void ANPC::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (!DialogueComponent->DialogueWidgetClass)
	{
		DialogueComponent->DialogueWidgetClass = DefaultDialogueWidget.LoadSynchronous();
	}
	// 已放在关卡中的实例也读取最新的表配置。
	ApplyAppearance();
}

void ANPC::ApplyAppearance()
{
	const FNPCProfileRow Profile = GetNPCProfile();
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body || Profile.Mesh.IsNull())
	{
		return;
	}
	if (USkeletalMesh* Model = Profile.Mesh.LoadSynchronous())
	{
		Body->SetSkeletalMesh(Model);
		Body->SetRelativeTransform(Profile.MeshTransform);
		Body->SetAnimInstanceClass(Profile.AnimClass.LoadSynchronous());
	}
}

FString ANPC::GetInteractionLabel() const
{
	const FNPCProfileRow Profile = GetNPCProfile();
	if (Profile.OpensDirectly())
	{
		if (const auto Page = Profile.ResolvePage(this))
		{
			return FString::Printf(TEXT("打开%s"), UPlayerMenuWidget::GetTabLabel(static_cast<int32>(Page.GetValue())));
		}
	}
	return IDialogueProvider::GetInteractionLabel();
}

bool ANPC::TryDirectInteraction(APawn* Interactor)
{
	return GetNPCProfile().OpensDirectly() && OpenNPCPage(Interactor);
}

FDialogueData ANPC::RequestDialogueData_Implementation(APawn* Interactor)
{
	const FNPCProfileRow Profile = GetNPCProfile();
	FDialogueData Data;
	Data.Title = Profile.DisplayName;
	Data.Body = Profile.Greeting;
	AppendDialogueButtons(Data);

	if (const TOptional<EPlayerMenuTab> Page = Profile.ResolvePage(this))
	{
		FDialogueButton& Button = Data.Buttons.AddDefaulted_GetRef();
		Button.ButtonID = DIALOGUE_OPEN_PAGE_BUTTON_ID;
		Button.Label = Profile.PageButtonLabel.IsEmpty()
			? FText::FromString(UPlayerMenuWidget::GetTabLabel(static_cast<int32>(Page.GetValue())))
			: Profile.PageButtonLabel;
	}

	FDialogueButton& Cancel = Data.Buttons.AddDefaulted_GetRef();
	Cancel.Label = Profile.CloseButtonLabel.IsEmpty() ? NSLOCTEXT("NPC", "Cancel", "取消") : Profile.CloseButtonLabel;
	Cancel.ButtonID = DIALOGUE_CLOSE_BUTTON_ID;
	return Data;
}

void ANPC::HandleDialogueButton_Implementation(APawn* Interactor, int32 ButtonID)
{
	if (ButtonID == DIALOGUE_OPEN_PAGE_BUTTON_ID)
	{
		OpenNPCPage(Interactor);
	}
}

bool ANPC::OpenNPCPage(APawn* Interactor)
{
	const FNPCProfileRow Profile = GetNPCProfile();
	const TOptional<EPlayerMenuTab> Page = Profile.ResolvePage(this);
	AShootCharacter* Player = Cast<AShootCharacter>(Interactor);
	APlayerController* PC = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
	if (!Page || !PC || !PC->IsLocalController())
	{
		return false;
	}

	// 先退出对话，防止组件刷新旧按钮或重置新页面的输入模式。
	if (DialogueComponent->IsDialogueOpen())
	{
		DialogueComponent->CloseDialogue();
	}
	const bool bShop = Page.GetValue() == EPlayerMenuTab::Shop;
	UPlayerMenuWidget::OpenForPlayer(PC, Player, static_cast<int32>(Page.GetValue()),
		bShop && Profile.NPCType == ENPCType::Shopkeeper ? this : nullptr);
	const bool bOpened = UPlayerMenuWidget::IsOpenForPlayer(PC);
	if (bOpened && bShop)
	{
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::OpenShop, INDEX_NONE, this);
	}
	return bOpened;
}
