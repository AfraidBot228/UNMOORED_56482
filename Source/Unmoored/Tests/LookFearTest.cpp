#include "Bridge/BridgePawn.h"
#include "Bridge/PhaseLight.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Страх в кадре на настоящем look.json: без монстра его нет, перед приходом он едва растёт, с подходом и шумом — только
// растёт и не выходит за 1;
// кадр и лампа меняются плавно (12+), лампа при монстре садится, но не гаснет.
// Упал на числах — править look.json, а не тест.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLookFearTest, "Unmoored.Look.Fear", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FLookFearTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FLookData& Look = Data->GetLook();

	TestEqual(TEXT("No monster, no fear"), FearTarget(Look, false, false, 0.9f), 0.f);
	TestEqual(TEXT("The monster comes: the approach share"), FearTarget(Look, true, false, 0.f), Look.FearApproach);
	TestEqual(TEXT("It listens in silence: the listen share"), FearTarget(Look, false, true, 0.f), Look.FearListen);
	TestEqual(TEXT("Noise at the limit: full fear"), FearTarget(Look, false, true, 1.f), 1.f);
	TestEqual(TEXT("Noise over the limit does not go over 1"), FearTarget(Look, false, true, 3.f), 1.f);
	TestTrue(TEXT("Fear grows from approach to listening"), Look.FearApproach > 0 && Look.FearListen >= Look.FearApproach && Look.FearListen < 1);
	TestEqual(TEXT("Before the visit fear grows with the dread"), FearTarget(Look, false, false, 0.f, 0.5f), Look.FearDread * 0.5f);
	TestTrue(TEXT("The dread is quieter than the visit itself"), Look.FearDread >= 0 && Look.FearDread <= Look.FearApproach);
	TestTrue(TEXT("Before the visit the lamp only starts to sag"), Look.LampDreadShare >= 0 && Look.LampDreadShare < 1);
	float Last = 0;
	for (int32 Step = 0; Step <= 10; ++Step)
	{
		const float Now = FearTarget(Look, false, true, Step / 10.f);
		TestTrue(TEXT("More noise never means less fear"), Now >= Last);
		Last = Now;
	}

	// Задача 24: подход нагнетает от предвестия к своему пределу; ушёл — разрядка дольше нарастания, за 5–10 секунд;
	// кадр бьётся в такт сердцу едва заметно.
	TestEqual(TEXT("The approach starts where the dread ended"), FearTarget(Look, true, false, 0.f, 0.f, 0.f), Look.FearDread);
	TestTrue(TEXT("Halfway through the approach the fear is between"), FearTarget(Look, true, false, 0.f, 0.f, 0.5f) > Look.FearDread
		&& FearTarget(Look, true, false, 0.f, 0.f, 0.5f) < Look.FearApproach);
	TestTrue(TEXT("The fear releases slower than it grows, in 5 to 10 seconds"), Look.FearReleaseSeconds >= Look.FearRampSeconds
		&& Look.FearReleaseSeconds >= 5 && Look.FearReleaseSeconds <= 10);
	TestTrue(TEXT("The heartbeat darkens the corners only a little"), Look.HeartVignette >= 0 && Look.HeartVignette <= 0.25f);
	TestTrue(TEXT("The frame changes slowly enough for 12+"), Look.FearRampSeconds >= 0.5f);
	TestTrue(TEXT("The lamp sags slowly enough for 12+"), Look.LampSagSeconds >= 0.5f);
	TestTrue(TEXT("The sagged lamp is dimmer but stays on"), Look.LampSagShare > 0.2f && Look.LampSagShare < 1);
	TestTrue(TEXT("Fear does not wash the colour out completely"), Look.FearDesaturate >= 0 && Look.FearDesaturate < 1);

	// Задача 39: он появился — кадр темнеет заметно и плавно, но не в черноту: его видно; закинул руку на поручень — кадр
	// возвращается, не рывком.
	TestTrue(TEXT("The monster darkens the frame"), Look.DimExposure < 0 && Look.DimVignette >= 0);
	TestTrue(TEXT("...not into black: he stays visible"), Look.DimExposure >= -1.f && Look.DimVignette <= 0.5f);
	TestTrue(TEXT("The frame darkens slowly enough for 12+"), Look.DimSeconds >= 1.f);
	TestTrue(TEXT("...and comes back in 3 to 10 seconds"), Look.DimReleaseSeconds >= 3 && Look.DimReleaseSeconds <= 10);

	// Обучение: герой оглядывается туда, где он был, и возвращает взгляд — плавно, как человек, ровно туда, откуда смотрел.
	const float Turn = 180 / Look.LookBackDegreesPerSecond;  // самый дальний поворот — к двери за спиной
	const float Hold = Look.LookBackHoldSeconds;
	TestEqual(TEXT("The look back starts where the player looked"), ABridgePawn::GetLookBackShare(0, Turn, Hold), 0.f);
	TestEqual(TEXT("...stays on the place where he was"), ABridgePawn::GetLookBackShare(Turn + Hold / 2, Turn, Hold), 1.f);
	TestEqual(TEXT("...and ends where the player looked"), ABridgePawn::GetLookBackShare(2 * Turn + Hold, Turn, Hold), 0.f);
	float Fastest = 0;
	float LastShare = 0;
	for (float Time = 0; Time <= 2 * Turn + Hold; Time += 1.f / 60)
	{
		const float Share = ABridgePawn::GetLookBackShare(Time, Turn, Hold);
		Fastest = FMath::Max(Fastest, FMath::Abs(Share - LastShare) * 180 * 60);
		LastShare = Share;
	}
	TestTrue(TEXT("The look back turns like a person, not a whip (under 300 degrees a second)"), Fastest > 0 && Fastest < 300);
	TestTrue(TEXT("The look back is a glance: 0.5 to 3 seconds there"), Hold >= 0.5f && Hold <= 3);
	TestTrue(TEXT("...out of the window, not at the ceiling or the floor"), Look.LookBackPitchDegrees >= -20 && Look.LookBackPitchDegrees <= 5);
	return true;
}

#endif
