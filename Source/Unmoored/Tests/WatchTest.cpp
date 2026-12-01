#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	// Числа теста свои, а не из JSON: проверяются правила, а не баланс. Заряда здесь хватает на всё.
	FBalanceData MakeTestBalance()
	{
		FBalanceData Balance;
		Balance.ChargeMax = 100;
		Balance.GeneratorChargePerSecond = 1;
		Balance.LightChargePerSecond = 0.1f;
		Balance.RadioChargePerSecond = 0.1f;
		Balance.EngineChargePerSecond = 0.5f;
		Balance.WinchChargePerSecond = 0.5f;
		Balance.BreakerResetCharge = 5;
		Balance.DecodeChargePerSecond = 1;
		Balance.ScaleMin = 0;
		Balance.ScaleMax = 100;
		Balance.KnobDivisionsPerSecond = 100;
		Balance.HearRange = 10;
		Balance.GreenZoneHalfWidth = 2;
		Balance.BreakTolerance = 4;
		Balance.RollbackShare = 0.5f;
		Balance.BearingShare = 0.25f;
		Balance.WakeCharsPerSecond = 10;
		Balance.WakeHoldSeconds = 1;
		Balance.EngineSpeed = 10;
		Balance.WinchDepth = 10;
		Balance.CrankMetresPerTurn = 5;
		Balance.CrankDegreesPerSecond = 360;
		Balance.CrankLagDegrees = 90;
		Balance.CourseDialDegreesPerSecond = 120;
		Balance.CourseDialLagDegrees = 45;
		Balance.CourseCatchDegrees = 5;
		return Balance;
	}

	FRouteData MakeRoute(const TCHAR* Id, const TCHAR* SignalId, int32 Bearing, float PathLength, const TCHAR* FindText, const TCHAR* FindId = TEXT(""))
	{
		FRouteData Route;
		Route.Id = Id;
		Route.SignalId = SignalId;
		Route.Bearing = Bearing;
		Route.PathLength = PathLength;
		Route.FindText = FindText;
		Route.FindId = FindId;
		return Route;
	}
}

