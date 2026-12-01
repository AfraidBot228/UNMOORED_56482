#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"
#include "Unmoored.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	// Шаг времени у кольца: стрелка проходит за него 3–4°, меньше малой зоны Great.
	const float FineSeconds = 0.01f;

	// Как игрок жмёт в скилл-чеках у двери, по рывку: P — Great, G — Good (белая зона после малой), E — рано, раньше
	// зоны, N — не жмёт. Рывков больше, чем букв, — дальше последняя буква.
	struct FDoorRun
	{
		bool bCaught = false;
		int32 CaughtOnCheck = -1;  // на каком рывке (с нуля) дверь открылась
		int32 Strikes = 0;
		int32 Greats = 0;
		int32 Misses = 0;
		float BoltAfter = -1;      // засов, когда он ушёл и прошла секунда
	};

	FDoorRun PlayDoor(const UGameData& Data, int32 WatchIndex, const FString& Presses)
	{
		FWatchTestRig Rig(Data.GetBalance(), Data.GetWatches(), Data.GetSignals(), WatchIndex);
		UMonsterSystem& Monster = *Rig.Monster;
		Monster.StartFromVisit(Data.GetWatches()[WatchIndex].Monster.DoorVisit);
		Monster.SetHoldingBreath(true);
		FDoorRun Run;
		float LeftFor = -1;
		for (int32 Frame = 0; Frame < 200000 && LeftFor < 1.f; ++Frame)
		{
			FDoorCheck Check;
			if (Monster.IsCheckOpen() && Monster.GetCheck(Check) && Check.Needle >= 0)
			{
				const TCHAR Press = Presses[FMath::Min(Monster.GetStrikeCount(), Presses.Len() - 1)];
				const float Into = Check.Needle - Check.ZoneFrom;
				if ((Press == 'P' && Into >= 0) || (Press == 'G' && Into >= Check.GreatDegrees + 2) || (Press == 'E' && Into < 0))
				{
					Monster.PressCheck();
				}
			}
			Rig.Power->Advance(FineSeconds);
			Rig.Monster->Advance(FineSeconds);
			Rig.Director->Advance(FineSeconds);
			Run.Strikes = FMath::Max(Run.Strikes, Monster.GetStrikeCount());
			Run.Greats = FMath::Max(Run.Greats, Monster.GetGreatCount());
			Run.Misses = FMath::Max(Run.Misses, Monster.GetMissCount());
			if (Rig.Ship->IsCaught())
			{
				Run.bCaught = Rig.Ship->GetCatch() == ECatch::Door;
				Run.CaughtOnCheck = Monster.GetStrikeCount() - 1;
				break;
			}
			LeftFor = Monster.GetState() == EMonsterState::Leave ? FMath::Max(LeftFor, 0.f) + FineSeconds : LeftFor;
		}
		Run.BoltAfter = Monster.GetBoltShare();
		UE_LOG(LogUnmoored, Display, TEXT("DoorCheck: %s, presses %s: %d pulls, %d Great, %d misses, %s"), *Data.GetWatches()[WatchIndex].Title, *Presses,
			Run.Strikes, Run.Greats, Run.Misses, Run.bCaught ? *FString::Printf(TEXT("the door gave way on pull %d"), Run.CaughtOnCheck + 1) : TEXT("the door held"));
		return Run;
	}
}

