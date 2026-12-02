// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "OrderKickCameraModifier.generated.h"

/**
 * 上菜成功的“相机轻推”：0.18 秒内快速衰减的极小位移，只做手感提示，不做大幅震屏。
 * 由 BaseLevelBP 在订单结算时添加并 Trigger，播完自动移除。
 */
UCLASS()
class SHOOT_API UOrderKickCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	/** 重新触发一次轻推；Strength 约 1 为默认幅度（连击高时可略加强） */
	void Trigger(float InStrength);

protected:
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
	float Age = 0.f;
	float Duration = 0.18f;
	float Strength = 1.f;
};
