#include "Misc/AutomationTest.h"
#include "Repair/RepairSystem.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

// Починка в щитке под столом: сломанный прибор не работает и не тратит заряд; дверца, одна из двух неисправностей
// (сгоревший предохранитель или оборванный провод), рубильник. Ошибка — искра и блокировка, быстрые щелчки не помогают;
// рубильник отпущен раньше времени — тянуть заново. С ящиком инструментов предохранителей и проводов меньше.
// Починка засчитывается в квоту вахты.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRepairTest, "Unmoored.Repair.Steps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRepairTest::RunTest(const FString& Parameters)
{
	// Числа теста свои: искра блокирует на две секунды, рубильник тянуть полторы.
	FBalanceData Balance;
	Balance.RepairLockSeconds = 2;
	Balance.RepairHoldSeconds = 1.5f;
	Balance.SparkNoise = 0.4f;
	const float Step = 0.1f;
	const auto Run = [Step](URepairSystem* System, float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			System->Advance(Step);
		}
	};

	UShipState* Ship = NewObject<UShipState>();
	Ship->StartWatch(50, { EConsumer::Engine, EConsumer::Radio }, {});
	URepairSystem* Repair = NewObject<URepairSystem>();
	Repair->Setup(Ship, Balance);
	int32 Sparks = 0;
	Repair->OnSpark.AddLambda([&Sparks]() { ++Sparks; });

	// 1. Цел — чинить нечего. Сломан — не работает, хоть и запитан; дверца щитка закрыта.
	const EConsumer Engine = EConsumer::Engine;
	TestTrue(TEXT("A whole engine needs no repair"), Repair->GetStep(Engine) == ERepairStep::Fine);
	Ship->Break(Engine);
	TestTrue(TEXT("A broken engine is still powered"), Ship->IsPowered(Engine));
	TestFalse(TEXT("A broken engine does not work"), Ship->IsWorking(Engine));
	TestTrue(TEXT("The repair starts with a closed door"), Repair->GetStep(Engine) == ERepairStep::Closed);
	Repair->PullFuse(Engine, 0);
	Repair->SetHolding(Engine, true);
	Run(Repair, 2);
	Repair->SetHolding(Engine, false);
	TestTrue(TEXT("Nothing inside works through a closed door"), Repair->GetStep(Engine) == ERepairStep::Closed && Ship->IsBroken(Engine));

	// 2. Дверца открыта: у двигателя первой починкой сгорел предохранитель — из трёх.
	Repair->OpenDoor(Engine);
	TestTrue(TEXT("The engine's first fault is a fuse"), Repair->GetStep(Engine) == ERepairStep::Fuse && Repair->GetFault(Engine) == ERepairFault::Fuse);
	TestEqual(TEXT("Three fuses in the block"), Repair->GetPartCount(Engine), 3);
	const int32 Bad = Repair->GetBadPart(Engine);
	TestTrue(TEXT("The blown fuse is one of them"), Bad >= 0 && Bad < 3);

	// 3. Рубильник до замены не встаёт. Вынул целый предохранитель — искра и блокировка; щелчки в блокировке ничего не дают.
	Repair->SetHolding(Engine, true);
	Run(Repair, 2);
	Repair->SetHolding(Engine, false);
	TestTrue(TEXT("The lever does nothing before the fault is fixed"), Repair->GetStep(Engine) == ERepairStep::Fuse && Ship->IsBroken(Engine));
	Repair->PullFuse(Engine, (Bad + 1) % 3);
	TestTrue(TEXT("Pulling a whole fuse locks the cabinet"), Repair->GetStep(Engine) == ERepairStep::Locked);
	TestEqual(TEXT("A wrong fuse sparks once"), Sparks, 1);
	TestTrue(TEXT("The spark is heard"), FMath::IsNearlyEqual(Ship->TakeNoise(), 0.4f));
	Repair->PullFuse(Engine, Bad);
	TestTrue(TEXT("Clicks during the lock do nothing"), Repair->GetStep(Engine) == ERepairStep::Locked);
	TestTrue(TEXT("The lock remembers the fuse step"), Repair->GetFixStep(Engine) == ERepairStep::Fuse);
	Run(Repair, 2.1f);
	TestTrue(TEXT("After the lock the same step is back"), Repair->GetStep(Engine) == ERepairStep::Fuse);

	// 4. Вынул сгоревший, вставил запасной — рубильник. Отпустил раньше времени — тянуть заново; дотянул — починено.
	Repair->InsertSpare(Engine);
	TestTrue(TEXT("The spare does not go into an occupied socket"), Repair->GetStep(Engine) == ERepairStep::Fuse);
	Repair->PullFuse(Engine, Bad);
	TestTrue(TEXT("The blown fuse is out, the socket waits for a spare"), Repair->GetStep(Engine) == ERepairStep::Spare);
	Repair->InsertSpare(Engine);
	TestTrue(TEXT("The new fuse leads to the lever"), Repair->GetStep(Engine) == ERepairStep::Lever);
	Repair->SetHolding(Engine, true);
	Run(Repair, 1);
	TestTrue(TEXT("The lever rises while held"), Repair->GetLeverShare(Engine) > 0.5f);
	Repair->SetHolding(Engine, false);
	Repair->SetHolding(Engine, true);
	Run(Repair, 1);
	TestTrue(TEXT("Releasing the lever early restarts it"), Ship->IsBroken(Engine));
	Run(Repair, 0.6f);
	TestFalse(TEXT("Holding the lever long enough repairs the engine"), Ship->IsBroken(Engine));
	TestTrue(TEXT("The repaired engine works"), Ship->IsWorking(Engine));
	TestEqual(TEXT("The lever closes with a spark"), Sparks, 2);
	TestEqual(TEXT("The repair counts for the quota"), Ship->GetRepairsDone(), 1);
	TestTrue(TEXT("The cabinet is back to normal"), Repair->GetStep(Engine) == ERepairStep::Fine);

	// 5. Свет после одной починки: оборван провод. Не та клемма — искра; тот же цвет — рубильник.
	const EConsumer Light = EConsumer::Light;
	Ship->Break(Light);
	Repair->OpenDoor(Light);
	TestTrue(TEXT("The light's fault is a torn wire"), Repair->GetStep(Light) == ERepairStep::Wire && Repair->GetFault(Light) == ERepairFault::Wire);
	const int32 Wire = Repair->GetBadPart(Light);
	Repair->ConnectWire(Light, (Wire + 2) % 3);
	TestTrue(TEXT("A terminal of another colour sparks"), Repair->GetStep(Light) == ERepairStep::Locked && Sparks == 3);
	Run(Repair, 2.1f);
	Repair->ConnectWire(Light, Wire);
	TestTrue(TEXT("The terminal of the same colour leads to the lever"), Repair->GetStep(Light) == ERepairStep::Lever);

	// 6. С установленным ящиком инструментов предохранителей и проводов по два, а следующая поломка начинается с закрытой дверцы.
	Ship->AddFind({ TEXT("toolkit"), FindIds::Toolkit });
	Ship->Install(FindIds::Toolkit);
	Ship->Break(Engine);
	Repair->Advance(Step);
	TestTrue(TEXT("A new breakdown starts with a closed door"), Repair->GetStep(Engine) == ERepairStep::Closed);
	Repair->OpenDoor(Engine);
	TestEqual(TEXT("With the toolkit there are two parts"), Repair->GetPartCount(Engine), 2);
	TestTrue(TEXT("The bad part is one of the two"), Repair->GetBadPart(Engine) < 2);
	return true;
}

#endif
