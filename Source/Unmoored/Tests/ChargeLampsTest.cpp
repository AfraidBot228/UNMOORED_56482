#include "Data/GameData.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Instruments/ChargeGauge.h"
#include "Misc/AutomationTest.h"
#include "Power/PowerSystem.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

// Лампы расхода на колбе заряда (задача 43) на настоящем balance.json: заряд растёт или полон — ни одной, ход — синяя,
// расшифровка и лебёдка рукой — синяя и жёлтая, лебёдка на пределе и всё сразу — все три. Расход у самого порога лампу
// не гасит и не зажигает раз за разом: мигать ей нечем (12+).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChargeLampsTest, "Unmoored.Power.Lamps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FChargeLampsTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FBalanceData& Balance = Data->GetBalance();
	const TArray<float>& From = Balance.DrainLamps;
	const float Hand = 2.f / 3;  // лебёдка рукой человека — две трети предела ручки, как в тесте баланса

	// Свет горит всегда, как в игре. Decode и Winch — доли расхода расшифровки и барабана, их тратят свои системы.
	// Сколько ламп горит после 3 секунд такого расхода, если до него не горело ни одной.
	const auto Lamps = [&](float StartCharge, TArray<EConsumer> Powered, bool bUnderway, float Decode, float Winch)
	{
		UShipState* Ship = NewObject<UShipState>();
		UPowerSystem* Power = NewObject<UPowerSystem>();
		Power->Setup(Ship, Balance);
		Powered.Add(EConsumer::Light);
		Ship->StartWatch(StartCharge, Powered, {});
		Ship->SetUnderway(bUnderway);
		const float Step = 0.05f;
		for (int32 Index = 0; Index < 60; ++Index)
		{
			Ship->SpendCharge(EConsumer::Radio, Decode * Balance.DecodeChargePerSecond * Step);
			Ship->SpendCharge(EConsumer::Winch, Winch * Balance.WinchChargePerSecond * Step);
			Power->Advance(Step);
		}
		return CountDrainLamps(-Power->GetChargeRate(), 0, From);
	};

	TestEqual(TEXT("Idle: the charge grows, no lamp"), Lamps(50, {}, false, 0, 0), 0);
	TestEqual(TEXT("A full battery stays full, no lamp"), Lamps(Balance.ChargeMax, {}, false, 0, 0), 0);
	TestEqual(TEXT("A forgotten radio and an idle engine still let the charge grow, no lamp"), Lamps(50, { EConsumer::Radio, EConsumer::Engine }, false, 0, 0), 0);
	TestEqual(TEXT("Under way: low drain, the blue lamp"), Lamps(50, { EConsumer::Engine }, true, 0, 0), 1);
	TestEqual(TEXT("Decoding: medium drain, blue and yellow"), Lamps(50, { EConsumer::Radio }, false, 1, 0), 2);
	TestEqual(TEXT("The winch by hand: medium drain, blue and yellow"), Lamps(50, { EConsumer::Winch }, false, 0, Hand), 2);
	TestEqual(TEXT("The winch at its limit: high drain, all three"), Lamps(50, { EConsumer::Winch }, false, 0, 1), 3);
	TestEqual(TEXT("Decoding under way: high drain, all three"), Lamps(50, { EConsumer::Radio, EConsumer::Engine }, true, 1, 0), 3);
	TestEqual(TEXT("Everything at once: all three"), Lamps(50, { EConsumer::Radio, EConsumer::Engine, EConsumer::Winch }, true, 1, 1), 3);
	TestEqual(TEXT("The spare charge above full is spent by the light alone: the blue lamp"), Lamps(Balance.ChargeMax + Balance.BatteryNightCharge, {}, false, 0, 0), 1);

	// Лампы горят вместе, по порядку, и не больше трёх.
	TestEqual(TEXT("Three lamps"), From.Num(), 3);
	for (int32 Index = 0; Index < From.Num(); ++Index)
	{
		TestEqual(TEXT("A lamp lights from its threshold"), CountDrainLamps(From[Index], 0, From), Index + 1);
		TestEqual(TEXT("Just below its threshold a dark lamp stays dark"), CountDrainLamps(From[Index] * 0.95f, Index, From), Index);
		TestEqual(TEXT("Just below its threshold a lit lamp stays lit"), CountDrainLamps(From[Index] * 0.95f, Index + 1, From), Index + 1);
		TestEqual(TEXT("Well below its threshold a lit lamp goes out"), CountDrainLamps(From[Index] * 0.5f, Index + 1, From), Index);
	}
	TestEqual(TEXT("A growing charge puts out all lamps"), CountDrainLamps(-0.5f, 3, From), 0);
	TestEqual(TEXT("A huge drain lights no more than three"), CountDrainLamps(100, 0, From), 3);

	// Ровный расход после большего не держит лишних ламп (задача 45: расходы выше, пороги выше): кончилась расшифровка на
	// ходу — снова одна синяя, лебёдку с предела повели рукой — снова две.
	const float Underway = Balance.LightChargePerSecond + Balance.EngineChargePerSecond - Balance.GeneratorChargePerSecond;
	const float Winding = Balance.LightChargePerSecond + Balance.WinchChargePerSecond * Hand - Balance.GeneratorChargePerSecond;
	TestEqual(TEXT("Under way after decoding under way: the blue lamp again"), CountDrainLamps(Underway, 3, From), 1);
	TestEqual(TEXT("The winch by hand after its limit: blue and yellow again"), CountDrainLamps(Winding, 3, From), 2);
	return true;
}

#endif