// День и ночь с квотой: судно начинает у точки без пути; курс объявлен утром или берётся по пеленгу сигнала;
// день кончается «Отбоем», когда квота выполнена, ночь — сама; не успел — провал, и вахта начинается заново без её находок;
// туман сбивает курс, смена курса начинает путь заново.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWatchTest, "Unmoored.Watch.Quota", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWatchTest::RunTest(const FString& Parameters)
{
	const FBalanceData Balance = MakeTestBalance();

	// Два сигнала без дрейфа; на расшифровку каждого нужно 4 секунды.
	FSignalData Clear;
	Clear.Id = TEXT("clear");
	Clear.Frequency = 30;
	Clear.Strength = 1;
	Clear.DriftPeriod = 1;
	Clear.DecodeSeconds = 4;
	Clear.Bearing = 90;
	Clear.Text = TEXT("MESSAGE");
	FSignalData Second = Clear;
	Second.Id = TEXT("second");
	Second.Frequency = 70;
	Second.Bearing = 180;

	// День по минуте: судно у баржи, курс 041 объявлен утром, третья точка — по пеленгу второго сигнала.
	// Путь 50 единиц — 5 секунд хода.
	FWatchData Day;
	Day.Title = TEXT("DAY");
	Day.DurationSeconds = 60;
	Day.ChargeStart = 50;
	Day.PoweredAtStart = { EConsumer::Light, EConsumer::Radio };
	Day.WakeText = TEXT("WAKE UP!!!");
	Day.Quota.Signals = 1;
	Day.Quota.Courses = 1;
	Day.Quota.Lifts = 1;
	Day.SignalsOnAir = { Clear.Id, Second.Id };
	Day.Routes = { MakeRoute(TEXT("barge"), TEXT(""), 0, 0, TEXT("felt"), TEXT("felt")), MakeRoute(TEXT("wreck"), TEXT(""), 41, 50, TEXT("tools")),
		MakeRoute(TEXT("buoy"), *Second.Id, 0, 50, TEXT("scarf")) };

	// Ночь: только курс; на середине пути туман. Вторая точка — для смены курса.
	FWatchData Night = Day;
	Night.Title = TEXT("NIGHT");
	Night.Night = true;
	Night.Quota = FQuotaData();
	Night.Quota.Courses = 1;
	Night.Routes = { MakeRoute(TEXT("far"), TEXT(""), 200, 50, TEXT("")), MakeRoute(TEXT("near"), TEXT(""), 90, 30, TEXT("")) };
	Night.HasFog = true;
	Night.FogAtPathShare = 0.5f;
	Night.FogDriftMultiplier = 2;

	const TArray<FWatchData> Watches = { Day, Night };
	const TArray<FSignalData> Signals = { Clear, Second };
	const float Tolerance = 0.05f;

	// 1. Побудка печатается сама, потом начинается работа.
	FWatchTestRig Rig(Balance, Watches, Signals);
	Rig.Run(0.5f);
	TestTrue(TEXT("The watch starts with the wake phase"), Rig.Director->GetPhase() == EWatchPhase::Wake);
	const FString Printed = Rig.Director->GetWakeText();
	TestTrue(TEXT("The wake text is printed letter by letter"), Printed.Len() >= 4 && Printed.Len() <= 6 && Day.WakeText.StartsWith(Printed));
	Rig.Run(2);
	TestTrue(TEXT("After the wake text the work begins"), Rig.Director->GetPhase() == EWatchPhase::Work);

	// Пока идёт приём, часы вахты стоят: время тратит только поиск волны.
	const float ClockBefore = Rig.Director->GetTimeLeft();
	Rig.Ship->SetReceiving(true);
	Rig.Director->Advance(1);
	TestEqual(TEXT("While receiving the watch clock stands"), Rig.Director->GetTimeLeft(), ClockBefore, 0.001f);
	Rig.Ship->SetReceiving(false);
	Rig.Director->Advance(1);
	TestEqual(TEXT("Searching for the wave spends time"), Rig.Director->GetTimeLeft(), ClockBefore - 1, 0.001f);

	// 2. Судно у точки без пути: поднимать можно сразу. Кнопки курса — только у точек с путём.
	TestEqual(TEXT("The ship starts at the start point"), Rig.Director->GetHere(), FString(TEXT("barge")));
	TestTrue(TEXT("The find at the start point can be lifted at once"), Rig.Director->CanLift());
	TestTrue(TEXT("The first course button is the announced course"), Rig.Director->GetCourseRoute(0) && Rig.Director->GetCourseRoute(0)->Id == TEXT("wreck"));
	TestTrue(TEXT("The second course button is the signal course"), Rig.Director->GetCourseRoute(1) && Rig.Director->GetCourseRoute(1)->Id == TEXT("buoy"));
	TestNull(TEXT("There is no third course button"), Rig.Director->GetCourseRoute(2));
	TestTrue(TEXT("The announced course is known from the morning"), Rig.Director->CanChooseCourse(TEXT("wreck")));
	TestFalse(TEXT("The signal course is unknown without its bearing"), Rig.Director->CanChooseCourse(TEXT("buoy")));
	Rig.Ship->AddMessage({ Second.Id, Second.Bearing, FString() });
	TestTrue(TEXT("The bearing makes the signal course known"), Rig.Director->CanChooseCourse(TEXT("buoy")));
	TestEqual(TEXT("The signal course is the bearing of the signal"), Rig.Director->GetCourseBearing(*Rig.Director->GetCourseRoute(1)), Second.Bearing);

	// 3. «Отбой» до выполнения квоты ничего не делает. Автопилот выполняет квоту, и день кончается «Отбоем».
	Rig.Director->Rest();
	TestTrue(TEXT("No rest before the quota is done"), Rig.Director->GetPhase() == EWatchPhase::Work);
	Rig.PlayWatch();
	TestTrue(TEXT("The day ends when the quota is done"), Rig.Director->GetEndReason() == EWatchEnd::Done);
	TestTrue(TEXT("The time is not out: the day was ended by the rest button"), Rig.Director->GetTimeLeft() > 0);
	TestEqual(TEXT("One course is done"), Rig.Director->GetDone(ETask::Course), 1);
	TestTrue(TEXT("The lifted part is kept by its id"), Rig.Ship->HasFind(TEXT("felt")));
	TestEqual(TEXT("The engine charge is booked: 5 seconds of running"), Rig.Ship->GetSpent(EConsumer::Engine), 2.5f, 0.2f);
	TestTrue(TEXT("The journal has the day"), Rig.Ship->GetWatchLog().Num() == 1 && Rig.Ship->GetWatchLog()[0].Title == Day.Title);

	// 4. Следующая вахта — ночь: находки и журнал остаются, сообщения и заряд — с начала.
	Rig.Director->StartNextWatch();
	TestTrue(TEXT("The night starts with the wake phase"), Rig.Director->GetPhase() == EWatchPhase::Wake);
	TestEqual(TEXT("Finds survive the night"), Rig.Ship->GetFinds().Num(), 1);
	TestEqual(TEXT("Messages do not survive between watches"), Rig.Ship->GetMessages().Num(), 0);
	TestEqual(TEXT("The charge is set to the watch start charge"), Rig.Ship->GetCharge(), 50.f, Tolerance);
	TestTrue(TEXT("At night the ship starts in the open sea"), Rig.Director->GetHere().IsEmpty());

	// 5. Туман на середине пути: курс потерян, ход стоит. Тот же курс продолжает путь, и ночь кончается сама.
	TestTrue(TEXT("The fog comes on the way"), Rig.PlayUntil([&Rig]() { return Rig.Director->IsCourseLost(); }));
	TestEqual(TEXT("The fog comes at the given share of the path"), Rig.Director->GetPathShare(), 0.5f, Tolerance);
	Rig.Run(2);
	TestEqual(TEXT("Without a course the ship stands still"), Rig.Director->GetPathShare(), 0.5f, Tolerance);
	Rig.Director->ChooseCourse(TEXT("far"));
	TestEqual(TEXT("The same course continues the path"), Rig.Director->GetPathShare(), 0.5f, Tolerance);
	Rig.PlayWatch();
	TestTrue(TEXT("The night ends by itself when the quota is done"), Rig.Director->GetEndReason() == EWatchEnd::Done);
	TestTrue(TEXT("It was the last watch"), Rig.Director->IsLastWatch());
	TestFalse(TEXT("The fog of a done watch lifts before the scenes between watches"), Rig.Ship->IsFog());

	// 6. Смена курса в пути начинает путь заново.
	FWatchTestRig Turn(Balance, Watches, Signals, 1);
	Turn.PlayUntil([&Turn]() { return Turn.Director->GetPathShare() >= 0.2f; });
	Turn.Director->ChooseCourse(TEXT("near"));
	TestEqual(TEXT("A new course starts the path from zero"), Turn.Director->GetPathShare(), 0.f, Tolerance);

	// Двигатель заглушен ключом посреди пути — ход сброшен, это замечает записка. Судно встало.
	Turn.Run(0.5f);
	TestTrue(TEXT("The engine started by the key moves the ship"), Turn.Director->IsMoving());
	Turn.Ship->TakeActions();
	Turn.Power->SetPowered(EConsumer::Engine, false);
	Turn.Step();
	TestFalse(TEXT("Without the engine the ship stands"), Turn.Director->IsMoving());
	TestTrue(TEXT("Stopping the engine midway is noticed by the note"), Turn.Ship->TakeActions().Contains(EPlayerAction::StopMidway));

	// 7. Поднял находку и не успел остальное: провал. Вахта начинается заново, без находки, поднятой за неё.
	FWatchTestRig Late(Balance, Watches, Signals);
	Late.PlayUntil([&Late]() { return Late.Director->GetDone(ETask::Lift) == 1; });
	TestTrue(TEXT("The find is on board before the time is out"), Late.Ship->HasFind(TEXT("felt")));
	Late.Run(61);
	TestTrue(TEXT("The watch fails when the time is out before the quota"), Late.Director->GetEndReason() == EWatchEnd::Failed);
	TestTrue(TEXT("A failed watch is not written to the journal"), Late.Ship->GetWatchLog().IsEmpty());
	Late.Director->StartNextWatch();
	TestTrue(TEXT("After a fail the next watch does not start"), Late.Director->GetWatchIndex() == 0 && Late.Director->GetPhase() == EWatchPhase::Summary);
	Late.Director->RestartWatch();
	TestTrue(TEXT("Retry starts the same watch again"), Late.Director->GetWatchIndex() == 0 && Late.Director->GetPhase() == EWatchPhase::Wake);
	TestEqual(TEXT("The finds of the failed watch are gone"), Late.Ship->GetFinds().Num(), 0);
	TestEqual(TEXT("The clock starts again"), Late.Director->GetTimeLeft(), Day.DurationSeconds, Tolerance);
	TestEqual(TEXT("The charge starts again"), Late.Ship->GetCharge(), Day.ChargeStart, Tolerance);

	// Запасная батарея установлена: ночь начинается с BatteryNightCharge сверх полного заряда, генератор его не срезает.
	FBalanceData Spare = Balance;
	Spare.BatteryNightCharge = 30;
	FWatchData FullNight = Night;
	FullNight.ChargeStart = Spare.ChargeMax;
	FWatchTestRig Battery(Spare, { FullNight }, Signals);
	Battery.Ship->AddFind({ TEXT("battery"), FindIds::Battery });
	Battery.Ship->Install(FindIds::Battery);
	Battery.Director->StartWatch(0);
	TestEqual(TEXT("The spare battery adds its charge over the full charge at night"), Battery.Ship->GetCharge(), 130.f, Tolerance);
	Battery.Run(1);
	TestTrue(TEXT("The generator does not cut the spare charge"), Battery.Ship->GetCharge() > Spare.ChargeMax + 29);

	// 8. Квота дня выполнена, а «Отбой» не нажат: время выходит, и день засчитан.
	FWatchData Easy = Day;
	Easy.Quota = FQuotaData();
	FWatchTestRig Idle(Balance, { Easy }, Signals);
	Idle.Run(61);
	TestTrue(TEXT("A done day ends by the time without rest"), Idle.Director->GetEndReason() == EWatchEnd::Done);

	// 9. Сложность: часы вахты — DurationSeconds на число уровня; сменили посреди вахты — остаток в той же доле.
	FBalanceData Levels = Balance;
	Levels.DifficultyTimeScales = { 1.5f, 1.f, 0.5f };
	FWatchTestRig Hard(Levels, { Day }, Signals);
	Hard.Director->SetDifficulty(2);
	Hard.Director->StartWatch(0);
	TestEqual(TEXT("A hard watch has a shorter clock"), Hard.Director->GetTimeLeft(), Day.DurationSeconds * 0.5f, Tolerance);
	Hard.Director->SetDifficulty(0);
	TestEqual(TEXT("A switch mid-watch keeps the share of the clock left"), Hard.Director->GetTimeLeft(), Day.DurationSeconds * 1.5f, Tolerance);
	return true;
}


