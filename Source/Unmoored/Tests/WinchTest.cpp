#include "Misc/AutomationTest.h"
#include "Ship/ShipState.h"
#include "Watch/WatchDirector.h"

#if WITH_DEV_AUTOMATION_TESTS

// Подъём лебёдкой: ручкой канат до дна, рычагом захват, ручкой наверх, рычагом находка на борт — стрела несёт её к воронке,
// и пока несёт, ручка стоит. Пустой захват там, где ничего нет, и это же — действие записки. Ручка идёт за курсором сразу,
// барабан — не быстрее предела: от быстрых кругов храповик проскальзывает и шумит, а канат быстрее не идёт. Без тока
// ручка стоит, пока канат за бортом, курс не выбрать. Барабан крутится — тратит заряд и шумит, рычаг тоже шумит.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWinchTest, "Unmoored.Watch.Winch", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWinchTest::RunTest(const FString& Parameters)
{
	// Числа теста свои: до дна 10 м, 5 м за оборот, не быстрее оборота в секунду — до дна две секунды.
	FBalanceData Balance;
	Balance.ChargeMax = 100;
	Balance.WinchChargePerSecond = 1;
	Balance.WakeCharsPerSecond = 10;
	Balance.EngineSpeed = 10;
	Balance.WinchDepth = 10;
	Balance.CrankMetresPerTurn = 5;
	Balance.CrankDegreesPerSecond = 360;
	Balance.CrankLagDegrees = 90;
	Balance.CourseDialDegreesPerSecond = 120;
	Balance.CourseDialLagDegrees = 45;
	Balance.CourseCatchDegrees = 5;
	Balance.CrankNoisePerSecond = 0.3f;
	Balance.WinchLeverNoise = 0.2f;
	Balance.CrankSlipNoisePerTurn = 0.2f;
	Balance.WinchUnloadSeconds = 2;

	// Судно стоит у баржи с войлоком; вторая точка — для курса.
	FWatchData Day;
	Day.Title = TEXT("DAY");
	Day.DurationSeconds = 600;
	Day.ChargeStart = 50;
	Day.PoweredAtStart = { EConsumer::Winch };
	Day.Quota.Lifts = 1;
	FRouteData Barge;
	Barge.Id = TEXT("barge");
	Barge.FindText = TEXT("felt");
	Barge.FindId = TEXT("felt");
	FRouteData Wreck;
	Wreck.Id = TEXT("wreck");
	Wreck.PathLength = 50;
	Day.Routes = { Barge, Wreck };

	UShipState* Ship = NewObject<UShipState>();
	UWatchDirector* Director = NewObject<UWatchDirector>();
	Director->Setup(Ship, Balance, { Day });
	Director->StartWatch(0);
	const float Step = 0.1f;
	const auto Crank = [Director, Step](float DegreesPerStep, int32 Steps)
	{
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			Director->TurnCrank(DegreesPerStep);
			Director->Advance(Step);
		}
	};
	const float Tolerance = 0.01f;
	Director->Advance(Step);  // побудки нет: сразу работа

	// 1. У находки, канат выбран: опустить ручкой. Рычаг пока не нужен, курс выбрать можно.
	TestTrue(TEXT("The work begins"), Director->GetPhase() == EWatchPhase::Work);
	TestTrue(TEXT("The ship stands at the find"), Director->CanLift());
	TestTrue(TEXT("The rope is stowed"), Director->IsWinchStowed());
	TestTrue(TEXT("Next: lower the rope with the crank"), Director->GetNextStep() == ENextStep::Lift);
	TestFalse(TEXT("The lever does nothing at the top with an open grab"), Director->CanPullWinchLever());

	// 2. Медленные круги — канат идёт ровно на столько, на сколько повернули: полоборота — 2,5 м.
	Crank(18, 10);
	TestEqual(TEXT("Half a turn pays out half a turn of rope"), Director->GetRopeShare(), 0.25f, Tolerance);
	TestFalse(TEXT("A course cannot be chosen with the rope over the side"), Director->CanChooseCourse(TEXT("wreck")));
	TestEqual(TEXT("Slow circles do not slip the ratchet"), Director->GetCrankSlip(), 0.f, Tolerance);
	TestTrue(TEXT("Next: keep lowering"), Director->GetNextStep() == ENextStep::Lifting);

	// 3. Быстрые круги — десять оборотов в секунду — дают не больше оборота в секунду. Курсор, ушедший вперёд,
	// ручка догоняет не больше чем на CrankLagDegrees: лишние круги пропадают.
	Crank(-180, 10);  // назад к блоку
	TestEqual(TEXT("The rope is back at the top"), Director->GetRopeShare(), 0.f, Tolerance);
	Ship->TakeNoise();
	const float AngleBefore = Director->GetCrankAngle();
	const float SlipBefore = Director->GetCrankSlip();
	Crank(360, 5);
	TestEqual(TEXT("Fast circles give one turn a second, no more"), Director->GetRopeShare(), 0.25f, Tolerance);
	TestEqual(TEXT("The drum runs at its top speed"), Director->GetCrankSpeedShare(), 1.f, Tolerance);
	TestEqual(TEXT("The crank itself follows the cursor at once"), Director->GetCrankAngle() - AngleBefore, 5 * 360.f, Tolerance);
	const float Slipped = Director->GetCrankSlip() - SlipBefore;
	TestTrue(TEXT("The ratchet slips under fast circles"), Slipped > 3 * 360.f);
	TestEqual(TEXT("The slipping ratchet is heard on top of the drum"), Ship->TakeNoise(),
		Balance.CrankNoisePerSecond * 0.5f + Balance.CrankSlipNoisePerTurn * Slipped / 360, Tolerance);
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Director->Advance(Step);  // курсор встал: ручка доворачивает отставание и останавливается
	}
	// После последнего шага курсор впереди на отставание без одного шага ручки: 90 − 36 градусов.
	TestEqual(TEXT("The crank coasts only the lag behind the cursor"), Director->GetRopeShare(), 0.25f + (90.f - 36.f) / 360 * 5 / 10, Tolerance);
	TestEqual(TEXT("Then it stands"), Director->GetCrankSpeedShare(), 0.f, Tolerance);

	// 4. До дна. Барабан тратил заряд и шумел, у находки записка ничего не замечает. На дне — рычаг.
	Ship->TakeNoise();
	const float SpentBefore = Ship->GetSpent(EConsumer::Winch);
	Crank(360, 30);
	TestEqual(TEXT("The rope reaches the bottom and stops there"), Director->GetRopeShare(), 1.f, Tolerance);
	TestTrue(TEXT("The turning drum spends charge"), Ship->GetSpent(EConsumer::Winch) > SpentBefore);
	TestTrue(TEXT("The turning drum is heard"), Ship->TakeNoise() > 0);
	TestTrue(TEXT("Lowering to a find is not the note action"), Ship->TakeActions().IsEmpty());
	TestTrue(TEXT("Next: the grab lever"), Director->GetNextStep() == ENextStep::Grab);

	// 5. Захват берёт находку; рычаг слышен. Поднять ручкой против часовой, наверху — рычагом на борт.
	Director->PullWinchLever();
	TestTrue(TEXT("The grab holds the find"), Director->GetHook() == EWinchHook::Find);
	TestTrue(TEXT("The lever is heard"), Ship->TakeNoise() >= Balance.WinchLeverNoise);
	TestTrue(TEXT("Next: raise the rope"), Director->GetNextStep() == ENextStep::Lifting);
	Crank(-360, 30);
	TestEqual(TEXT("The rope is up"), Director->GetRopeShare(), 0.f, Tolerance);
	TestTrue(TEXT("Next: hand the find aboard"), Director->GetNextStep() == ENextStep::Grab);
	TestFalse(TEXT("Not aboard before the lever"), Ship->HasFind(TEXT("felt")));
	Director->PullWinchLever();
	TestTrue(TEXT("The find is aboard"), Ship->HasFind(TEXT("felt")));
	TestEqual(TEXT("The lift is counted"), Director->GetDone(ETask::Lift), 1);
	TestTrue(TEXT("The winch is stowed again"), Director->IsWinchStowed());
	TestFalse(TEXT("Nothing is left here"), Director->CanLift());
	TestTrue(TEXT("Now a course can be chosen"), Director->CanChooseCourse(TEXT("wreck")));
	// Стрела несёт находку к воронке: ручка стоит, ввод пропадает; донесла — ручка снова идёт.
	TestTrue(TEXT("The davit carries the find to the hopper"), Director->IsUnloading());
	TestFalse(TEXT("The crank waits for the davit"), Director->CanTurnCrank());
	Crank(360, 10);
	TestEqual(TEXT("The rope stays up while the davit swings"), Director->GetRopeShare(), 0.f, Tolerance);
	TestTrue(TEXT("Halfway to the hopper"), Director->GetUnloadShare() > 0.4f && Director->GetUnloadShare() < 0.6f);
	Crank(0, 11);
	TestFalse(TEXT("The davit is back"), Director->IsUnloading());
	TestTrue(TEXT("The crank turns again"), Director->CanTurnCrank());

	// 6. Там, где ничего нет: канат до дна — действие записки; захват закрывается пустым, наверху отдавать нечего.
	Crank(360, 30);
	TestTrue(TEXT("The rope at the bottom where nothing lies is the note action"), Ship->TakeActions().Contains(EPlayerAction::EmptyLift));
	TestTrue(TEXT("Next: raise the empty rope"), Director->GetNextStep() == ENextStep::Lifting);
	Director->PullWinchLever();
	TestTrue(TEXT("An empty grab"), Director->GetHook() == EWinchHook::Empty);
	Crank(-360, 30);
	Director->PullWinchLever();
	TestEqual(TEXT("An empty grab brings nothing aboard"), Ship->GetFinds().Num(), 1);
	TestTrue(TEXT("The grab opens at the top"), Director->IsWinchStowed());

	// 7. Без тока ручка стоит, и ввод пропадает.
	Ship->SetPowered(EConsumer::Winch, false);
	TestFalse(TEXT("No crank without power"), Director->CanTurnCrank());
	Crank(360, 10);
	TestEqual(TEXT("The rope stays without power"), Director->GetRopeShare(), 0.f, Tolerance);
	Ship->SetPowered(EConsumer::Winch, true);
	Director->Advance(Step);
	TestEqual(TEXT("Input from the time without power is gone"), Director->GetRopeShare(), 0.f, Tolerance);
	return true;
}

#endif
