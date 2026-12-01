#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"

#if WITH_DEV_AUTOMATION_TESTS

// Пеленг, который называет приёмник, — курс этой вахты (задача 28: во втором дне приёмник называл пеленг 301, а курс
// был 041). На настоящих JSON приёмник принимает каждый сигнал каждой вахты до конца. Всё, что он при этом назвал
// пеленгом, — на мониторе приёма, на большом мониторе и в списке принятых — курс одной из точек вахты с путём.
// Пеленг есть только у сигнала, который ведёт к своей точке; у остальных его нет, и туман им сбивать нечего.
// Амплитуда у каждого сигнала своя (задача 47): ручка, оставленная на прошлом сигнале игры (и на прошлом обязательном —
// необязательный можно пропустить), вне зелёной зоны следующего; цель видна, пока сигнал ещё не слышно.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBearingTest, "Unmoored.Radio.Bearings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBearingTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FBalanceData& Balance = Data->GetBalance();
	const TArray<FWatchData>& Watches = Data->GetWatches();
	const TArray<FSignalData>& Signals = Data->GetSignals();
	const float Step = FWatchTestRig::StepSeconds;
	const FSignalData* Last = nullptr;
	const FSignalData* LastRequired = nullptr;

	for (int32 WatchIndex = 0; WatchIndex < Watches.Num(); ++WatchIndex)
	{
		const FWatchData& Watch = Watches[WatchIndex];
		// Ход вахты стоит на побудке: поломки и туман не наступают, приёмник цел.
		FWatchTestRig Rig(Balance, Watches, Signals, WatchIndex);
		TSet<int32> Named;
		bool bBearingSignal = false;
		for (const FString& Id : Watch.SignalsOnAir)
		{
			const FSignalData& Signal = *Signals.FindByPredicate([&Id](const FSignalData& Other) { return Other.Id == Id; });
			const bool bLeads = Watch.Routes.ContainsByPredicate([&Id](const FRouteData& Route) { return Route.SignalId == Id && Route.PathLength > 0; });
			TestTrue(Watch.Title + TEXT(", ") + Id + TEXT(": a signal has a bearing only if it leads to its point"), (Signal.Bearing >= 0) == bLeads);
			bBearingSignal |= Signal.Bearing >= 0;
			for (const FSignalData* Before : { Last, LastRequired })
			{
				TestTrue(Watch.Title + TEXT(", ") + Id + TEXT(": the amplitude left on an earlier signal is off this one"),
					!Before || FMath::Abs(Before->Amplitude - Signal.Amplitude) > Balance.GreenZoneHalfWidth * 2);
			}
			Last = &Signal;
			LastRequired = Signal.Optional ? LastRequired : &Signal;
			Rig.Radio->Advance(0);
			TestEqual(Watch.Title + TEXT(", ") + Id + TEXT(": the amplitude target is the next signal's before it is heard"), Rig.Radio->GetTarget(ERadioKnob::Amplitude), Signal.Amplitude);

			// Ручки — как у автопилота: издалека к сигналу, вблизи — следом за его дрейфом и сдвигами. Заряд не кончается.
			for (int32 Index = 0; Index < 3000 && !Rig.Ship->KnowsBearing(Id); ++Index)
			{
				Rig.Ship->AddCharge(Balance.ChargeMax, Balance.ChargeMax);
				Rig.Power->SetPowered(EConsumer::Radio, true);
				const float ToSignal = Signal.Frequency - Rig.Radio->GetKnobPosition();
				const bool bFar = FMath::Abs(ToSignal) > Balance.HearRange || Rig.Radio->GetClarity() <= 0;
				Rig.Radio->MoveKnob(bFar ? ToSignal : -Rig.Radio->GetSignalOffset());
				Rig.Radio->TurnKnob(ERadioKnob::Amplitude, -Rig.Radio->GetSignalOffset(ERadioKnob::Amplitude));
				Rig.Power->Advance(Step);
				Rig.Radio->Advance(Step);
				if (Rig.Radio->GetBearing() >= 0)
				{
					Named.Add(Rig.Radio->GetBearing());
				}
			}
			TestTrue(Watch.Title + TEXT(", ") + Id + TEXT(": the signal is received"), Rig.Ship->KnowsBearing(Id));
		}
		for (const FReceivedMessage& Message : Rig.Ship->GetMessages())
		{
			if (Message.Bearing >= 0)
			{
				Named.Add(Message.Bearing);
			}
		}

		// Курсы вахты: теперь известны все — объявленные утром и взятые по пеленгу.
		TSet<int32> Courses;
		for (int32 Index = 0; const FRouteData* Route = Rig.Director->GetCourseRoute(Index); ++Index)
		{
			if (Rig.Director->KnowsCourse(*Route))
			{
				Courses.Add(Rig.Director->GetCourseBearing(*Route));
			}
		}
		for (const int32 Bearing : Named)
		{
			TestTrue(FString::Printf(TEXT("%s: the named bearing %d is a course of the watch"), *Watch.Title, Bearing), Courses.Contains(Bearing));
		}

		// Туман сбивает пеленги: снова ловить надо только сигнал с пеленгом.
		Rig.Ship->LoseBearings();
		Rig.Radio->Advance(Step);
		TestTrue(Watch.Title + TEXT(": after the fog the air has something to catch only if a signal had a bearing"), Rig.Radio->IsAirEmpty() != bBearingSignal);
	}
	return true;
}

#endif
