#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"
#include "Unmoored.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const float Step = FWatchTestRig::StepSeconds;
	const float Tolerance = 0.25f;
	const float GapTolerance = 0.6f;  // каждая смена состояния монстра — на шаге времени: приход длится на доли секунды дольше

	// Приход монстра, как его видно со стороны: когда пошёл к судну и когда ушёл совсем.
	struct FVisitSpan
	{
		float Start = -1;
		float End = -1;
	};

	// Ночь до итога: что было с часами, финалом и приходами.
	struct FFinalRun
	{
		float QuotaAt = -1;          // квота выполнена (секунд с начала вахты)
		float FinalAt = -1;          // финал начался
		float FinalStartLeft = -1;   // столько показал таймер в первый миг
		float ClockAtFinal = -1;     // часы вахты в начале финала
		float ClockAtEnd = -1;       // и в конце ночи
		int32 VisitsLeftAtFinal = 0; // приходов впереди, считая тот, что шёл
		TArray<FVisitSpan> Visits;
		float EndedAt = -1;
		EWatchEnd End = EWatchEnd::None;
		int32 VisitsMade = 0;
		bool bCaught = false;
	};

	// Шаг ночи: Act — что делает «игрок» до шага систем. Запоминает приходы и финал.
	template <typename ActType>
	FFinalRun PlayNight(FWatchTestRig& Rig, ActType Act, float Seconds = 3000)
	{
		FFinalRun Run;
		EMonsterState Was = Rig.Monster->GetState();
		float Clock = 0;
		for (int32 Frame = 0; Frame < FMath::RoundToInt32(Seconds / Step) && Rig.Director->GetPhase() != EWatchPhase::Summary; ++Frame)
		{
			Act(Clock);
			Rig.Step();
			Clock += Step;
			const EMonsterState Now = Rig.Monster->GetState();
			if (Now == EMonsterState::Approach && Was == EMonsterState::Away)
			{
				Run.Visits.Add({ Clock, -1 });
			}
			if (Now == EMonsterState::Away && Was != EMonsterState::Away && Run.Visits.Num() > 0)
			{
				Run.Visits.Last().End = Clock;
			}
			Was = Now;
			if (Run.QuotaAt < 0 && Rig.Director->IsQuotaDone())
			{
				Run.QuotaAt = Clock;
			}
			if (Run.FinalAt < 0 && Rig.Director->IsNightFinal())
			{
				Run.FinalAt = Clock;
				Run.FinalStartLeft = Rig.Director->GetFinalLeft();
				Run.ClockAtFinal = Rig.Director->GetTimeLeft();
				Run.VisitsLeftAtFinal = Rig.Director->GetWatch().Monster.Visits - Rig.Monster->GetVisit();
			}
		}
		Run.EndedAt = Rig.Director->GetPhase() == EWatchPhase::Summary ? Clock : -1.f;
		Run.End = Rig.Director->GetEndReason();
		Run.ClockAtEnd = Rig.Director->GetTimeLeft();
		Run.VisitsMade = Rig.Monster->GetVisit();
		Run.bCaught = Rig.Ship->IsCaught();
		return Run;
	}

	// Приходы, которые шли в финале: начались после его начала или шли в его начале.
	TArray<FVisitSpan> GetFinalVisits(const FFinalRun& Run)
	{
		return Run.Visits.FilterByPredicate([&Run](const FVisitSpan& Visit) { return Run.FinalAt >= 0 && (Visit.Start >= Run.FinalAt || Visit.End > Run.FinalAt || Visit.End < 0); });
	}

	FString DescribeVisits(const FFinalRun& Run)
	{
		FString Text;
		for (const FVisitSpan& Visit : GetFinalVisits(Run))
		{
			Text += FString::Printf(TEXT(" %.1f-%.1f"), Visit.Start - Run.FinalAt, Visit.End - Run.FinalAt);
		}
		return Text;
	}

	// Ночь для проверки правил: часы, квота — одна починка приёмника (её делает сам тест), монстр приходит Visits раз.
	FWatchData MakeNight(int32 Visits)
	{
		FWatchData Night;
		Night.Title = TEXT("TEST NIGHT");
		Night.Night = true;
		Night.DurationSeconds = 600;
		Night.ChargeStart = 100;
		Night.PoweredAtStart = { EConsumer::Light };
		Night.Quota.Repairs = 1;
		Night.Broken = { EConsumer::Radio };
		Night.Monster.Visits = Visits;
		Night.Monster.FirstVisitSeconds = 20;
		Night.Monster.GapSeconds = 100;
		Night.Monster.WarnSeconds = 5;
		Night.Monster.ListenSeconds = 9;
		Night.Monster.Hearing = 1;
		Night.Monster.Yaws = { 90 };
		Night.Monster.CalmRadius = 100;
		Night.Monster.CalmShrink = 0.5f;
		return Night;
	}

	// «Игрок» правил: дышит, мышь не трогает; починку делает в секунду RepairAt (меньше нуля — никогда).
	auto RepairAt(FWatchTestRig& Rig, float At)
	{
		return [&Rig, At](float Clock)
		{
			if (At >= 0 && Clock >= At && Rig.Director->GetPhase() == EWatchPhase::Work)
			{
				Rig.Ship->Repair(EConsumer::Radio);
			}
		};
	}
}

