// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GuestArrivalSchedule.generated.h"

/**
 * 每日来客排程表行结构（DataTable RowStruct = FGuestArrivalRow）。
 * - 每一行代表一次来客事件（通常 1 位客人；Count>1 表示同一时刻来一波）。
 * - Day 对应 SeasonSystem.SeasonDay（第几天，从 1 开始）。
 * - ArrivalHour 使用营业时钟小时（与 HUD 经营时钟一致，如 8.5 = 8:30）。
 * - 同一天的多行按 ArrivalHour 升序执行；到点时客人已在场则无法入座的按 SpawnRetryDelay 重试。
 * - 当天表走完后不再自动来客；当天没有任何行时回退到 GuestManager 原有的间隔/波峰节奏。
 * 建议 RowName 用 D1_01、D1_02 这类便于排查的命名。
 */
USTRUCT(BlueprintType)
struct FGuestArrivalRow : public FTableRowBase
{
	GENERATED_BODY()

public:
	/** 第几天（SeasonSystem.SeasonDay，从 1 开始） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival", meta = (ClampMin = "1"))
	int32 Day = 1;

	/** 出现时刻（营业时钟小时，8.5 表示 8:30；开门时已过该时刻则立即补生成） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival", meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float ArrivalHour = 8.f;

	/** 这一次同时来的客人数（通常 1；受在场容量与未接单上限约束，放不下会稍后补） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival", meta = (ClampMin = "1", ClampMax = "10"))
	int32 Count = 1;

	/** 对应顾客表行名，留空按普通/特殊概率和行权重随机。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival")
	FName GuestProfileId;

	/** 备注（仅编辑时查看，运行时不使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival")
	FString Note;
};
