#include "Cutscene/CutsceneSystem.h"
#include "Misc/AutomationTest.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

// Эффекты сцены: толчок сразу в полную силу и затихает к концу шага; качка, как лампа, меняется от прежней;
// лампа мигает и частицы сыплются только в своём шаге; наклон фигуры меняется от прежнего за шаг; угол обзора сужается
// плавно, как лампа; разовый звук — в списке сцены с начала своего шага, и каждый новый показ сцены считается.
// Пробуждение: веки, мутность и подача взгляда вперёд меняются от прежних; разовый звук — один раз в начале своего шага.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCutsceneEffectsTest, "Unmoored.Cutscene.Effects", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCutsceneEffectsTest::RunTest(const FString& Parameters)
{
	const auto MakeStep = [](float At, ESceneAction Do, float Seconds, float Value, const TCHAR* Target = TEXT(""))
	{
		FSceneStep Step;
		Step.At = At;
		Step.Do = Do;
		Step.Seconds = Seconds;
		Step.Value = Value;
		Step.Target = Target;
		return Step;
	};
	FSceneStep Stand = MakeStep(0, ESceneAction::Figure, 0, 0, TEXT("creature"));
	Stand.Distance = Stand.ToDistance = 200;
	FSceneStep Fall = MakeStep(1, ESceneAction::Figure, 2, 0, TEXT("creature"));
	Fall.Distance = Fall.ToDistance = 200;
	Fall.Pitch = 80;
	FSceneStep Spray = MakeStep(1, ESceneAction::Particles, 1, 0, TEXT("spray"));
	Spray.Yaw = 90;
	Spray.Distance = 400;

	FSceneData Scene;
	Scene.Id = TEXT("effects");
	Scene.Blocking = true;
	Scene.Steps = { MakeStep(0, ESceneAction::Shake, 1, 2), MakeStep(0, ESceneAction::Sway, 2, 4), MakeStep(2, ESceneAction::Flicker, 1, 0),
		Spray, Stand, Fall, MakeStep(5, ESceneAction::Lamp, 0, 1), MakeStep(0, ESceneAction::Zoom, 2, 0.5f), MakeStep(1, ESceneAction::Sound, 0, 0.6f, TEXT("splash")) };

	UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
	Cutscene->Setup(NewObject<UShipState>(), { Scene }, {});
	const auto Run = [&Cutscene](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / 0.05f); ++Index)
		{
			Cutscene->Advance(0.05f);
		}
	};

	// Шаги со сглаживанием (SmoothStep): на четверти шага пройдено 0,156, на трёх четвертях — 0,844.
	TestTrue(TEXT("The scene plays"), Cutscene->Play(TEXT("effects")));
	TestEqual(TEXT("A blow shakes the frame at full strength at once"), Cutscene->GetShake(), 2.f, 0.01f);
	Run(0.5f);
	TestEqual(TEXT("Halfway through the step the shake is a quarter"), Cutscene->GetShake(), 0.5f, 0.05f);
	TestEqual(TEXT("The sway grows smoothly"), Cutscene->GetSway(), 0.625f, 0.1f);
	TestFalse(TEXT("The lamp does not flicker before its step"), Cutscene->IsFlickering());
	TestTrue(TEXT("No particles before their step"), Cutscene->GetEmitters().IsEmpty());
	TestEqual(TEXT("The figure stands upright"), Cutscene->GetFigures()[0].Pitch, 0.f, 0.01f);
	TestEqual(TEXT("The view angle narrows smoothly"), Cutscene->GetZoom(), 0.922f, 0.01f);
	TestTrue(TEXT("No sound before its step"), Cutscene->GetSounds().IsEmpty());
	TestEqual(TEXT("The scene is counted once it plays"), Cutscene->GetPlays(), 1);

	Run(1.f);
	TestEqual(TEXT("The shake has calmed down"), Cutscene->GetShake(), 0.f, 0.001f);
	TestEqual(TEXT("The sway keeps growing"), Cutscene->GetSway(), 3.375f, 0.1f);
	TestEqual(TEXT("Spray falls during its step"), Cutscene->GetEmitters().Num(), 1);
	if (Cutscene->GetEmitters().Num() == 1)
	{
		const FStageEmitter& Emitter = Cutscene->GetEmitters()[0];
		TestTrue(TEXT("The particles are where the step says"), Emitter.Kind == TEXT("spray") && Emitter.Yaw == 90 && Emitter.Distance == 400);
		TestEqual(TEXT("Value 0 is the usual rate"), Emitter.Rate, 1.f);
	}
	TestEqual(TEXT("A quarter into its step the figure tilts from upright"), Cutscene->GetFigures()[0].Pitch, 12.5f, 1.f);
	TestEqual(TEXT("The sound has started"), Cutscene->GetSounds().Num(), 1);
	if (Cutscene->GetSounds().Num() == 1)
	{
		TestTrue(TEXT("The sound is what the step says"), Cutscene->GetSounds()[0].Id == TEXT("splash") && FMath::IsNearlyEqual(Cutscene->GetSounds()[0].Share, 0.6f));
	}

	Run(1.f);
	TestTrue(TEXT("The lamp flickers during its step"), Cutscene->IsFlickering());
	TestTrue(TEXT("The particles have stopped"), Cutscene->GetEmitters().IsEmpty());
	TestEqual(TEXT("The sway holds its swing"), Cutscene->GetSway(), 4.f, 0.01f);
	TestEqual(TEXT("Three quarters into its step the figure has almost fallen back"), Cutscene->GetFigures()[0].Pitch, 67.5f, 1.f);

	Run(1.f);
	TestFalse(TEXT("The flicker ends with its step"), Cutscene->IsFlickering());
	TestEqual(TEXT("At the end of the step the figure is tilted fully"), Cutscene->GetFigures()[0].Pitch, 80.f, 0.01f);
	TestEqual(TEXT("The view angle holds"), Cutscene->GetZoom(), 0.5f, 0.001f);
	TestEqual(TEXT("One sound, once"), Cutscene->GetSounds().Num(), 1);
	Cutscene->Play(TEXT("effects"));
	TestEqual(TEXT("Played again — counted again"), Cutscene->GetPlays(), 2);
	TestTrue(TEXT("Played again — no sounds yet"), Cutscene->GetSounds().IsEmpty());

	// Пробуждение: веки и мутность, как лампа, меняются от прежних; глаза идут шагами; разовый звук звучит один раз,
	// когда начался его шаг, и новая сцена начинает их список заново.
	FSceneStep Splash = MakeStep(1.5f, ESceneAction::Sound, 0, 0, TEXT("splash"));
	Splash.Yaw = 180;
	Splash.Distance = 600;
	FSceneStep Walk = MakeStep(0, ESceneAction::Walk, 2, 2);
	Walk.Yaw = 180;
	Walk.Distance = 100;
	FSceneData Wake;
	Wake.Id = TEXT("wake");
	Wake.Blocking = true;
	Wake.Steps = { MakeStep(0, ESceneAction::Lids, 0, 0), MakeStep(1, ESceneAction::Lids, 2, 1), MakeStep(0, ESceneAction::Blur, 0, 1),
		MakeStep(2, ESceneAction::Blur, 1, 0), Walk, MakeStep(0.5f, ESceneAction::Sound, 0, 0, TEXT("gasp")),
		Splash, MakeStep(4, ESceneAction::Lamp, 0, 1) };
	Cutscene = NewObject<UCutsceneSystem>();
	Cutscene->Setup(NewObject<UShipState>(), { Wake }, {});
	TestEqual(TEXT("Without a scene the eyes are open"), Cutscene->GetLidsShare(), 1.f);
	TestTrue(TEXT("The wake scene plays"), Cutscene->Play(TEXT("wake")));
	const int32 Plays = Cutscene->GetPlays();
	TestEqual(TEXT("The eyes are shut at once"), Cutscene->GetLidsShare(), 0.f);
	TestEqual(TEXT("The frame is murky at once"), Cutscene->GetBlurShare(), 1.f);
	TestTrue(TEXT("No sound before its step"), Cutscene->GetSounds().IsEmpty());

	Run(1.f);
	TestEqual(TEXT("Halfway through its step the eyes have walked half the way"), float(Cutscene->GetEyeCm().X), -50.f, 0.5f);
	TestEqual(TEXT("Halfway through two steps one foot is down"), Cutscene->GetStepPhase(), 1.f, 0.01f);
	TestEqual(TEXT("The lids have not opened before their step"), Cutscene->GetLidsShare(), 0.f, 0.01f);
	TestEqual(TEXT("The gasp has sounded"), Cutscene->GetSounds().Num(), 1);

	Run(1.f);
	TestEqual(TEXT("Halfway through their step the lids are half open"), Cutscene->GetLidsShare(), 0.5f, 0.01f);
	TestEqual(TEXT("The blur holds until its step"), Cutscene->GetBlurShare(), 1.f, 0.01f);
	TestTrue(TEXT("The eyes have walked all the way"), Cutscene->GetEyeCm().Equals(FVector(-100, 0, 0), 0.01f));
	TestEqual(TEXT("Both steps are done: the feet are together"), Cutscene->GetStepPhase(), 2.f, 0.01f);
	TestEqual(TEXT("The splash has sounded too"), Cutscene->GetSounds().Num(), 2);
	if (Cutscene->GetSounds().Num() == 2)
	{
		const FStageSound& Sound = Cutscene->GetSounds()[1];
		TestTrue(TEXT("The sound is where its step says"), Sound.Id == TEXT("splash") && Sound.Yaw == 180 && Sound.Distance == 600);
	}

	Run(1.f);
	TestEqual(TEXT("The lids are open"), Cutscene->GetLidsShare(), 1.f, 0.01f);
	TestEqual(TEXT("The frame is sharp again"), Cutscene->GetBlurShare(), 0.f, 0.01f);
	TestEqual(TEXT("Each sound sounds once"), Cutscene->GetSounds().Num(), 2);

	TestTrue(TEXT("The wake scene plays again"), Cutscene->Play(TEXT("wake")));
	TestEqual(TEXT("A new scene is counted"), Cutscene->GetPlays(), Plays + 1);
	TestTrue(TEXT("A new scene starts its sounds anew"), Cutscene->GetSounds().IsEmpty());
	Cutscene->Stop();
	TestTrue(TEXT("Without a scene the eyes are open, sharp and in the middle"),
		Cutscene->GetLidsShare() == 1.f && Cutscene->GetBlurShare() == 0.f && Cutscene->GetEyeCm().IsZero() && Cutscene->GetStepPhase() == 0.f);
	return true;
}

#endif
