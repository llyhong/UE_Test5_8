// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GuestArrivalSchedule.generated.h"

/**
 * 每日来客排程表行结构（DataTable RowStruct = FGuestArrivalRow）。
 * - 每一行代表一组来客，同组客人逐位进场。
 * - Day 对应 SeasonSystem.SeasonDay（第几天，从 1 开始）。
 * - 同一天按 ArrivalOrder 升序执行；ArrivalIntervalSeconds 从翻完营业牌或上一组完成入场时开始计时。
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

	/** 旧表时刻。未填写 ArrivalOrder 的旧行仍可用相邻时刻差换算间隔。 */
	UPROPERTY()
	float ArrivalHour = 8.f;

	/** 同一营业日内的来客顺序，从 1 开始。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival", meta = (ClampMin = "1"))
	int32 ArrivalOrder = 0;

	/** 翻完营业牌后，或上一组最后一位客人进场后，到下一组出现的游戏秒数。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival", meta = (ClampMin = "0.0", Units = "s"))
	float ArrivalIntervalSeconds = 0.f;

	/** 这一组的客人数，受在场容量和未接单上限约束。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival", meta = (ClampMin = "1", ClampMax = "10"))
	int32 Count = 1;

	/** 对应顾客表行名，留空按普通/特殊概率和行权重随机。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival")
	FName GuestProfileId;

	/** 备注（仅编辑时查看，运行时不使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|GuestArrival")
	FString Note;
};
