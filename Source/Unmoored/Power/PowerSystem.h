#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "PowerSystem.generated.h"

class UShipState;

// Питание судна: генератор всегда копит заряд, каждый запитанный потребитель его тратит (двигатель на ходу — много,
// на холостом — мало: на ходу ли судно, пишет в состояние ход вахты).
// Всё сразу генератор не тянет: заряд дошёл до нуля — щиток отключает всех потребителей,
// и включить их снова можно, только когда генератор накопит BreakerResetCharge.
// Поэтому частое щёлканье тумблером на пустой батарее ничего не даёт.
//
// Знает только состояние (UShipState) и числа баланса. Кто запитан, лежит в состоянии: это читают другие системы.
UCLASS()
class UPowerSystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void Setup(UShipState* InShip, const FBalanceData& InBalance);

	// Ввод: тумблер щитка. Пока щиток отключён, включить потребителя нельзя; выключить можно всегда.
	void SetPowered(EConsumer Consumer, bool bOn);

	// Один шаг времени. В игре его делает Tick, в тесте — сам тест.
	void Advance(float DeltaSeconds);

	// Чтение
	bool IsBreakerTripped() const { return bTripped; }
	// Для колбы заряда (задачи 37 и 43): как меняется заряд на последнем шаге, в секунду — с расшифровкой и барабаном
	// лебёдки, которые тратят заряд в своих системах; плюс — растёт.
	float GetChargeRate() const { return ChargeRate; }

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override { Advance(DeltaTime); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPowerSystem, STATGROUP_Tickables); }

private:
	float GetChargePerSecond(EConsumer Consumer) const;  // расход потребителя из баланса

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	FBalanceData Balance;
	bool bTripped = false;  // щиток отключён по нулю заряда и ждёт, пока генератор накопит

	// Заряд на прошлом шаге: разница за шаг — то, как он меняется сейчас.
	float ChargeRate = 0;
	float LastCharge = 0;
	int32 LastWatchStarts = 0;
};
