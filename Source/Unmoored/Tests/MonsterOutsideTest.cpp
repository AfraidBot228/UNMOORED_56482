#include "Bridge/MonsterFigure.h"
#include "Bridge/ShipHull.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Monster/MonsterSystem.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const float BodyHalfCm = 25.f;  // полуширина фигуры, как в Unmoored.Cutscene.Arrivals
	const float SampleSeconds = 0.05f;
	const float ShouldersAboveNodeCm = 108.f;  // плечи — на 148 см выше ступней, узел — на 40 (UMonsterBody)
	const float ArmCm = 75.f;                  // рука с плечом дотягивается на столько
}

// До финальной стадии (ночи 1–3) монстр в кабину не входит (задача 32, 29.11.2026), на настоящих JSON: каждый приход —
// снаружи, у бокового окна или у двери, и ни одна точка его пути (подход, где слушает, уход — с любого борта) не ближе
// полуширины фигуры к стенам рубки. Взгляд работает и снаружи: где он слушает, там и направление, по которому контроллер
// узнаёт, что игрок на него смотрит (UMonsterSystem::GetYaw, не дальше GazeHalfAngle). Уходя, он закидывает правую руку на
// поручень (задача 39): ещё стоя на палубе, и рука до поручня достаёт. С ночи 4 (Final) ему можно в кабину.
// Сцены до ночи 4 проверяет Unmoored.Cutscene.Arrivals.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterOutsideTest, "Unmoored.Monster.Outside", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMonsterOutsideTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const TArray<FWatchData>& Watches = Data->GetWatches();
	UShipState* Ship = NewObject<UShipState>();
	UMonsterSystem* Monster = NewObject<UMonsterSystem>();
	Monster->Setup(Ship, Data->GetBalance(), Watches);
	int32 Visits = 0;
	for (int32 Index = 0; Index < Watches.Num() && !Watches[Index].Monster.Final; ++Index)
	{
		for (int32 Visit = 0; Visit < Watches[Index].Monster.Visits; ++Visit)
		{
			// Ночь с этого прихода (как ключ -Visit): какой он, где и в кабине ли — говорит сама система.
			Monster->StartFromVisit(Visit);
			Ship->StartWatch(100, {}, {}, Index);
			Monster->Advance(SampleSeconds);
			const FString Where = FString::Printf(TEXT("%s, visit %d"), *Watches[Index].Title, Visit);
			const float Yaw = Monster->GetYaw();
			TestFalse(Where + TEXT(": he does not come into the cabin"), Monster->IsInside());
			const EMonsterPath Path = AMonsterFigure::ChoosePath(Monster->GetVisitKind(), Monster->IsInside(), Yaw);
			for (const float Along : { -1.f, 1.f })
			{
				for (const bool bLeave : { false, true })
				{
					float Closest = 1000;
					for (float Time = 0; Time <= AMonsterFigure::GetPathSeconds(Path, bLeave) + SampleSeconds; Time += SampleSeconds)
					{
						Closest = FMath::Min(Closest, ShipHull::FromCabin(AMonsterFigure::GetPathPlace(Path, Yaw, Along, bLeave, Time)));
					}
					TestTrue(FString::Printf(TEXT("%s, side %+.0f: %s, he stays outside the cabin walls (%.0f cm from them)"), *Where, Along,
						bLeave ? TEXT("leaving") : TEXT("coming"), Closest), Closest >= BodyHalfCm);
				}
				const FVector Stand = AMonsterFigure::GetPathPlace(Path, Yaw, Along, false, AMonsterFigure::GetPathSeconds(Path, false));
				TestTrue(Where + TEXT(": looking his way is looking at him where he listens"),
					FMath::Abs(FMath::FindDeltaAngleDegrees(float(Stand.Rotation().Yaw), Yaw)) < Data->GetBalance().GazeHalfAngle);

				// Задача 39: уходя, он закидывает правую руку на поручень — ещё стоя на палубе, до того как перелезет, и рука
				// до поручня достаёт. В этот миг у игрока сброс напряжения.
				const float Rail = AMonsterFigure::GetRailSeconds(Path);
				const FVector Node = AMonsterFigure::GetPathPlace(Path, Yaw, Along, true, Rail);
				FVector Palm;
				const FString Side = FString::Printf(TEXT("%s, side %+.0f"), *Where, Along);
				if (TestTrue(Side + TEXT(": there is a rail where he climbs over"), AMonsterFigure::GetRailPalm(Path, Yaw, Along, Palm)))
				{
					const float Reach = float(FVector::Dist(Node + FVector(0, 0, ShouldersAboveNodeCm), Palm));
					TestTrue(FString::Printf(TEXT("%s: his hand reaches the rail (%.0f cm)"), *Side, Reach), Reach <= ArmCm);
					TestTrue(Side + TEXT(": the hand lies on the rail, outside the cabin"), ShipHull::FromCabin(Palm) > 0 && FMath::Abs(Palm.Z - ShipHull::RailZ(Palm)) < 10);
				}
				TestTrue(Side + TEXT(": he takes the rail still standing on the deck"), ShipHull::Outside(Node) < 0
					&& FMath::IsNearlyEqual(float(Node.Z), ShipHull::DeckZ + 40.f, 1.f) && Rail < AMonsterFigure::GetPathSeconds(Path, true));
			}
			++Visits;
		}
	}
	TestTrue(TEXT("The nights before the final stage have visits"), Visits > 0);
	return true;
}

#endif