// Ручка курса: идёт за курсором не быстрее предела, быстрые круги дают не больше отставания; рядом с известным курсом
// садится на него; курс сигнала без пеленга не ловит; «Принять» идёт курсом, на котором стоит ручка, и только им.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCourseDialTest, "Unmoored.Watch.CourseDial", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCourseDialTest::RunTest(const FString& Parameters)
{
	const FBalanceData Balance = MakeTestBalance();
	FSignalData Signal;
	Signal.Id = TEXT("signal");
	Signal.Frequency = 30;
	Signal.Strength = 1;
	Signal.DriftPeriod = 1;
	Signal.DecodeSeconds = 4;
	Signal.Bearing = 180;
	Signal.Text = TEXT("MESSAGE");
	FWatchData Day;
	Day.Title = TEXT("DAY");
	Day.DurationSeconds = 600;
	Day.ChargeStart = 50;
	Day.WakeText = TEXT("WAKE");
	Day.Quota.Courses = 1;
	Day.SignalsOnAir = { Signal.Id };
	Day.Routes = { MakeRoute(TEXT("wreck"), TEXT(""), 41, 50, TEXT("")), MakeRoute(TEXT("buoy"), *Signal.Id, 0, 50, TEXT("")) };
	FWatchTestRig Rig(Balance, { Day }, { Signal });
	UWatchDirector* Director = Rig.Director;
	const float Tolerance = 0.01f;

	// До конца побудки ручка не идёт.
	Director->TurnCourseDial(30);
	Rig.Run(0.5f);
	TestEqual(TEXT("The dial stands during the wake text"), Director->GetDialBearing(), 0.f, Tolerance);
	Rig.Run(2);
	TestTrue(TEXT("The work begins"), Director->GetPhase() == EWatchPhase::Work);

	// Десять быстрых кругов: ручка идёт не быстрее предела, а всего уходит на отставание.
	Director->TurnCourseDial(-3600);
	Rig.Run(0.1f);
	TestEqual(TEXT("The dial turns no faster than its limit"), Director->GetDialBearing(), 360 - Balance.CourseDialDegreesPerSecond * 0.1f, 0.5f);
	Rig.Run(1);
	TestEqual(TEXT("Fast circles give no more than the lag"), Director->GetDialBearing(), 360 - Balance.CourseDialLagDegrees, Tolerance);
	TestNull(TEXT("No course under the dial"), Director->GetDialRoute());
	Director->AcceptCourse();
	TestTrue(TEXT("Accept off any course does nothing"), Rig.Ship->GetCourse().IsEmpty());

	// Почти до объявленного курса: ручка сама садится на него.
	Director->TurnCourseDial(42);
	Rig.Run(0.5f);
	Director->TurnCourseDial(41);
	Rig.Run(1);
	TestEqual(TEXT("The dial catches the course near it"), Director->GetDialBearing(), 41.f, Tolerance);
	TestTrue(TEXT("The announced course is under the dial"), Director->GetDialRoute() && Director->GetDialRoute()->Id == TEXT("wreck"));
	TestTrue(TEXT("It can be accepted"), Director->CanAcceptCourse());

	// Курс сигнала без пеленга ручка не ловит; пеленг взят — ловит.
	for (int32 Turn = 0; Turn < 4; ++Turn)
	{
		Director->TurnCourseDial(34.75f);
		Rig.Run(0.5f);
	}
	TestEqual(TEXT("The dial is on the signal bearing"), Director->GetDialBearing(), 180.f, Tolerance);
	TestNull(TEXT("An unknown course is not caught"), Director->GetDialRoute());
	TestFalse(TEXT("Nothing to accept"), Director->CanAcceptCourse());
	Rig.Ship->AddMessage({ Signal.Id, Signal.Bearing, FString() });
	TestTrue(TEXT("The bearing makes the course caught"), Director->GetDialRoute() && Director->GetDialRoute()->Id == TEXT("buoy"));

	// «Принять» — курс под ручкой; второй раз тот же курс не принимается.
	Director->AcceptCourse();
	TestEqual(TEXT("Accept chooses the course under the dial"), Rig.Ship->GetCourse(), FString(TEXT("buoy")));
	TestFalse(TEXT("The chosen course is not offered again"), Director->CanAcceptCourse());
	return true;
}

#endif
