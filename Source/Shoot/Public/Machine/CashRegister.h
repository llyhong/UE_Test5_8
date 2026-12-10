#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CashRegister.generated.h"

/**
 * 收银台锚点 Actor：客人吃完后会走到离自己最近的本类实例旁排队，
 * 玩家靠近后按 E 收钱（GuestCharacter::OpenTableBill 按本类查找）。
 * 场景里直接放本类或其蓝图子类（如 BP_CashRegister）即可，换模型/挪位置不影响判定。
 */
UCLASS(Blueprintable)
class SHOOT_API ACashRegister : public AActor
{
	GENERATED_BODY()

public:
	ACashRegister();
};
