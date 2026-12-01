#include "Bridge/ShipHull.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const float Step = 0.05f;
	const FVector Eye(0, 0, 150);         // игрок в середине кабины
	const float FovDegrees = 90.f;        // кадр пешки (Bridge/BridgePawn.cpp) — 16:9
	const float Aspect = 16.f / 9.f;
	const float SweepDegreesPerSecond = 60.f;  // «игрок» всё время поворачивается вправо и оглядывает рубку
	const float UntimedSeconds = 600.f;   // вахта без часов: столько её и проверяем
	const float StandCm = ShipHull::DeckZ + 40.f;  // узел стоящей фигуры: ступни на палубе (Bridge/Stage.cpp)
	const float BodyHalfCm = 25.f;
	const float CrumbledShare = 0.95f;
	const int32 ThirdDay = 4;             // номер вахты с нуля: день 3

	FVector Place(const FStageFigure& Figure)
	{
		return FRotator(0, Figure.Yaw, 0).Vector() * Figure.Distance + FVector(0, 0, Figure.Height);
	}

	// Видна ли середина тела в кадре 90° по ширине (без высоты: окна — на уровне глаз).
	bool InFrame(const FStageFigure& Figure, float ViewYaw)
	{
		const FVector Ray = Place(Figure) - Eye;
		const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(ViewYaw, FMath::RadiansToDegrees(FMath::Atan2(Ray.Y, Ray.X))));
		return Off - FMath::RadiansToDegrees(FMath::Atan2(BodyHalfCm, float(Ray.Size2D()))) < FovDegrees / 2;
	}

	struct FRunResult
	{
		int32 Shown = 0;     // сколько раз существо появилось
		int32 Crumbled = 0;  // и сколько раз рассыпалось до конца
	};
}

