#include "Bridge/ShipHull.h"
#include "Cutscene/CutsceneSystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	// Что игрок видит из центра кабины. Кадр — 90° по горизонтали, с запасом на ширину фигуры — 55° от взгляда.
	// Окна — в стенах «Эфира» (−90), «Курса» (0) и «Находок» (90): проём шириной 300 см в 195 см от игрока виден
	// под углом до 38°; стена «Инвентаря» глухая, кроме открытой двери (проём 82 см — 13°) и иллюминатора в ней
	// (13,5 см в радиусе, в 185,5 см от игрока и на 12 см выше глаз): в него видна корма. Глаза — на 150 см,
	// подоконник — на 100 см в 190 см от игрока: ниже этой линии снаружи ничего не видно. Сцена может увести глаза
	// шагами (Walk): иллюминатор тогда смотрится оттуда. Идут они не быстрее человека — не летят.
	const float HalfViewDegrees = 55.f;
	const float WindowHalfDegrees = 38.f;
	const float DoorHalfDegrees = 13.f;
	const float WallCm = 200.f;
	const float EyeCm = 150.f;
	const float SillSlope = (150.f - 100.f) / 190.f;
	const float PortholeCm = 185.5f;
	const float WalkCmPerSecond = 120.f;
	const float PortholeRiseCm = 12.f;
	const float PortholeRadiusCm = 13.5f;
	const float BodyHalfCm = 25.f;    // полуширина фигуры
	const float PersonTopCm = 155.f;  // макушка выше узла фигуры (модели 195 см, узел — на 40 см над ступнями)
	const float PersonFeetCm = 40.f;  // ступни ниже узла
	const float PersonHiddenCm = -310.f;  // ниже — и макушка под водой или под полом, растворён (Bridge/Stage.cpp)
	const float HugeHiddenCm = -800.f;    // кракен, щупальце, ладонь
	const float TinyScale = 0.05f;        // чёрная дыра раскрывается из точки
	const float JumpCm = 100.f;           // за кадр в 0,05 с видимая фигура не перескакивает дальше
	// Опора монстра (модель Whisper): узел стоящей фигуры — на StandCm над палубой; в воде — не выше InWaterCm (по грудь).
	// Существо стоит на воде по канону — на самой поверхности (OnWaterCm), не выше.
	const float StandCm = ShipHull::DeckZ + PersonFeetCm;
	const float SupportSlackCm = 2.f;
	const float InWaterCm = ShipHull::WaterZ - 100.f + PersonFeetCm;
	const float OnWaterCm = ShipHull::WaterZ + PersonFeetCm;
	// Кракен и щупальце растут из воды: их узел (середина тела, основание) — под водой. Огромная рука — кисть без руки:
	// её узел — середина модели, запястье на HandHalfCm (× размер фигуры) ниже, и оно в воде (HandLengthCm в Bridge/Stage.cpp).
	const float HandHalfCm = 350.f;
	const float TiltedDegrees = 1.f;  // фигура наклонена: её бросили или она падает — опору не проверяем
	// Существо рассыпалось (шаг Crumble, задача 33): оно пропадает и на глазах — так задумано. За кадр (0,05 с) до конца
	// шага не короче полсекунды рассыпалось не меньше этой доли.
	const float CrumbledShare = 0.9f;

	bool IsPerson(const FString& Name)
	{
		return Name.StartsWith(TEXT("monster")) || Name.StartsWith(TEXT("crowd")) || Name.StartsWith(TEXT("shade")) || Name.StartsWith(TEXT("creature")) || Name.StartsWith(TEXT("man"));
	}

	bool IsHuge(const FString& Name)
	{
		return Name.StartsWith(TEXT("kraken")) || Name.StartsWith(TEXT("tentacle")) || (Name.StartsWith(TEXT("hand")) && !Name.StartsWith(TEXT("handprint")));
	}

	// Отпечаток ладони проступает на стекле — так и задумано; arm и reach — пустые фигуры, они только двигают руку существа.
	bool IsExempt(const FString& Name)
	{
		return Name.StartsWith(TEXT("handprint")) || Name.StartsWith(TEXT("arm")) || Name.StartsWith(TEXT("reach"));
	}

	// Монстр, толпа и тень — модель Whisper, существо — модель James: у них есть опора.
	bool IsWhisper(const FString& Name)
	{
		return Name.StartsWith(TEXT("monster")) || Name.StartsWith(TEXT("crowd")) || Name.StartsWith(TEXT("shade"));
	}

	bool IsCreature(const FString& Name)
	{
		return Name.StartsWith(TEXT("creature"));
	}

	FVector Place(const FStageFigure& Figure)
	{
		return FRotator(0, Figure.Yaw, 0).Vector() * Figure.Distance + FVector(0, 0, Figure.Height);
	}

	// Видна ли фигура за закрытой дверью в иллюминатор: луч от глаз к ней проходит дверь (X = −PortholeCm) в его круге —
	// с запасом на полуширину фигуры, по высоте от ступней до макушки. Глаза — в центре кабины или уведены сценой
	// (шаг Walk: подойти к иллюминатору и вглядеться — оттуда в него видно почти всю корму).
	bool InPorthole(const FStageFigure& Figure, const FVector& Eye)
	{
		const FVector At = Place(Figure);
		if (At.X >= -PortholeCm || Eye.X <= -PortholeCm)
		{
			return false;
		}
		const float Share = float((Eye.X + PortholeCm) / (Eye.X - At.X));  // где на пути от глаз к фигуре луч проходит дверь
		const float Across = float(FMath::Abs(Eye.Y + (At.Y - Eye.Y) * Share));
		const float Low = float(Eye.Z + (At.Z - PersonFeetCm - Eye.Z) * Share);
		const float High = float(Eye.Z + (At.Z + PersonTopCm - Eye.Z) * Share);
		const float Middle = EyeCm + PortholeRiseCm;
		return Across < PortholeRadiusCm + BodyHalfCm * Share && High > Middle - PortholeRadiusCm && Low < Middle + PortholeRadiusCm;
	}

	// Пусто — опора есть; иначе — чего не хватает.
	FString Support(const FStageFigure& Figure)
	{
		using namespace ShipHull;
		switch (Find(Place(Figure)))
		{
		case EArea::Water: return Figure.Height <= InWaterCm ? FString() : TEXT("stands on open water");
		case EArea::Deck:
			if (InSternGear(Place(Figure), BodyHalfCm))
			{
				return TEXT("walks through the stern gear");
			}
			return FMath::Abs(Figure.Height - StandCm) <= SupportSlackCm ? FString() : TEXT("is not on the deck");
		case EArea::Rail: return Figure.Height <= StandCm + SupportSlackCm ? FString() : TEXT("hangs above the rail");
		case EArea::Cabin: return Figure.Height <= StandCm + SupportSlackCm ? FString() : TEXT("hangs above the floor");
		default: return TEXT("stands on the raised bow");
		}
	}

	// Существо: на воде — на её поверхности, не выше; остальное — как у монстра.
	FString CreatureSupport(const FStageFigure& Figure)
	{
		if (ShipHull::Find(Place(Figure)) == ShipHull::EArea::Water)
		{
			return Figure.Height <= OnWaterCm + SupportSlackCm ? FString() : TEXT("hangs above the water");
		}
		return Support(Figure);
	}

	// Кракен, щупальце и рука растут из воды, а не висят над ней.
	FString HugeSupport(const FStageFigure& Figure)
	{
		const float Top = ShipHull::WaterZ + (Figure.Name.StartsWith(TEXT("hand")) ? HandHalfCm * Figure.Scale : 0.f);
		return Figure.Height <= Top + SupportSlackCm ? FString() : TEXT("rises out of the water with nothing under it");
	}

	// Дверь открывается наружу, на корму (план — ShipHull): пока она открыта или открывается, фигура не проходит сквозь полотно —
	// от её середины до полотна (от оси петель к свободному краю) не ближе полуширины фигуры и толщины полотна.
	bool ClearOfDoor(const FStageFigure& Figure, float DoorShare)
	{
		const FVector2D At(Place(Figure));
		const FVector2D Leaf = FMath::ClosestPointOnSegment2D(At, ShipHull::DoorHingeAt, ShipHull::DoorEdge(DoorShare));
		return DoorShare <= 0 || FVector2D::Distance(At, Leaf) >= BodyHalfCm + ShipHull::DoorThicknessCm;
	}

	bool IsHidden(const FStageFigure& Figure, float DoorShare, bool bViewKnown, float ViewYaw, const FVector& Eye)
	{
		const auto Off = [&Figure](float Yaw) { return FMath::Abs(FMath::FindDeltaAngleDegrees(Figure.Yaw, Yaw)); };
		if (Figure.Scale <= TinyScale || (IsPerson(Figure.Name) && Figure.Height <= PersonHiddenCm) || (IsHuge(Figure.Name) && Figure.Height <= HugeHiddenCm))
		{
			return true;
		}
		if (bViewKnown && Off(ViewYaw) >= HalfViewDegrees)
		{
			return true;
		}
		if (Figure.Distance > WallCm)
		{
			const bool bWindow = Off(0) < WindowHalfDegrees || Off(90) < WindowHalfDegrees || Off(-90) < WindowHalfDegrees;
			const bool bDoor = (DoorShare > 0.05f && Off(180) < DoorHalfDegrees) || (IsPerson(Figure.Name) && InPorthole(Figure, Eye));
			if (!bWindow && !bDoor)
			{
				return true;  // за глухой стеной, стойкой окна или закрытой дверью
			}
			if (bWindow && !bDoor && IsPerson(Figure.Name) && Figure.Height + PersonTopCm < EyeCm - SillSlope * Figure.Distance)
			{
				return true;  // целиком ниже подоконника
			}
		}
		return false;
	}

}

