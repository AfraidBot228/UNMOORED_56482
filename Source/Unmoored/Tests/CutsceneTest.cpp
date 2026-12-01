#include "Cutscene/CutsceneSystem.h"
#include "Misc/AutomationTest.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	FSceneStep MakeStep(float At, ESceneAction Do, const TCHAR* Target = TEXT(""), float Seconds = 0, float Value = 0)
	{
		FSceneStep Step;
		Step.At = At;
		Step.Do = Do;
		Step.Target = Target;
		Step.Seconds = Seconds;
		Step.Value = Value;
		return Step;
	}
}

// Сцены: таймлайн шагов. Взгляд поворачивается от того места, куда игрок смотрел; фигура идёт из точки в точку;
// лампа, реплика, разбитое окно; сцена, забиравшая управление, по окончании сообщает об этом один раз.
// События внутри вахты начинаются по её часам (с начала вахты или по времени хода), один раз за вахту, и снова, если
// вахту начали заново; пока рядом монстр, событие ждёт.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCutsceneTest, "Unmoored.Cutscene.Timeline", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCutsceneTest::RunTest(const FString& Parameters)
{
	const float Tolerance = 0.5f;

	// Сцена на 3 секунды: взгляд вправо за 2 секунды, лампа гаснет за секунду, фигура идёт со 100 до 200 см
	// почти с первой по третью секунду, реплика с первой секунды, на второй разбивается окно справа.
	FSceneData Scene;
	Scene.Id = TEXT("scene");
	Scene.Blocking = true;
	FSceneStep Look = MakeStep(0, ESceneAction::Look, TEXT(""), 2);
	Look.Yaw = 90;
	FSceneStep Figure = MakeStep(0.95f, ESceneAction::Figure, TEXT("monster"), 2);
	Figure.Yaw = 90;
	Figure.ToYaw = 90;
	Figure.Distance = 100;
	Figure.ToDistance = 200;
	FSceneStep Line = MakeStep(1, ESceneAction::Text, TEXT("WHO"), 0.8f);
	Line.Text = TEXT("HELLO");
	FSceneStep Window = MakeStep(2, ESceneAction::Window);
	Window.Yaw = 90;
	Scene.Steps = { Figure, Look, MakeStep(0, ESceneAction::Lamp, TEXT(""), 1, 0), Line, Window };

	// Событие внутри вахты: через 2 секунды после её начала, на секунду гасит лампу.
	FSceneData Event;
	Event.Id = TEXT("event");
	Event.Steps = { MakeStep(0, ESceneAction::Lamp, TEXT(""), 1, 0) };
	FWatchData Watch;
	Watch.Events = { { 2, TEXT("event") } };

	UShipState* Ship = NewObject<UShipState>();
	UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
	Cutscene->Setup(Ship, { Scene, Event }, { Watch });
	int32 Finished = 0;
	Cutscene->OnFinished.AddLambda([&Finished]() { ++Finished; });
	const auto Run = [Cutscene](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / 0.1f); ++Index)
		{
			Cutscene->Advance(0.1f);
		}
	};
	const auto FindFigure = [Cutscene]() { return Cutscene->GetFigures().FindByPredicate([](const FStageFigure& Each) { return Each.Name == TEXT("monster"); }); };

	// 1. Неизвестная сцена не начинается. Фигуры всех сцен известны заранее и спрятаны.
	TestFalse(TEXT("An unknown scene does not play"), Cutscene->Play(TEXT("nothing")));
	TestNotNull(TEXT("Figures of all scenes are known from the start"), FindFigure());
	TestFalse(TEXT("Figures are hidden outside a scene"), FindFigure()->bVisible);

	// 2. Середина сцены: взгляд на полпути, лампа погасла, фигура видна и идёт, реплика звучит.
	TestTrue(TEXT("A known scene plays"), Cutscene->Play(TEXT("scene"), 0, -10));
	TestTrue(TEXT("This scene takes the control"), Cutscene->IsBlocking());
	Run(1);
	float Yaw = 0;
	float Pitch = 0;
	TestTrue(TEXT("The scene drives the view"), Cutscene->GetView(Yaw, Pitch));
	TestEqual(TEXT("The view turns from where the player looked"), Yaw, 45.f, 2.f);
	TestEqual(TEXT("The lamp is out"), Cutscene->GetLampShare(), 0.f, 0.05f);
	TestTrue(TEXT("The figure appears with its step"), FindFigure()->bVisible);
	Run(0.5f);
	TestEqual(TEXT("The line is shown"), Cutscene->GetText(), FString(TEXT("HELLO")));
	Run(0.5f);
	TestEqual(TEXT("The figure is halfway"), FindFigure()->Distance, 150.f, 5.f);
	TestTrue(TEXT("The line is over"), Cutscene->GetText().IsEmpty());

	// 3. Конец: всё как вне сцены, кроме разбитого окна; об окончании сказано один раз.
	Run(1.2f);
	TestFalse(TEXT("The scene is over"), Cutscene->IsPlaying());
	TestEqual(TEXT("The end is reported once"), Finished, 1);
	TestFalse(TEXT("Figures are hidden after the scene"), FindFigure()->bVisible);
	TestEqual(TEXT("The lamp is back"), Cutscene->GetLampShare(), 1.f, 0.01f);
	TestTrue(TEXT("The broken window stays broken"), Cutscene->IsWindowBroken(90));
	TestFalse(TEXT("Other windows are whole"), Cutscene->IsWindowBroken(0));
	TestFalse(TEXT("Outside a scene the view is the player's"), Cutscene->GetView(Yaw, Pitch));

	// 4. Событие внутри вахты: по её времени, игрок не теряет управление; один раз — и снова, если вахту начать заново.
	Ship->StartWatch(50, {}, {}, 0);
	Run(1.9f);
	TestFalse(TEXT("The event waits for its time"), Cutscene->IsPlaying());
	Run(0.2f);
	TestTrue(TEXT("The event plays at its time"), Cutscene->IsPlaying());
	TestFalse(TEXT("The event does not take the control"), Cutscene->IsBlocking());
	Run(3);
	TestFalse(TEXT("The event plays once"), Cutscene->IsPlaying());
	Ship->StartWatch(50, {}, {}, 0);
	Run(2.1f);
	TestTrue(TEXT("A restarted watch plays its event again"), Cutscene->IsPlaying());
	TestEqual(TEXT("Events do not report the end"), Finished, 1);

	// 4б. Часы событий. Пока рядом монстр, событие ждёт. Часы вахты идут и пока играет другое событие: следующее
	// начинается сразу за ним, а не позже на его длину. Время хода идёт, только пока судно на ходу.
	FWatchData Voyage;
	Voyage.Events = { { 1, TEXT("event") }, { 2, TEXT("event") }, { 0.5f, TEXT("event"), EEventClock::Underway } };
	UShipState* Boat = NewObject<UShipState>();
	UCutsceneSystem* Timed = NewObject<UCutsceneSystem>();
	Timed->Setup(Boat, { Event }, { Voyage });
	const auto RunTimed = [Timed](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / 0.1f); ++Index)
		{
			Timed->Advance(0.1f);
		}
	};
	Boat->StartWatch(50, {}, {}, 0);
	Boat->SetMonsterNear(true);
	RunTimed(1.2f);
	TestFalse(TEXT("An event waits while the monster is near"), Timed->IsPlaying());
	Boat->SetMonsterNear(false);
	RunTimed(0.1f);
	TestTrue(TEXT("The event plays once the monster is gone"), Timed->IsPlaying());
	RunTimed(1.2f);  // первое кончилось на 2,3 с, второе ждало с 2 с
	TestTrue(TEXT("The watch clock runs while an event plays"), Timed->IsPlaying());
	RunTimed(2);
	TestFalse(TEXT("The voyage event waits for the ship to move"), Timed->IsPlaying());
	Boat->SetUnderway(true);
	RunTimed(0.6f);
	TestTrue(TEXT("The voyage event plays after its time under way"), Timed->IsPlaying());

	// 5. Финал: с шага Choice открыт выбор, с шага Free управление и взгляд у игрока; Stop прерывает сцену без сообщения.
	FSceneData Finale;
	Finale.Id = TEXT("finale");
	Finale.Blocking = true;
	FSceneStep TurnBack = MakeStep(0, ESceneAction::Look, TEXT(""), 1);
	TurnBack.Yaw = 180;
	Finale.Steps = { TurnBack, MakeStep(1, ESceneAction::Choice), MakeStep(1.5f, ESceneAction::Free), MakeStep(100, ESceneAction::Lamp, TEXT(""), 0, 1) };
	UCutsceneSystem* Final = NewObject<UCutsceneSystem>();
	Final->Setup(NewObject<UShipState>(), { Finale }, {});
	int32 FinalEnds = 0;
	Final->OnFinished.AddLambda([&FinalEnds]() { ++FinalEnds; });
	Final->Play(TEXT("finale"));
	TestTrue(TEXT("The finale holds the control at first"), Final->IsBlocking());
	TestFalse(TEXT("The choice is closed at first"), Final->IsChoiceOpen());
	for (int32 Index = 0; Index < 12; ++Index)
	{
		Final->Advance(0.1f);
	}
	TestTrue(TEXT("The choice opens with its step"), Final->IsChoiceOpen());
	TestTrue(TEXT("Before the free step the control is still held"), Final->IsBlocking());
	for (int32 Index = 0; Index < 5; ++Index)
	{
		Final->Advance(0.1f);
	}
	TestFalse(TEXT("After the free step the player has the control"), Final->IsBlocking());
	TestFalse(TEXT("After the free step the view is the player's"), Final->GetView(Yaw, Pitch));
	Final->Stop();
	TestFalse(TEXT("A stopped scene is over"), Final->IsPlaying());
	TestEqual(TEXT("A stopped scene does not report the end"), FinalEnds, 0);
	return true;
}

#endif
