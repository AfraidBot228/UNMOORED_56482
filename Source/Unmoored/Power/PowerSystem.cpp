#include "Power/PowerSystem.h"

#include "Ship/ShipState.h"

void UPowerSystem::Setup(UShipState* InShip, const FBalanceData& InBalance)
{
	Ship = InShip;
	Balance = InBalance;
}

void UPowerSystem::SetPowered(EConsumer Consumer, bool bOn)
{
	if (Ship && (!bOn || !bTripped))
	{
		// Тумблеры приёмника и света замечает записка.
		if (Ship->IsPowered(Consumer) != bOn && Consumer == EConsumer::Radio)
		{
			Ship->RecordAction(bOn ? EPlayerAction::RadioOn : EPlayerAction::RadioOff);
		}
		if (Ship->IsPowered(Consumer) != bOn && Consumer == EConsumer::Light)
		{
			Ship->RecordAction(bOn ? EPlayerAction::LightOn : EPlayerAction::LightOff);
		}
		Ship->SetPowered(Consumer, bOn);
	}
}

float UPowerSystem::GetChargePerSecond(EConsumer Consumer) const
{
	switch (Consumer)
	{
	case EConsumer::Light:  return Balance.LightChargePerSecond;
	case EConsumer::Radio:  return Balance.RadioChargePerSecond;
	case EConsumer::Engine: return Ship->IsUnderway() ? Balance.EngineChargePerSecond : Balance.EngineIdleChargePerSecond;
	default:                return 0;  // лебёдка тратит заряд, только пока крутится барабан: это считает ход вахты
	}
}

void UPowerSystem::Advance(float DeltaSeconds)
{
	if (!Ship)
	{
		return;
	}

	// 1. Генератор копит заряд, запитанные потребители его тратят. Расход пишется на потребителя — для итога вахты.
	Ship->AddCharge(Balance.GeneratorChargePerSecond * DeltaSeconds, Balance.ChargeMax);
	for (int32 Index = 0; Index < ConsumerCount; ++Index)
	{
		const EConsumer Consumer = EConsumer(Index);
		if (Ship->IsWorking(Consumer))
		{
			Ship->SpendCharge(Consumer, GetChargePerSecond(Consumer) * DeltaSeconds);
		}
	}

	// 2. Заряд на нуле: щиток отключает всех. Включить снова можно, когда генератор накопит запас.
	if (Ship->GetCharge() <= 0)
	{
		bTripped = true;
		for (int32 Index = 0; Index < ConsumerCount; ++Index)
		{
			Ship->SetPowered(EConsumer(Index), false);
		}
	}
	else if (Ship->GetCharge() >= Balance.BreakerResetCharge)
	{
		bTripped = false;
	}

	// 3. Как меняется заряд сейчас: разница с прошлым шагом (с тем, что за шаг потратили расшифровка и барабан).
	//    Новая вахта ставит свой заряд: такой шаг — не расход, его пропускаем.
	if (DeltaSeconds <= 0)
	{
		return;
	}
	const bool bNewWatch = Ship->GetWatchStarts() != LastWatchStarts;
	LastWatchStarts = Ship->GetWatchStarts();
	ChargeRate = bNewWatch ? 0.f : (Ship->GetCharge() - LastCharge) / DeltaSeconds;
	LastCharge = Ship->GetCharge();
}