// Настоящий cutscenes.json: существа ниоткуда не появляются и никуда не исчезают на глазах. Фигура показывается и прячется
// только там, где её не видно: под водой (под полом), вне кадра, за стеной или закрытой дверью (кроме иллюминатора),
// ниже подоконника; видимая фигура не перескакивает. Существо может и рассыпаться на глазах (шаг Crumble, задача 33) —
// рассыпается только оно. Монстр стоит на опоре (план судна — Bridge/ShipHull): на палубе,
// на полу кабины или ниже (поднимается из лужи), у фальшборта — висит на борту, в воде — по грудь; на открытой воде
// не стоит, сквозь палубу, оборудование кормы (ShipHull::SternGear) и открытую дверь не проходит; до финальной стадии (ночи 4)
// он и тень в кабину не входят — не ближе полуширины фигуры к её стенам. Существо так же, только на воде оно стоит на поверхности (не выше); брошенное
// (наклонённое) — падает, его опора не проверяется. Кракен, щупальце и огромная рука растут из воды, а не висят над ней.
// Суженный сценой угол обзора возвращается к обычному, пока сцена ведёт взгляд.
// Кадр известен, когда сцена уже повернула взгляд (одинаково при любом исходном взгляде);
// в событиях внутри вахты игрок смотрит куда угодно. Финальные сцены кончаются экраном концовки, сцены «ночь кончилась
// временем» (SceneTimeUp) и «засов не выдержал» (SceneDoorFail) — чёрным кадром и экраном гибели: их конец не проверяется.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCutsceneArrivalsTest, "Unmoored.Cutscene.Arrivals", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCutsceneArrivalsTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	TSet<FString> Final = { Data->GetNote().AwakeningScene };
	for (const FWatchData& Watch : Data->GetWatches())
	{
		Final.Add(Watch.SceneTimeUp);
		Final.Add(Watch.SceneDoorFail);
	}
	if (!Data->GetWatches().IsEmpty())
	{
		Final.Add(Data->GetWatches().Last().SceneAfter);
		Final.Add(Data->GetWatches().Last().SceneAfterAllHeard);
	}
	// Сцены до финальной стадии (до ночи 4, Final): монстр в них в кабину не входит (задача 32). Стадия сцены — той ночи,
	// в которой она идёт: сцена после дня — уже ночью следующей вахты (UWatchDirector::IsMonsterFinal); пробуждение — до всех.
	const TArray<FWatchData>& Watches = Data->GetWatches();
	int32 FirstFinal = Watches.IndexOfByPredicate([](const FWatchData& Watch) { return Watch.Monster.Final; });
	FirstFinal = FirstFinal == INDEX_NONE ? Watches.Num() : FirstFinal;
	TSet<FString> Early = { Data->GetOpening() };
	for (int32 Index = 0; Index < FirstFinal; ++Index)
	{
		const FWatchData& Watch = Watches[Index];
		if (Watch.Night || Index + 1 < FirstFinal)
		{
			Early.Append({ Watch.SceneAfter, Watch.SceneAfterAllHeard });
		}
		Early.Append({ Watch.SceneTimeUp, Watch.SceneDoorFail, Watch.SceneDone });
		for (const FWatchEventData& Event : Watch.Events)
		{
			Early.Add(Event.Scene);
		}
	}

	const float Step = 0.05f;
	for (const FSceneData& Scene : Data->GetScenes())
	{
		// Два прогона с разным исходным взглядом: где взгляд совпадает, его ведёт сцена.
		UCutsceneSystem* First = NewObject<UCutsceneSystem>();
		UCutsceneSystem* Second = NewObject<UCutsceneSystem>();
		First->Setup(NewObject<UShipState>(), { Scene }, {});
		Second->Setup(NewObject<UShipState>(), { Scene }, {});
		First->Play(Scene.Id, 0, 0);
		Second->Play(Scene.Id, 120, 0);
		TArray<FStageFigure> Before;
		for (const FStageFigure& Figure : First->GetFigures())
		{
			Before.Add(Figure);
			Before.Last().bVisible = false;
		}
		bool bEnded = false;
		bool bViewKnown = false;
		float ViewYaw = 0;
		bool bWasDriven = false;
		float DrivenZoom = 1;
		FVector DrivenEye = FVector::ZeroVector;
		FVector Eye(0, 0, EyeCm);
		for (int32 Frame = 0; !bEnded; ++Frame)
		{
			// Сцена кончилась — взгляд остался там, где она его оставила, а глаза вернулись в центр.
			bEnded = !First->IsPlaying();
			float Yaw = 0;
			float OtherYaw = 0;
			float Pitch = 0;
			const bool bDriven = !bEnded && First->GetView(Yaw, Pitch);
			Eye = FVector(0, 0, EyeCm);
			if (!bEnded)
			{
				bViewKnown = bDriven && Second->GetView(OtherYaw, Pitch) && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, OtherYaw)) < 0.5f;
				ViewYaw = Yaw;
				Eye += bDriven ? First->GetEyeCm() : FVector::ZeroVector;
			}
			// Угол обзора, суженный сценой (шаг Zoom), и глаза, уведённые ею (шаг Walk), возвращаются к обычным, пока сцена
			// ещё ведёт взгляд: иначе они скачут. Пока ведёт, глаза идут, как человек, а не летят.
			if (bWasDriven && !bDriven)
			{
				TestTrue(FString::Printf(TEXT("%s, %.2f s: the view angle is normal when the scene lets the view go"), *Scene.Id, Frame * Step), FMath::IsNearlyEqual(DrivenZoom, 1.f, 0.01f));
				TestTrue(FString::Printf(TEXT("%s, %.2f s: the eyes are back in the middle when the scene lets the view go"), *Scene.Id, Frame * Step), DrivenEye.Size() < 1.f);
			}
			if (bWasDriven && bDriven)
			{
				TestTrue(FString::Printf(TEXT("%s, %.2f s: the eyes walk, they do not fly"), *Scene.Id, Frame * Step),
					FVector::Dist(DrivenEye, First->GetEyeCm()) <= WalkCmPerSecond * Step);
			}
			bWasDriven = bDriven;
			DrivenZoom = First->GetZoom();
			DrivenEye = First->GetEyeCm();
			const TArray<FStageFigure>& Now = First->GetFigures();
			for (int32 Index = 0; Index < Now.Num(); ++Index)
			{
				const FStageFigure& Was = Before[Index];
				const FStageFigure& Is = Now[Index];
				const FString Where = FString::Printf(TEXT("%s, %.2f s, %s"), *Scene.Id, Frame * Step, *Is.Name);
				const bool bSupported = (IsWhisper(Is.Name) || (IsCreature(Is.Name) && FMath::Abs(Is.Pitch) <= TiltedDegrees)) && Is.Height > PersonHiddenCm;
				if (Is.bVisible && (bSupported || (IsHuge(Is.Name) && Is.Height > HugeHiddenCm)))
				{
					const FString Missing = IsHuge(Is.Name) ? HugeSupport(Is) : IsCreature(Is.Name) ? CreatureSupport(Is) : Support(Is);
					TestTrue(Where + TEXT(": ") + (Missing.IsEmpty() ? FString(TEXT("stands on support")) : Missing), Missing.IsEmpty());
				}
				if (Is.bVisible && IsPerson(Is.Name) && Is.Height > PersonHiddenCm)
				{
					TestTrue(FString::Printf(TEXT("%s: does not walk through the open door (door %.2f open)"), *Where, First->GetDoorShare()), ClearOfDoor(Is, First->GetDoorShare()));
				}
				if (Is.bVisible && IsWhisper(Is.Name) && Early.Contains(Scene.Id))
				{
					TestTrue(FString::Printf(TEXT("%s: stays outside the cabin before the final stage (%.0f cm from its walls)"), *Where, ShipHull::FromCabin(Place(Is))),
						ShipHull::FromCabin(Place(Is)) >= BodyHalfCm);
				}
				if (IsExempt(Is.Name) || (bEnded && Final.Contains(Scene.Id)))
				{
					continue;
				}
				if (Is.Crumble > 0)
				{
					TestTrue(Where + TEXT(": only the creature crumbles (its body falls to ash, others would just vanish)"), IsCreature(Is.Name));
				}
				if (Is.bVisible && !Was.bVisible)
				{
					TestTrue(Where + TEXT(": appears where it cannot be seen"), IsHidden(Is, First->GetDoorShare(), bViewKnown, ViewYaw, Eye));
				}
				else if (!Is.bVisible && Was.bVisible && Was.Crumble < CrumbledShare)
				{
					TestTrue(Where + TEXT(": disappears where it cannot be seen"), IsHidden(Was, First->GetDoorShare(), bViewKnown, ViewYaw, Eye));
				}
				else if (Is.bVisible && FVector::Dist(Place(Is), Place(Was)) > JumpCm)
				{
					TestTrue(Where + TEXT(": jumps only where it cannot be seen"), IsHidden(Is, First->GetDoorShare(), bViewKnown, ViewYaw, Eye) && IsHidden(Was, First->GetDoorShare(), bViewKnown, ViewYaw, Eye));
				}
			}
			Before = Now;
			First->Advance(Step);
			Second->Advance(Step);
		}
	}
	return true;
}

#endif