// Существо на палубе днём (задача 33, UCutsceneSystem) на настоящих JSON. Оно бывает только в днях 3–5 и не больше раза
// за вахту; появляется за краем кадра (там, куда игрок вот-вот посмотрит) после утреннего объявления и не во время
// события вахты и не рядом с мини-игрой по расписанию; стоит на палубе, а не под ней; пропадает только рассыпавшись
// (или так и не увиденное — вне кадра). Пока оно на палубе, события вахты ждут. Игрок не поворачивается к окнам — оно ждёт;
// что-то сломано (ремонт) — тоже. Шаг сцены Crumble: фигура рассыпается и прячется, шаг посреди рассыпания её двигает, шаг
// после — показывает целой. Прерванная сцена не прячет фигуры на глазах: они рассыпаются за CrumbleSeconds.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSightingTest, "Unmoored.Cutscene.Sighting", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSightingTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FBalanceData& Balance = Data->GetBalance();
	const TArray<FWatchData>& Watches = Data->GetWatches();
	TestTrue(TEXT("There are places on the deck where the creature can stand"), Balance.Sighting.Places.Num() > 0);
	TestTrue(TEXT("It crumbles in 1 to 2 seconds"), Balance.CrumbleSeconds >= 1 && Balance.CrumbleSeconds <= 2);

	// Места: на палубе у бортов или на корме, ступни на палубе, не в оборудовании кормы; из середины кабины видно в окно.
	for (const FSightingPlaceData& Each : Balance.Sighting.Places)
	{
		FStageFigure Figure;
		Figure.Yaw = Each.Yaw;
		Figure.Distance = Each.Distance;
		Figure.Height = Each.Height;
		const FString Where = FString::Printf(TEXT("Place %.0f deg, %.0f cm"), Each.Yaw, Each.Distance);
		TestTrue(Where + TEXT(": stands on the deck, not under it"), ShipHull::Find(Place(Figure)) == ShipHull::EArea::Deck && FMath::IsNearlyEqual(Each.Height, StandCm, 2.f));
		TestFalse(Where + TEXT(": not in the stern gear"), ShipHull::InSternGear(Place(Figure), BodyHalfCm));
	}

	// Вахта целиком: «игрок» смотрит вперёд и всё время поворачивается — или (bStill) смотрит на стол «Курса» и не двигается.
	// Broken — что сломано с начала (и чинится через RepairAt секунд; меньше нуля — так и не чинится).
	const auto Run = [&](int32 Index, bool bStill, int32 Broken = -1, float RepairAt = -1)
	{
		FRunResult Result;
		UShipState* Ship = NewObject<UShipState>();
		UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
		Cutscene->Setup(Ship, Data->GetScenes(), Watches, Balance);
		Ship->StartWatch(100, {}, {}, Index);
		if (Broken >= 0)
		{
			Ship->Break(EConsumer(Broken));
		}
		const FWatchData& Watch = Watches[Index];
		const float Wake = GetWakeTypeSeconds(Watch, Balance) + Balance.WakeHoldSeconds;
		const float Length = Watch.DurationSeconds > 0 ? Watch.DurationSeconds : UntimedSeconds;
		FStageFigure Was = Cutscene->GetFigures().Last();
		bool bWasPlaying = false;
		for (float Time = 0; Time < Length; Time += Step)
		{
			const float ViewYaw = bStill ? 0.f : FMath::Fmod(Time * SweepDegreesPerSecond, 360.f);
			if (Broken >= 0 && RepairAt >= 0 && Time >= RepairAt)
			{
				Ship->Repair(EConsumer(Broken));
			}
			Cutscene->SetSightingView(Eye, FRotator(bStill ? -20.f : 0.f, ViewYaw, 0), FovDegrees, Aspect);
			Cutscene->Advance(Step);
			const FStageFigure& Is = Cutscene->GetFigures().Last();
			const FString Where = FString::Printf(TEXT("%s, %.2f s"), *Watch.Title, Time);
			if (Is.bVisible && !Was.bVisible)
			{
				++Result.Shown;
				TestFalse(Where + TEXT(": appears out of the frame, where the player is about to look"), InFrame(Is, ViewYaw));
				TestTrue(Where + TEXT(": appears after the morning announcement"), Time >= Wake);
				TestFalse(Where + TEXT(": does not appear during an event of the watch"), Cutscene->IsPlaying());
				TestTrue(Where + TEXT(": not while something is broken (repair)"), Broken < 0 || !Ship->IsBroken(EConsumer(Broken)));
			}
			if (Is.bVisible)
			{
				TestTrue(Where + TEXT(": stands on the deck, not under it"), ShipHull::Find(Place(Is)) == ShipHull::EArea::Deck && Is.Height >= StandCm - 2);
			}
			if (!Is.bVisible && Was.bVisible)
			{
				Result.Crumbled += Was.Crumble >= CrumbledShare ? 1 : 0;
				TestTrue(Where + TEXT(": disappears only crumbling or out of the frame"), Was.Crumble >= CrumbledShare || !InFrame(Was, ViewYaw));
			}
			const bool bOn = Cutscene->GetSighting() == ESighting::Standing || Cutscene->GetSighting() == ESighting::Seen || Cutscene->GetSighting() == ESighting::Crumbling;
			TestFalse(Where + TEXT(": an event does not start while the creature is on the deck"), Cutscene->IsPlaying() && !bWasPlaying && bOn);
			bWasPlaying = Cutscene->IsPlaying();
			Was = Is;
		}
		return Result;
	};

	for (int32 Index = 0; Index < Watches.Num(); ++Index)
	{
		const FWatchData& Watch = Watches[Index];
		const bool bDay3To5 = !Watch.Night && Index >= ThirdDay;
		TestTrue(Watch.Title + TEXT(": the creature is on the deck only in days 3 to 5, and in each of them"), bDay3To5 == (Watch.SightingChance > 0));
		const FRunResult Sweep = Run(Index, false);
		TestTrue(FString::Printf(TEXT("%s: no more than once a day (shown %d, crumbled %d)"), *Watch.Title, Sweep.Shown, Sweep.Crumbled), Sweep.Crumbled <= 1);
		if (Watch.SightingChance >= 1)
		{
			TestEqual(Watch.Title + TEXT(": the player looks round — the creature stands in a window and crumbles"), Sweep.Crumbled, 1);
			TestEqual(Watch.Title + TEXT(": the player keeps looking at the desk — it waits"), Run(Index, true).Shown, 0);
			const float RepairAt = Balance.Sighting.ToSeconds + 30;
			const FRunResult Late = Run(Index, false, int32(EConsumer::Engine), RepairAt);
			TestEqual(Watch.Title + TEXT(": the engine is repaired late — the creature waits and comes after"), Late.Crumbled, 1);
		}
		else
		{
			TestEqual(Watch.Title + TEXT(": not in this watch"), Sweep.Shown, 0);
		}
	}

	// Шаг сцены Crumble и прерванная сцена.
	const auto MakeStep = [](float At, ESceneAction Do, float Seconds, float Distance)
	{
		FSceneStep Each;
		Each.At = At;
		Each.Do = Do;
		Each.Target = TEXT("creature");
		Each.Seconds = Seconds;
		Each.Distance = Each.ToDistance = Distance;
		Each.Height = Each.ToHeight = StandCm;
		return Each;
	};
	FSceneData Scene;
	Scene.Id = TEXT("crumble");
	Scene.Blocking = true;
	Scene.Steps = { MakeStep(0, ESceneAction::Figure, 0, 300), MakeStep(1, ESceneAction::Crumble, 1, 0), MakeStep(1.5f, ESceneAction::Figure, 0.4f, 400),
		MakeStep(3, ESceneAction::Figure, 0, 500), MakeStep(4, ESceneAction::Lamp, 0, 0) };
	UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
	Cutscene->Setup(NewObject<UShipState>(), { Scene }, {}, Balance);
	const auto Advance = [&Cutscene](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			Cutscene->Advance(Step);
		}
	};
	const FStageFigure& Figure = Cutscene->GetFigures()[0];
	Cutscene->Play(TEXT("crumble"));
	Advance(0.5f);
	TestTrue(TEXT("Before its step the figure is whole"), Figure.bVisible && Figure.Crumble == 0);
	Advance(1.25f);
	TestTrue(TEXT("Three quarters into the step it has mostly crumbled, still there"), Figure.bVisible && Figure.Crumble > 0.6f && Figure.Crumble < 1);
	TestTrue(TEXT("A step during the crumbling moves it"), Figure.Distance > 350);
	Advance(0.5f);
	TestFalse(TEXT("Crumbled — it is gone, though the step that moved it goes on"), Figure.bVisible);
	Advance(1.f);
	TestTrue(TEXT("A step after the crumbling shows it whole again"), Figure.bVisible && Figure.Crumble == 0 && FMath::IsNearlyEqual(Figure.Distance, 500.f, 1.f));
	Cutscene->Stop();
	TestTrue(TEXT("The scene is cut short — the figure does not vanish on the spot"), Figure.bVisible);
	Advance(Balance.CrumbleSeconds / 2);
	TestTrue(TEXT("It crumbles instead"), Figure.bVisible && Figure.Crumble > 0.3f);
	Advance(Balance.CrumbleSeconds / 2 + Step);
	TestFalse(TEXT("And then it is gone"), Figure.bVisible);
	return true;
}

#endif
