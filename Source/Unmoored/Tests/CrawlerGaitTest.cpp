#include "Bridge/CrawlerGait.h"
#include "Bridge/ShipHull.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "WatchTestRig.h"

#if WITH_DEV_AUTOMATION_TESTS

// Походка ползуна — монстра финальной стадии (Bridge/CrawlerGait): лапа находит опору (палуба, пол кабины, пульт поста,
// край лужи, поручень фальшборта); идёт — лапа на опоре не скользит, в воздухе не больше двух лап и никогда две соседние,
// лапы не отстают от тела; остановился — замер: лапы стоят.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrawlerGaitTest, "Unmoored.Monster.Crawler", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
	using namespace CrawlerGait;

	// Тело идёт вдоль борта по палубе (X), лапы — от точки под тазом: руки вперёд и в стороны, ноги по бокам.
	void Ideals(const FVector& Ground, FVector (&Ideal)[LimbCount], FVector (&Roots)[LimbCount])
	{
		const FVector Forward(1, 0, 0);
		const FVector Right(0, 1, 0);
		for (int32 Limb = 0; Limb < LimbCount; ++Limb)
		{
			const float Side = (Limb == LeftHand || Limb == LeftFoot) ? -1.f : 1.f;
			Ideal[Limb] = Limb < LeftFoot ? Ground + Forward * 60 + Right * Side * 40 : Ground + Forward * -8 + Right * Side * 42;
			Roots[Limb] = Ground + FVector(Limb < LeftFoot ? 30 : -20, Side * 20, Limb < LeftFoot ? 95 : 55);
		}
	}
}