// Дверь как скилл-чек Dead by Daylight (задача 42) на настоящих JSON. Каждый рывок — кольцо: Great — засов до упора, Good —
// удержал, раньше зоны или не нажал — промах, засов на деление; DoorFails промахов без Great между ними — дверь открыта, и
// ночь кончается гибелью со сценой SceneDoorFail. Сложность растёт с ночью. Автопилот (Debug/QuotaPilot) дверь держит.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDoorCheckTest, "Unmoored.Monster.DoorCheck", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDoorCheckTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FBalanceData& Balance = Data->GetBalance();
	TArray<int32> DoorNights;
	for (int32 Index = 0; Index < Data->GetWatches().Num(); ++Index)
	{
		if (Data->GetWatches()[Index].Monster.DoorVisit >= 0)
		{
			DoorNights.Add(Index);
		}
	}
	TestTrue(TEXT("There are door nights"), DoorNights.Num() > 0);

	for (int32 Each = 0; Each < DoorNights.Num(); ++Each)
	{
		const FWatchData& Watch = Data->GetWatches()[DoorNights[Each]];
		const FMonsterData& Monster = Watch.Monster;
		const FString Name = Watch.Title + TEXT(": ");
		const int32 Pulls = Monster.DoorStrikes.Num();

		// Данные: после самого позднего конца кольца до звона следующего — пауза; провал ведёт к своей сцене двери.
		float Quiet = 1000;
		for (int32 Pull = 1; Pull < Pulls; ++Pull)
		{
			Quiet = FMath::Min(Quiet, Monster.DoorStrikes[Pull] - Balance.DoorCheckLeadSeconds - Monster.DoorCheckSeconds);
		}
		TestTrue(Name + TEXT("between rings there is a quiet moment"), Quiet >= 0.8f);
		TestTrue(Name + TEXT("the door that gives way plays its scene"), !Watch.SceneDoorFail.IsEmpty());
		TestTrue(Name + TEXT("there are more pulls than misses it takes"), Pulls > Monster.DoorFails);
		if (Each > 0)
		{
			const FMonsterData& Before = Data->GetWatches()[DoorNights[Each - 1]].Monster;
			TestTrue(Name + TEXT("no easier than the door night before"), Monster.DoorCheckSeconds <= Before.DoorCheckSeconds && Monster.DoorGoodDegrees <= Before.DoorGoodDegrees
				&& Monster.DoorGreatDegrees <= Before.DoorGreatDegrees && Pulls >= Before.DoorStrikes.Num() && Monster.DoorFails <= Before.DoorFails);
		}

		// Тот, кто попадает, — дверь держит; Great оставляет засов в гнезде, после ухода засов задвинут.
		const FDoorRun Perfect = PlayDoor(*Data, DoorNights[Each], TEXT("P"));
		TestTrue(Name + TEXT("all Great: the door holds"), !Perfect.bCaught && Perfect.Strikes == Pulls && Perfect.Greats == Pulls && Perfect.Misses == 0);
		const FDoorRun Good = PlayDoor(*Data, DoorNights[Each], TEXT("G"));
		TestTrue(Name + TEXT("all Good: the door holds"), !Good.bCaught && Good.Strikes == Pulls && Good.Greats == 0 && Good.Misses == 0);

		// Не нажимать — промах; нажимать раньше зоны — промах; DoorFails промахов подряд — дверь открыта.
		const FDoorRun Idle = PlayDoor(*Data, DoorNights[Each], TEXT("N"));
		TestTrue(Name + TEXT("never clicking: the door gives way"), Idle.bCaught && Idle.CaughtOnCheck == Monster.DoorFails - 1 && Idle.Misses == Monster.DoorFails);
		const FDoorRun Early = PlayDoor(*Data, DoorNights[Each], TEXT("E"));
		TestTrue(Name + TEXT("clicking too early: the door gives way"), Early.bCaught && Early.CaughtOnCheck == Monster.DoorFails - 1);

		// Промахи копятся и через Good, а Great возвращает всё, что они вырвали.
		const FString Misses = FString::ChrN(Monster.DoorFails - 1, 'E');
		const FDoorRun Held = PlayDoor(*Data, DoorNights[Each], Misses + TEXT("G") + TEXT("N"));
		TestTrue(Name + TEXT("misses add up through Good"), Held.bCaught && Held.CaughtOnCheck == Monster.DoorFails);
		const FDoorRun Saved = PlayDoor(*Data, DoorNights[Each], Misses + TEXT("P") + Misses + TEXT("P"));
		TestTrue(Name + TEXT("Great after misses pushes the bolt home: the door holds"), !Saved.bCaught && Saved.Strikes == Pulls && Saved.Greats >= 1);
		TestEqual(Name + TEXT("after he leaves the bolt is pushed home"), Saved.BoltAfter, 0.f, 0.01f);
	}

	// Автопилот кадров проверки и теста баланса держит дверь шагами по 0,1 с: промахов нет.
	for (const int32 Night : DoorNights)
	{
		FWatchTestRig Rig(Balance, Data->GetWatches(), Data->GetSignals(), Night);
		Rig.Monster->StartFromVisit(Data->GetWatches()[Night].Monster.DoorVisit);
		int32 Misses = 0;
		const bool bDone = Rig.PlayUntil([&Rig, &Misses]()
		{
			Misses = FMath::Max(Misses, Rig.Monster->GetMissCount());
			return Rig.Ship->IsCaught() || (Rig.Monster->GetVisitKind() == EMonsterVisit::Door && Rig.Monster->GetState() == EMonsterState::Leave);
		});
		TestTrue(Data->GetWatches()[Night].Title + TEXT(": the autopilot holds the door"), bDone && !Rig.Ship->IsCaught() && Misses == 0);
	}
	return true;
}

#endif
