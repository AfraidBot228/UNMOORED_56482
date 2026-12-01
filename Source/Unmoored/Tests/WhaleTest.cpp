#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"

#if WITH_DEV_AUTOMATION_TESTS

// Последняя ночь: кит идёт следом. Стоишь — нагоняет, догнал — провал; поломка посреди вахты — по расписанию;
// ночь кончается, как только выполнена квота, хотя монстр ещё придёт. Мини-игра кракена:
// хватка — двигатель глохнет, заводить только в ослабление (не вовремя — ключ замкнут), рывков хватает — вырвалось.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWhaleTest, "Unmoored.Watch.Whale", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWhaleTest::RunTest(const FString& Parameters)
{
	// Числа теста свои: путь 50 единиц — 5 секунд хода; кит в 10 единицах, идёт по 0,5 в секунду.
	FBalanceData Balance;
	Balance.ChargeMax = 100;
	Balance.GeneratorChargePerSecond = 1;
	Balance.EngineChargePerSecond = 0.5f;
	Balance.BreakerResetCharge = 5;
	Balance.ScaleMin = 0;
	Balance.ScaleMax = 100;
	Balance.HearRange = 10;
	Balance.GreenZoneHalfWidth = 2;
	Balance.BreakTolerance = 4;
	Balance.BearingShare = 0.25f;
	Balance.WakeCharsPerSecond = 10;
	Balance.EngineSpeed = 10;
	Balance.WinchDepth = 10;
	Balance.CrankMetresPerTurn = 5;
	Balance.CrankDegreesPerSecond = 360;
	Balance.CrankLagDegrees = 90;
	Balance.CourseDialDegreesPerSecond = 120;
	Balance.CourseDialLagDegrees = 45;
	Balance.CourseCatchDegrees = 5;
	Balance.RepairLockSeconds = 1;
	Balance.RepairHoldSeconds = 1;
	Balance.AirSeconds = 10;
	Balance.AirRecoverSeconds = 2;
	Balance.MonsterLeaveSeconds = 1;

	FRouteData Away;
	Away.Id = TEXT("away");
	Away.PathLength = 50;
	FWatchData Night;
	Night.Title = TEXT("LAST");
	Night.Night = true;
	Night.DurationSeconds = 100;
	Night.ChargeStart = 100;
	Night.PoweredAtStart = { EConsumer::Light };
	Night.Quota.Courses = 1;
	Night.Routes = { Away };
	Night.Breaks = { { 1, EConsumer::Engine } };
	Night.Whale.Enabled = true;
	Night.Whale.StartDistance = 10;
	Night.Whale.Speed = 0.5f;
	Night.Monster.Visits = 2;            // монстр придёт нескоро: ночь не будет его ждать
	Night.Monster.FirstVisitSeconds = 90;
	Night.Monster.ListenSeconds = 5;
	Night.Monster.Hearing = 1;
	Night.Monster.Yaws = { 0 };
	const float Tolerance = 0.2f;

	// 1. Поломка по расписанию: через секунду после побудки ломается двигатель.
	FWatchTestRig Idle(Balance, { Night }, {});
	Idle.Run(0.5f);
	TestFalse(TEXT("The engine is whole at first"), Idle.Ship->IsBroken(EConsumer::Engine));
	Idle.Run(1.2f);
	TestTrue(TEXT("The scheduled breakdown comes"), Idle.Ship->IsBroken(EConsumer::Engine));

	// 2. Судно стоит — кит нагоняет по 0,5 в секунду; догнал — ночь проиграна.
	TestTrue(TEXT("The whale gains on a standing ship"), Idle.Director->GetWhaleGap() < 10);
	Idle.Run(20);
	TestTrue(TEXT("The whale catches a standing ship"), Idle.Director->IsWhaleCaught());
	TestTrue(TEXT("A caught ship fails the night"), Idle.Director->GetEndReason() == EWatchEnd::Failed);

	// 3. Автопилот чинит двигатель, идёт по курсу и уходит от кита. Ночь кончается по квоте, монстра не ждёт.
	FWatchTestRig Run(Balance, { Night }, {});
	Run.PlayWatch();
	TestTrue(TEXT("The ship gets away"), Run.Director->GetEndReason() == EWatchEnd::Done);
	TestTrue(TEXT("Running away widens the gap"), Run.Director->GetWhaleGap() > 10);
	TestFalse(TEXT("The night did not wait for the monster"), Run.Ship->IsMonsterGone());
	TestEqual(TEXT("The engine was repaired on the way"), Run.Ship->GetRepairsDone(), 1);
	TestTrue(TEXT("The time is not out"), Run.Director->GetTimeLeft() > 50);

	// 4. Удары по расписанию: ближайший — какой и когда.
	Balance.GripSqueezeSeconds = { 1.f, 1.5f };
	Balance.GripSlackSeconds = 0.5f;
	Balance.GripPulls = 2;
	Balance.GripLockSeconds = 0.5f;
	FWatchData Attacks = Night;
	Attacks.Breaks = {};
	Attacks.Grips = { 1 };
	FWatchTestRig Grip(Balance, { Attacks }, {});
	EKrakenStrike Kind = EKrakenStrike::Hull;
	Grip.Run(0.5f);  // побудка без текста кончается на первом шаге
	TestEqual(TEXT("The next strike comes on time"), Grip.Director->GetNextStrikeIn(&Kind), 0.6f, Tolerance);
	TestTrue(TEXT("The first strike is the grip"), Kind == EKrakenStrike::Grip);

	// 5. Хватка: судно шло — двигатель глох, судно стоит, кит нагоняет.
	Grip.Power->SetPowered(EConsumer::Engine, true);
	Grip.Director->ChooseCourse(TEXT("away"));
	Grip.Run(0.2f);
	TestTrue(TEXT("The ship moves before the grip"), Grip.Director->IsMoving());
	Grip.Run(0.5f);
	TestTrue(TEXT("The kraken grips the ship"), Grip.Director->IsGripped());
	TestFalse(TEXT("The grip stalls the engine"), Grip.Ship->IsPowered(EConsumer::Engine));
	const float GapGripped = Grip.Director->GetWhaleGap();
	Grip.Power->SetPowered(EConsumer::Engine, true);  // заводят, пока хватка сжата
	Grip.Run(0.1f);
	TestFalse(TEXT("A start while it squeezes does not catch"), Grip.Ship->IsPowered(EConsumer::Engine));
	TestTrue(TEXT("The key is locked after a wrong start"), Grip.Director->IsStarterLocked());
	TestEqual(TEXT("The wrong start is counted"), Grip.Director->GetGripFails(), 1);
	TestFalse(TEXT("A gripped ship does not move"), Grip.Director->IsMoving());
	TestTrue(TEXT("The whale gains on a gripped ship"), Grip.Director->GetWhaleGap() < GapGripped);
	// Ослабление: заводят — рывок; новое сжатие снова глушит двигатель.
	Grip.Run(0.9f);
	TestTrue(TEXT("The grip slackens after the squeeze"), Grip.Director->IsGripSlack());
	TestFalse(TEXT("The key answers again after the lock"), Grip.Director->IsStarterLocked());
	Grip.Power->SetPowered(EConsumer::Engine, true);
	Grip.Run(0.1f);
	TestEqual(TEXT("A start in the slack pulls the ship"), Grip.Director->GetGripPulls(), 1);
	TestTrue(TEXT("One pull is not enough"), Grip.Director->IsGripped());
	Grip.Run(0.5f);
	TestFalse(TEXT("The next squeeze stalls the engine again"), Grip.Ship->IsPowered(EConsumer::Engine));
	Grip.Run(1.5f);
	TestTrue(TEXT("The second squeeze is longer, then it slackens"), Grip.Director->IsGripSlack());
	Grip.Power->SetPowered(EConsumer::Engine, true);
	Grip.Run(0.1f);
	TestFalse(TEXT("Enough pulls break the ship free"), Grip.Director->IsGripped());
	TestTrue(TEXT("A free ship moves on"), Grip.Director->IsMoving());

	// 6. Автопилот проходит ночь с ударами: вырывается из хватки ключом.
	Attacks.Routes[0].PathLength = 200;  // путь дольше ударов
	FWatchTestRig Pilot(Balance, { Attacks }, {});
	Pilot.PlayWatch();
	TestTrue(TEXT("The pilot gets through the kraken's attacks"), Pilot.Director->GetEndReason() == EWatchEnd::Done);
	TestEqual(TEXT("The pilot never started the engine in a squeeze"), Pilot.Director->GetGripFails(), 0);
	return true;
}

#endif
