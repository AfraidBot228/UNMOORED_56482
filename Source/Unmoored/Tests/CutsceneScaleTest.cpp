#include "Cutscene/CutsceneSystem.h"
#include "Misc/AutomationTest.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

// Масштаб фигуры (Value шага) меняется от прежнего за шаг, как лампа: так кракен в сцене 10 вырастает из существа.
// Фигура, которая появляется этим шагом, сразу в своём масштабе; Value 0 — масштаб 1.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCutsceneScaleTest, "Unmoored.Cutscene.Scale", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCutsceneScaleTest::RunTest(const FString& Parameters)
{
	// Кракен появляется маленьким (0,1) и за 2 секунды вырастает до 1; рядом монстр без масштаба.
	const auto MakeFigure = [](float At, const TCHAR* Target, float Seconds, float Value)
	{
		FSceneStep Step;
		Step.At = At;
		Step.Do = ESceneAction::Figure;
		Step.Target = Target;
		Step.Seconds = Seconds;
		Step.Value = Value;
		Step.Distance = Step.ToDistance = 500;
		return Step;
	};
	FSceneData Scene;
	Scene.Id = TEXT("grow");
	Scene.Blocking = true;
	Scene.Steps = { MakeFigure(0, TEXT("kraken"), 0, 0.1f), MakeFigure(0, TEXT("kraken"), 2, 1), MakeFigure(0, TEXT("monster"), 1, 0) };

	UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
	Cutscene->Setup(NewObject<UShipState>(), { Scene }, {});
	const auto Find = [Cutscene](const TCHAR* Name) { return Cutscene->GetFigures().FindByPredicate([Name](const FStageFigure& Each) { return Each.Name == Name; }); };
	const auto Run = [Cutscene](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / 0.1f); ++Index)
		{
			Cutscene->Advance(0.1f);
		}
	};

	TestTrue(TEXT("The scene plays"), Cutscene->Play(TEXT("grow")));
	Run(0.1f);
	TestEqual(TEXT("The kraken appears small"), Find(TEXT("kraken"))->Scale, 0.1f, 0.06f);
	TestEqual(TEXT("A figure without Value has scale 1"), Find(TEXT("monster"))->Scale, 1.f, 0.001f);
	Run(0.9f);
	TestEqual(TEXT("Halfway the kraken has grown halfway"), Find(TEXT("kraken"))->Scale, 0.55f, 0.06f);
	Run(1.f);
	TestEqual(TEXT("At the end of the step it is full size"), Find(TEXT("kraken"))->Scale, 1.f, 0.01f);
	return true;
}

#endif