bool FCrawlerGaitTest::RunTest(const FString& Parameters)
{
	// Опора.
	FVector Out;
	TestTrue(TEXT("On the stern deck a paw stands on the deck"), FindFoothold(FVector(-500, 0, 30), FVector(-500, 0, 90), 150, FVector::ZeroVector, 0, Out) && FMath::IsNearlyEqual(Out.Z, ShipHull::DeckZ));
	TestTrue(TEXT("In the cabin — on the floor"), FindFoothold(FVector(30, 20, -20), FVector(30, 20, 80), 150, FVector::ZeroVector, 0, Out) && FMath::IsNearlyEqual(Out.Z, ShipHull::DeckZ));
	TestTrue(TEXT("At a post — claws on the desk panel"), FindFoothold(FVector(100, 50, -20), FVector(100, 50, 80), 150, FVector::ZeroVector, 0, Out) && Out.Z > 70 && Out.Z <= 105);
	// Лужа у поста — за столом, в 145 см от середины рубки (MonsterFigure.cpp, InsideCm).
	TestTrue(TEXT("Out of the puddle hole it grips its rim"), FindFoothold(FVector(145, 10, 0), FVector(145, 0, -60), 150, FVector(145, 0, -100), 50, Out)
		&& FVector::Dist2D(Out, FVector(145, 0, 0)) >= 49.f && FMath::IsNearlyEqual(Out.Z, ShipHull::DeckZ));
	TestTrue(TEXT("From the water it grips the top of the bulwark"), FindFoothold(FVector(0, ShipHull::SideCm + 40, -80), FVector(0, ShipHull::SideCm + 30, 40), 150, FVector::ZeroVector, 0, Out)
		&& FMath::IsNearlyEqual(Out.Z, ShipHull::SideRailZ) && FMath::IsNearlyEqual(float(Out.Y), ShipHull::SideCm));
	TestFalse(TEXT("Out of reach — no support: it hangs"), FindFoothold(FVector(0, ShipHull::SideCm + 40, -80), FVector(0, ShipHull::SideCm + 30, -260), 150, FVector::ZeroVector, 0, Out));

	// Идёт по корме к рубке 120 см/с пять секунд, потом стоит две.
	FCrawlerGait Gait;
	const FCrawlerGaitSettings Settings;
	const float Reach[LimbCount] = { 120, 150, 95, 100 };
	const float Dt = 1.f / 60.f;
	const float Speed = 120.f;
	FVector Ground(-800, 0, 0);  // от кормовых лееров к двери рубки
	FVector Previous[LimbCount];
	bool bWasPlanted[LimbCount] = {};
	bool bSlid = false;
	bool bTooMany = false;
	bool bNeighbours = false;
	float WorstLag = 0;
	int32 SwingsWhileStill = 0;
	for (int32 Frame = 0; Frame < 7 * 60; ++Frame)
	{
		const bool bWalking = Frame < 5 * 60;
		const FVector Velocity = bWalking ? FVector(Speed, 0, 0) : FVector::ZeroVector;
		Ground += Velocity * Dt;
		FVector Ideal[LimbCount];
		FVector Roots[LimbCount];
		Ideals(Ground, Ideal, Roots);
		Gait.Advance(Dt, Ideal, Roots, Reach, Velocity, FVector::ZeroVector, 0, Settings);
		bTooMany |= Gait.CountSwinging() > 2;
		bNeighbours |= (Gait.IsSwinging(LeftHand) && (Gait.IsSwinging(RightHand) || Gait.IsSwinging(LeftFoot)))
			|| (Gait.IsSwinging(RightFoot) && (Gait.IsSwinging(RightHand) || Gait.IsSwinging(LeftFoot)));
		for (int32 Limb = 0; Limb < LimbCount; ++Limb)
		{
			const bool bPlanted = !Gait.IsSwinging(Limb);
			if (bPlanted && bWasPlanted[Limb] && !Previous[Limb].Equals(Gait.GetPaw(Limb), 0.01))
			{
				bSlid = true;
			}
			bWasPlanted[Limb] = bPlanted;
			Previous[Limb] = Gait.GetPaw(Limb);
			if (Frame > 30)
			{
				WorstLag = FMath::Max(WorstLag, float(FVector::Dist2D(Gait.GetPaw(Limb), Ideal[Limb])));
			}
		}
		if (Frame > 6 * 60)
		{
			SwingsWhileStill += Gait.CountSwinging();
		}
	}
	TestFalse(TEXT("A planted paw never slides"), bSlid);
	TestFalse(TEXT("No more than two paws in the air"), bTooMany);
	TestFalse(TEXT("Neighbouring paws are never in the air together"), bNeighbours);
	TestTrue(TEXT("It walks: paws stepped many times"), Gait.Plants >= 12);
	TestTrue(TEXT("Paws keep up with the body"), WorstLag < Settings.MaxStepCm + Speed * Settings.SwingSeconds + 25.f);
	TestEqual(TEXT("Stopped — it freezes: no paw moves"), SwingsWhileStill, 0);
	return true;
}

// Где монстр — ползун (финальная стадия), на настоящих JSON: во все приходы ночей 4 и 5 и в сценах этих ночей
// (сцена после дня идёт уже ночью — стадия следующей вахты: crowd после дня 4 — первое появление); днём, в ночи 1–3
// и в сцене после ночи 3 — прежний монстр.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterStageTest, "Unmoored.Monster.Stage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMonsterStageTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const TArray<FWatchData>& Watches = Data->GetWatches();
	int32 Night = 0;
	for (int32 Index = 0; Index < Watches.Num(); ++Index)
	{
		Night += Watches[Index].Night ? 1 : 0;
		FWatchTestRig Rig(Data->GetBalance(), Watches, Data->GetSignals(), Index);
		const bool bFinalNight = Watches[Index].Night && Night >= 4;
		TestEqual(*FString::Printf(TEXT("%s: the crawler comes only from night 4"), *Watches[Index].Title), Rig.Director->IsMonsterFinal(), bFinalNight);
		const bool bNextFinal = Watches.IsValidIndex(Index + 1) && Watches[Index + 1].Night && Night + 1 >= 4;
		TestEqual(*FString::Printf(TEXT("%s: the scene after it is at night of its stage"), *Watches[Index].Title), Rig.Director->IsMonsterFinal(true),
			Watches[Index].Night ? bFinalNight : bNextFinal);
	}
	return true;
}

#endif
