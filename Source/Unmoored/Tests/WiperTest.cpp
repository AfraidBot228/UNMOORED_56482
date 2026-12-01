#include "Misc/AutomationTest.h"
#include "Upgrades/UpgradeSystem.h"

#if WITH_DEV_AUTOMATION_TESTS

// Очиститель: один проход щёток длится CooldownSeconds, нажатия во время прохода ничего не дают.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWiperTest, "Unmoored.Upgrades.Wiper", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWiperTest::RunTest(const FString& Parameters)
{
	const float Tolerance = 0.05f;
	FUpgradeData Wiper;
	Wiper.Id = UpgradeIds::Wiper;
	Wiper.CooldownSeconds = 4;

	// 1. Без записи в upgrades.json очистителя нет: щётки стоят.
	UUpgradeSystem* Missing = NewObject<UUpgradeSystem>();
	Missing->Setup(nullptr, {}, {});
	Missing->UseWiper();
	TestFalse(TEXT("Without data the wiper does not work"), Missing->CanUseWiper());
	TestEqual(TEXT("Without data the blades stay parked"), Missing->GetWipeShare(), 1.f, Tolerance);

	// 2. Проход: повторное нажатие посреди прохода его не сбрасывает.
	UUpgradeSystem* Upgrades = NewObject<UUpgradeSystem>();
	Upgrades->Setup(nullptr, {}, { Wiper });
	TestTrue(TEXT("The wiper can be used from the start"), Upgrades->CanUseWiper());
	Upgrades->UseWiper();
	TestEqual(TEXT("A wipe starts from the parked blades"), Upgrades->GetWipeShare(), 0.f, Tolerance);
	TestFalse(TEXT("No new wipe while the blades move"), Upgrades->CanUseWiper());
	Upgrades->Advance(2);
	Upgrades->UseWiper();
	TestEqual(TEXT("Pressing during the wipe does not restart it"), Upgrades->GetWipeShare(), 0.5f, Tolerance);

	// 3. Проход закончился: щётки стоят, можно снова.
	Upgrades->Advance(2.5f);
	TestEqual(TEXT("The blades are parked after the wipe"), Upgrades->GetWipeShare(), 1.f, Tolerance);
	TestTrue(TEXT("The wiper can be used again"), Upgrades->CanUseWiper());

	return true;
}

#endif
