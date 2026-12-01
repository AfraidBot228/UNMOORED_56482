#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Debug/QuotaPilot.h"
#include "Monster/MonsterSystem.h"
#include "Power/PowerSystem.h"
#include "Radio/RadioSystem.h"
#include "Repair/RepairSystem.h"
#include "Ship/ShipState.h"
#include "Upgrades/UpgradeSystem.h"
#include "Watch/WatchDirector.h"

#if WITH_DEV_AUTOMATION_TESTS

// Игра без мира для тестов: состояние и шесть систем, связанные так же, как в AUnmooredGameMode::StartPlay.
// Время двигает тест шагами по 0,1 секунды. «Игрок» — тот же автопилот, что у кадров проверки (Debug/QuotaPilot):
// каждый шаг он делает то же, что делал бы человек мышью.
struct FWatchTestRig
{
	UShipState* Ship = NewObject<UShipState>();
	URadioSystem* Radio = NewObject<URadioSystem>();
	UPowerSystem* Power = NewObject<UPowerSystem>();
	URepairSystem* Repair = NewObject<URepairSystem>();
	UMonsterSystem* Monster = NewObject<UMonsterSystem>();
	UWatchDirector* Director = NewObject<UWatchDirector>();
	UUpgradeSystem* Upgrades = NewObject<UUpgradeSystem>();
	TArray<FSignalData> Signals;
	float HearRange = 0;

	static constexpr float StepSeconds = 0.1f;
	float Elapsed = 0;  // секунд игры с начала: часы вахты в это время могли стоять (идёт приём)

	FWatchTestRig(const FBalanceData& Balance, const TArray<FWatchData>& Watches, const TArray<FSignalData>& InSignals, int32 WatchIndex = 0)
		: Signals(InSignals)
		, HearRange(Balance.HearRange)
	{
		Radio->Setup(Ship, Balance, Signals);
		Power->Setup(Ship, Balance);
		Repair->Setup(Ship, Balance);
		Monster->Setup(Ship, Balance, Watches);
		Director->Setup(Ship, Balance, Watches);
		Upgrades->Setup(Ship, Balance, {});
		Director->StartWatch(WatchIndex);
	}

	void Step()
	{
		Power->Advance(StepSeconds);
		Radio->Advance(StepSeconds);
		Repair->Advance(StepSeconds);
		Monster->Advance(StepSeconds);
		Director->Advance(StepSeconds);
		Upgrades->Advance(StepSeconds);
		Elapsed += StepSeconds;
	}

	void Run(float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / StepSeconds); ++Index)
		{
			Step();
		}
	}

	// Играет, пока не выполнится условие. Вернёт false, если за две тысячи секунд игры оно так и не выполнилось.
	template <typename ConditionType>
	bool PlayUntil(ConditionType Condition)
	{
		for (int32 Index = 0; Index < 20000 && !Condition(); ++Index)
		{
			PilotStep(*Ship, *Radio, *Power, *Repair, *Monster, *Director, *Upgrades, Signals, HearRange, StepSeconds);
			Step();
		}
		return Condition();
	}

	// Играет вахту до экрана итога.
	void PlayWatch()
	{
		PlayUntil([this]() { return Director->GetPhase() == EWatchPhase::Summary; });
	}
};

#endif
