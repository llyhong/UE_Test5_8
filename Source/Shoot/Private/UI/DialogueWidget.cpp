// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/DialogueWidget.h"

TOptional<FUIInputConfig> UDialogueWidget::GetDesiredInputConfig() const
{
	if (TOptional<FUIInputConfig> BlueprintConfig = Super::GetDesiredInputConfig())
	{
		return BlueprintConfig;
	}
	// Keep the gameplay interaction key available to close dialogue.
	return FUIInputConfig(ECommonInputMode::All, EMouseCaptureMode::NoCapture);
}

void UDialogueWidget::ReportButtonClicked(int32 ButtonID)
{
	OnButtonClicked.Broadcast(ButtonID);
}
