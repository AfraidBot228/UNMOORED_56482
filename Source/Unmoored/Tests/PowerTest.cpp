#include "Misc/AutomationTest.h"
#include "Power/PowerSystem.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

// Генератор и потребители: заряд копится до потолка, запитанный потребитель его тратит и расход пишется на него
// (двигатель на ходу — полный расход, у пристани — холостой),
// на нуле щиток отключает всех и не включается, пока генератор не накопит запас.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPowerTest, "Unmoored.Power.Generator", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPowerTest::RunTest(const FString& Parameters)
{
	// Числа теста свои, а не из balance.json: проверяются правила, а не баланс.
	FBalanceData Balance;
	Balance.ChargeMax = 20;
	Balance.GeneratorChargePerSecond = 1;
	Balance.LightChargePerSecond = 0.5f;
	Balance.EngineChargePerSecond = 3;
	Balance.EngineIdleChargePerSecond = 0.25f;
	Balance.BreakerResetCharge = 5;

	UShipState* Ship = NewObject<UShipState>();
	UPowerSystem* Power = NewObject<UPowerSystem>();
	Power->Setup(Ship, Balance);
	Ship->StartWatch(10, {}, {});

	const float Step = 0.1f;
	const float Tolerance = 0.05f;
	const auto Run = [Power, Step](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			Power->Advance(Step);
		}
	};

	// Ничего не запитано: генератор копит 1 в секунду и останавливается на потолке.
	Run(4);
	TestEqual(TEXT("The generator charges the battery"), Ship->GetCharge(), 14.f, Tolerance);
	Run(20);
	TestEqual(TEXT("The charge stops at the maximum"), Ship->GetCharge(), 20.f, Tolerance);

	// Свет тратит меньше, чем даёт генератор: заряд остаётся полным, расход записан на свет.
	Power->SetPowered(EConsumer::Light, true);
	Run(4);
	TestEqual(TEXT("A light consumer does not drain the battery"), Ship->GetCharge(), 20.f, Tolerance);
	TestEqual(TEXT("Spent charge is booked on the consumer"), Ship->GetSpent(EConsumer::Light), 2.f, Tolerance);

	// Двигатель заведён, а судно стоит: холостой ход тянет мало, со светом это меньше генератора — заряд полон,
	// расход записан на двигатель. Допуск шире: на полной батарее шаг генератора некуда отдать.
	Power->SetPowered(EConsumer::Engine, true);
	Run(4);
	TestEqual(TEXT("An idle engine does not drain the battery"), Ship->GetCharge(), 20.f, Tolerance * 2);
	TestEqual(TEXT("The idle engine draws its idle rate"), Ship->GetSpent(EConsumer::Engine), 1.f, Tolerance);
	TestEqual(TEXT("The instruments see that a full battery stays full"), Power->GetChargeRate(), 0.f, Tolerance);

	// На ходу свет и двигатель вместе тратят 3,5 при доходе 1: за 4 секунды уходит 10.
	// Допуск шире: на первом шаге батарея полна, и генератору некуда отдать свою долю.
	Ship->SetUnderway(true);
	Run(4);
	TestEqual(TEXT("Consumers together outrun the generator"), Ship->GetCharge(), 10.f, Tolerance * 4);
	TestEqual(TEXT("The instruments see the charge falling"), Power->GetChargeRate(), -2.5f, Tolerance);

	// Ещё 4 секунды — заряд на нуле: щиток отключает всех.
	Run(4.5f);
	TestTrue(TEXT("At zero charge the breaker trips"), Power->IsBreakerTripped());
	TestFalse(TEXT("The tripped breaker switches the engine off"), Ship->IsPowered(EConsumer::Engine));
	TestFalse(TEXT("The tripped breaker switches the light off"), Ship->IsPowered(EConsumer::Light));

	// Пока запас не накоплен, тумблер не включается: щёлкать им бесполезно.
	Power->SetPowered(EConsumer::Engine, true);
	TestFalse(TEXT("A consumer cannot be switched on while the breaker is tripped"), Ship->IsPowered(EConsumer::Engine));

	// Генератор накопил запас — щиток снова работает.
	Run(5.5f);
	TestFalse(TEXT("The breaker resets when the charge is back"), Power->IsBreakerTripped());
	Power->SetPowered(EConsumer::Engine, true);
	TestTrue(TEXT("After the reset the consumer switches on"), Ship->IsPowered(EConsumer::Engine));

	// Запасная батарея: заряд сверх полного генератор не срезает и не пополняет — его тратят потребители.
	Ship->StartWatch(Balance.ChargeMax, {}, {});
	Ship->AddCharge(5, Balance.ChargeMax + 5);
	Run(2);
	TestEqual(TEXT("The generator does not cut the spare charge"), Ship->GetCharge(), 25.f, Tolerance);
	Power->SetPowered(EConsumer::Light, true);
	Run(4);
	TestEqual(TEXT("Above the full charge the generator does not top it up"), Ship->GetCharge(), 23.f, Tolerance);

	return true;
}

#endif
