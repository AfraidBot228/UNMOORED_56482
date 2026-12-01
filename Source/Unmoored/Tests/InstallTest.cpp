#include "Misc/AutomationTest.h"
#include "Repair/RepairSystem.h"
#include "Ship/ShipState.h"
#include "Upgrades/UpgradeSystem.h"

#if WITH_DEV_AUTOMATION_TESTS

// Установка детали: поднятая деталь работает, только когда установлена; установить можно только поднятую, один раз.
// Проваленная вахта откатывает и находки, и установки, сделанные за неё.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInstallTest, "Unmoored.Upgrades.Install", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FInstallTest::RunTest(const FString& Parameters)
{
	UShipState* Ship = NewObject<UShipState>();
	Ship->StartWatch(50, { EConsumer::Engine }, {});
	UUpgradeSystem* Upgrades = NewObject<UUpgradeSystem>();
	Upgrades->Setup(Ship, {}, {});
	URepairSystem* Repair = NewObject<URepairSystem>();
	Repair->Setup(Ship, FBalanceData());
	const EConsumer Engine = EConsumer::Engine;
	const auto PartsOfNewBreakdown = [Ship, Repair, Engine]()
	{
		Ship->Repair(Engine);
		Repair->Advance(0.1f);
		Ship->Break(Engine);
		Repair->Advance(0.1f);
		Repair->OpenDoor(Engine);
		return Repair->GetPartCount(Engine);
	};

	// 1. Не поднятую деталь не установить.
	Upgrades->Install(FindIds::Toolkit);
	TestFalse(TEXT("A part that was not lifted cannot be installed"), Ship->IsInstalled(FindIds::Toolkit));

	// 2. Поднятая, но не установленная деталь не работает: предохранителей и проводов в щитке три.
	Ship->AddFind({ TEXT("toolkit"), FindIds::Toolkit });
	TestTrue(TEXT("The part is on board"), Ship->HasFind(FindIds::Toolkit));
	TestEqual(TEXT("A lifted part does nothing until installed"), PartsOfNewBreakdown(), URepairSystem::PartCount);

	// 3. Установлена — работает, и повторное нажатие ничего не меняет.
	Upgrades->Install(FindIds::Toolkit);
	Upgrades->Install(FindIds::Toolkit);
	TestTrue(TEXT("The lifted part is installed"), Ship->IsInstalled(FindIds::Toolkit));
	TestEqual(TEXT("The installed toolkit leaves two parts"), PartsOfNewBreakdown(), 2);

	// 4. Провал вахты: деталь, поднятая и установленная за неё, пропадает; установленная раньше — остаётся.
	Ship->StartWatch(50, {}, {});
	Ship->AddFind({ TEXT("felt"), FindIds::Felt });
	Upgrades->Install(FindIds::Felt);
	TestTrue(TEXT("The new part is installed"), Ship->IsInstalled(FindIds::Felt));
	Ship->RollbackWatch();
	TestFalse(TEXT("A failed watch takes back its find"), Ship->HasFind(FindIds::Felt));
	TestFalse(TEXT("A failed watch takes back its installation"), Ship->IsInstalled(FindIds::Felt));
	TestTrue(TEXT("A part installed in an earlier watch stays"), Ship->IsInstalled(FindIds::Toolkit));
	return true;
}

#endif
