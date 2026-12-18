// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Dialogue/DialogueDefinitions.h"
#include "DialogueProvider.generated.h"

class APawn;

/** 对话内容提供接口：任何想拥有对话能力的 Actor（NPC 或后续新增角色）都应实现它 */
UINTERFACE(MinimalAPI, Blueprintable)
class UDialogueProvider : public UInterface
{
	GENERATED_BODY()
};

class SHOOT_API IDialogueProvider
{
	GENERATED_BODY()

public:
	/** 提供交互提示，并允许直接处理交互。返回 false 时组件继续打开对话。 */
	virtual FString GetInteractionLabel() const { return TEXT("开始对话"); }
	virtual bool TryDirectInteraction(APawn* Interactor) { return false; }

	/** 提供对话内容（标题 / 正文 / 按钮）。C++ 与蓝图均可实现 */
	UFUNCTION(BlueprintNativeEvent, Category = "Shoot|Dialogue")
	FDialogueData RequestDialogueData(APawn* Interactor);

	/** 处理按钮点击（ButtonID 由按钮定义给出） */
	UFUNCTION(BlueprintNativeEvent, Category = "Shoot|Dialogue")
	void HandleDialogueButton(APawn* Interactor, int32 ButtonID);
};