// Финал ночи (задача 38, 29.11.2026). Пользователь: «при завершении всех дел загорается на мониторе красный мерцающий
// таймер в 3 минуты, за это время проводятся все оставшиеся атаки монстра и случайные события, потом всё успокаивается
// и нужно нажать „Дальше“». Пока квота не выполнена, идут обычные часы ночи: вышли — гибель. Выполнена — часы встают,
// начинается таймер NightFinalSeconds: оставшиеся приходы делят его поровну (не короче NightFinalMinGapSeconds, ночь
// двери — с паузой на неё перед последним), приход, который уже шёл, доигрывается; таймер дошёл до нуля — тишина и итог.
// Правила — на своей ночи с точными числами; потом каждая ночь настоящих JSON автопилотом. Погоня (ночь 5) — как была.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNightFinalTest, "Unmoored.Watch.NightFinal", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FNightFinalTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FBalanceData& Balance = Data->GetBalance();
	const float FinalSeconds = Balance.NightFinalSeconds;
	TestEqual(TEXT("The dawn timer is three minutes"), FinalSeconds, 180.f);
	const float VisitSeconds = 5 + 9 + Balance.MonsterLeaveSeconds;  // приход ночи MakeNight

	// 1. Часы до квоты, как раньше, ведут к гибели: финала нет.
	{
		FWatchTestRig Rig(Balance, { MakeNight(0) }, Data->GetSignals());
		const FFinalRun Run = PlayNight(Rig, RepairAt(Rig, -1));
		TestTrue(TEXT("The clock runs out before the quota — the night is lost"), Run.End == EWatchEnd::Failed && !Run.bCaught);
		TestEqual(TEXT("It runs out on time"), Run.EndedAt, 600.f, Tolerance);
		TestTrue(TEXT("No dawn timer without the quota"), Run.FinalAt < 0);
	}

	// 2. Квота выполнена — финал начинается в тот же миг: таймер — NightFinalSeconds, часы ночи встали. Приходов нет — тишина
	// до конца таймера, итог; «Дальше» — следующая вахта.
	{
		FWatchTestRig Rig(Balance, { MakeNight(0), MakeNight(0) }, Data->GetSignals());
		const FFinalRun Run = PlayNight(Rig, RepairAt(Rig, 50));
		TestEqual(TEXT("The timer starts exactly with the quota"), Run.FinalAt, Run.QuotaAt, Step / 2);
		TestEqual(TEXT("It starts at three minutes"), Run.FinalStartLeft, FinalSeconds, Step + 0.01f);
		TestEqual(TEXT("The night clock stands during the final"), Run.ClockAtEnd, Run.ClockAtFinal, 0.01f);
		TestTrue(TEXT("The timer runs out — the night is done"), Run.End == EWatchEnd::Done);
		TestEqual(TEXT("The night ends when the timer runs out"), Run.EndedAt, Run.FinalAt + FinalSeconds, Tolerance);
		Rig.Director->StartNextWatch();
		TestTrue(TEXT("Next goes on to the next watch"), Rig.Director->GetWatchIndex() == 1 && Rig.Director->GetPhase() == EWatchPhase::Wake);
		TestFalse(TEXT("The next watch starts without a timer"), Rig.Director->IsNightFinal() || Rig.Ship->IsNightFinal());
	}

	// 3. Приход шёл, когда квота выполнена, — он доигрывается; три оставшихся делят таймер поровну за вычетом себя и
	// тишины в конце. Ночь, которую ждёт дверь, держит перед последним паузу на неё.
	for (const bool bDoor : { false, true })
	{
		FWatchTestRig Rig(Balance, { MakeNight(4) }, Data->GetSignals());
		const FFinalRun Run = PlayNight(Rig, [&Rig, bDoor](float Clock)
		{
			Rig.Ship->SetDoorAwaited(bDoor);
			RepairAt(Rig, 28)(Clock);
		});
		const FString What = bDoor ? TEXT("Door night: ") : TEXT("Night: ");
		const TArray<FVisitSpan> Final = GetFinalVisits(Run);
		UE_LOG(LogUnmoored, Display, TEXT("NightFinal: rules, %s quota at %.1f s, visits in the final:%s, ended %.1f s after"),
			*What, Run.QuotaAt, *DescribeVisits(Run), Run.EndedAt - Run.FinalAt);
		if (!TestEqual(What + TEXT("the visit going on and the three left are in the final"), Final.Num(), 4))
		{
			continue;
		}
		TestEqual(What + TEXT("the visit going on plays out as it was"), Final[0].End, 20 + VisitSeconds, Tolerance);
		const float Free = FinalSeconds - (Final[0].End - Run.FinalAt) - Balance.NightFinalQuietSeconds - 3 * VisitSeconds;
		const float Gap = bDoor ? (Free - Balance.NightFinalDoorGapSeconds) / 2 : Free / 3;
		const float LastGap = bDoor ? Balance.NightFinalDoorGapSeconds : Gap;
		TestEqual(What + TEXT("the next comes after an even share"), Final[1].Start - Final[0].End, Gap, GapTolerance);
		TestEqual(What + TEXT("and the one after it"), Final[2].Start - Final[1].End, Gap, GapTolerance);
		TestEqual(What + TEXT("the last one after its own pause"), Final[3].Start - Final[2].End, LastGap, GapTolerance);
		TestEqual(What + TEXT("then it is quiet to the end of the timer"), Run.FinalAt + FinalSeconds - Final[3].End, Balance.NightFinalQuietSeconds, GapTolerance);
		TestTrue(What + TEXT("the night is done after the timer"), Run.End == EWatchEnd::Done && !Run.bCaught);
		TestEqual(What + TEXT("all visits are made"), Run.VisitsMade, 4);
	}

	// 4. Пока монстр ждёт, когда закроют открытую дверь (задача 34), таймер стоит: его приход ещё впереди.
	{
		FWatchTestRig Rig(Balance, { MakeNight(2) }, Data->GetSignals());
		float Held = 0;
		const FFinalRun Run = PlayNight(Rig, [&Rig, &Held](float Clock)
		{
			RepairAt(Rig, 50)(Clock);
			const bool bAjar = Rig.Director->IsNightFinal() && Rig.Monster->GetVisit() == 1 && Held < 20;
			Held += bAjar && Rig.Ship->IsMonsterDue() ? Step : 0.f;
			Rig.Ship->SetDoorAjar(bAjar);
		});
		TestEqual(TEXT("Door ajar: the monster waits at the start of his dread"), Held, 20.f, 2 * Step);
		TestEqual(TEXT("Door ajar: the timer stands meanwhile, the night is longer by the wait"), Run.EndedAt, Run.FinalAt + FinalSeconds + Held, 2 * Step);
		TestTrue(TEXT("Door ajar: the visit comes after the door shut, and the night is done"), Run.VisitsMade == 2 && Run.End == EWatchEnd::Done);
	}

	// 5. Приходов больше, чем влезает в таймер: паузы не короче NightFinalMinGapSeconds, а после нуля он больше не приходит —
	// тишина, начатый приход доигрывается.
	{
		FWatchTestRig Rig(Balance, { MakeNight(14) }, Data->GetSignals());
		const FFinalRun Run = PlayNight(Rig, RepairAt(Rig, 28));
		const TArray<FVisitSpan> Final = GetFinalVisits(Run);
		for (int32 Index = 1; Index < Final.Num(); ++Index)
		{
			TestTrue(TEXT("Too many visits: no pause shorter than the minimum"), Final[Index].Start - Final[Index - 1].End >= Balance.NightFinalMinGapSeconds - Tolerance);
		}
		TestTrue(TEXT("Too many visits: he comes no more after the timer ran out"), Final.Num() > 0 && Final.Last().Start <= Run.FinalAt + FinalSeconds);
		TestTrue(TEXT("Too many visits: the night ends as soon as he is gone"), Run.End == EWatchEnd::Done && Run.EndedAt <= FMath::Max(Final.Last().End, Run.FinalAt + FinalSeconds) + Tolerance);
		TestTrue(TEXT("Too many visits: not all of them come"), Run.VisitsMade < 14);
	}

	// 6. Настоящие ночи автопилотом. Ночи 1–4: финал — с квотой, все оставшиеся приходы в нём, паузы не короче минимума,
	// ночь кончается с таймером (или, если в миг нуля он рядом, когда ушёл). Погоня — без финала, кончается с квотой.
	const TArray<FWatchData>& Watches = Data->GetWatches();
	int32 Finals = 0;
	for (int32 Index = 0; Index < Watches.Num(); ++Index)
	{
		const FWatchData& Watch = Watches[Index];
		if (!Watch.Night)
		{
			continue;
		}
		FWatchTestRig Rig(Balance, Watches, Data->GetSignals(), Index);
		const FFinalRun Run = PlayNight(Rig, [&Rig](float)
		{
			PilotStep(*Rig.Ship, *Rig.Radio, *Rig.Power, *Rig.Repair, *Rig.Monster, *Rig.Director, *Rig.Upgrades, Rig.Signals, Rig.HearRange, Step);
		});
		const FString& Title = Watch.Title;
		TestTrue(Title + TEXT(": the pilot does the night"), Run.End == EWatchEnd::Done);
		if (Watch.Whale.Enabled)
		{
			TestTrue(Title + TEXT(": the chase has no dawn timer"), Run.FinalAt < 0);
			TestEqual(Title + TEXT(": the chase ends with the quota"), Run.EndedAt, Run.QuotaAt, 2 * Step);
			continue;
		}
		++Finals;
		const TArray<FVisitSpan> Final = GetFinalVisits(Run);
		UE_LOG(LogUnmoored, Display, TEXT("NightFinal: %s: quota at %.0f s (clock left %.0f), %d visits left, visits in the final:%s, night ended at %.0f s"),
			*Title, Run.QuotaAt, Run.ClockAtFinal, Run.VisitsLeftAtFinal, *DescribeVisits(Run), Run.EndedAt);
		TestEqual(Title + TEXT(": the timer starts exactly with the quota"), Run.FinalAt, Run.QuotaAt, Step / 2);
		TestEqual(Title + TEXT(": all visits are made"), Run.VisitsMade, Watch.Monster.Visits);
		TestEqual(Title + TEXT(": every visit left comes in the final"), Final.Num(), Run.VisitsLeftAtFinal);
		for (int32 Visit = 0; Visit < Final.Num(); ++Visit)
		{
			TestTrue(Title + TEXT(": the visits of the final fit in the timer"), Final[Visit].End > 0 && Final[Visit].End <= Run.FinalAt + FinalSeconds + Tolerance);
			TestTrue(Title + TEXT(": no pause shorter than the minimum"), Visit == 0 || Final[Visit].Start - Final[Visit - 1].End >= Balance.NightFinalMinGapSeconds - Tolerance);
		}
		TestEqual(Title + TEXT(": the night ends with the timer"), Run.EndedAt, Run.FinalAt + FinalSeconds, Tolerance);
		TestEqual(Title + TEXT(": the night clock stands during the final"), Run.ClockAtEnd, Run.ClockAtFinal, 0.01f);
	}
	TestEqual(TEXT("Nights 1 to 4 have the dawn timer"), Finals, 4);
	return true;
}

#endif
