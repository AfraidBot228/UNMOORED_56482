#include "Misc/AutomationTest.h"
#include "Sound/SoundSpace.h"

#if WITH_DEV_AUTOMATION_TESTS

// Направление звука в наушниках: слева, справа, сзади, близко или далеко — и при повороте головы.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSoundSpaceTest, "Unmoored.Sound.Space", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSoundSpaceTest::RunTest(const FString& Parameters)
{
	const FVector Head(0, 0, 150);
	const float NearCm = 300;
	const float FarGain = 0.25f;

	// Впереди — оба уха поровну, без задержки и без глухости.
	const FEarMix Ahead = PlaceSound(Head, 0, Head + FVector(200, 0, 0), NearCm, FarGain);
	TestTrue(TEXT("A sound ahead is even in both ears"), Ahead.Gain[0] == Ahead.Gain[1] && Ahead.Delay[0] == 0 && Ahead.Delay[1] == 0);
	TestEqual(TEXT("A sound ahead is not muffled"), Ahead.Behind, 0.f);

	// Справа (ось Y — к правому уху): правое громче, левое позже и в тени головы.
	const FEarMix Right = PlaceSound(Head, 0, Head + FVector(0, 200, 0), NearCm, FarGain);
	TestTrue(TEXT("A sound on the right is louder in the right ear"), Right.Gain[1] > Right.Gain[0]);
	TestTrue(TEXT("The left ear hears it later"), Right.Delay[0] > 0.0005f && Right.Delay[1] == 0);
	TestTrue(TEXT("The head shades the left ear"), Right.Shade[0] > 0.99f && Right.Shade[1] == 0);

	// Голова повернулась на 180°: тот же звук — слева.
	const FEarMix Turned = PlaceSound(Head, 180, Head + FVector(0, 200, 0), NearCm, FarGain);
	TestTrue(TEXT("Turned around, the sound is on the left"), Turned.Gain[0] > Turned.Gain[1] && Turned.Delay[1] > 0.0005f);
	const FEarMix Quarter = PlaceSound(Head, 90, Head + FVector(0, 200, 0), NearCm, FarGain);
	TestTrue(TEXT("Facing it, the sound is ahead again"), FMath::IsNearlyEqual(Quarter.Gain[0], Quarter.Gain[1], 0.001f) && Quarter.Behind == 0);

	// За спиной — уши поровну, но глуше.
	const FEarMix Back = PlaceSound(Head, 0, Head + FVector(-200, 0, 0), NearCm, FarGain);
	TestTrue(TEXT("A sound behind is muffled"), Back.Behind > 0.99f);
	TestTrue(TEXT("A sound behind is even in both ears"), FMath::IsNearlyEqual(Back.Gain[0], Back.Gain[1], 0.001f));

	// Сверху (лампа) — посередине.
	const FEarMix Above = PlaceSound(Head, 0, Head + FVector(0, 1, 100), NearCm, FarGain);
	TestTrue(TEXT("A sound above is in the middle"), FMath::IsNearlyEqual(Above.Gain[0], Above.Gain[1], 0.01f) && Above.Behind == 0);

	// Близко — во всю громкость (не громче), дальше — тише, далеко — не тише FarGain.
	TestEqual(TEXT("Near, a sound is at full level"), PlaceSound(Head, 0, Head + FVector(50, 0, 0), NearCm, FarGain).Gain[0], 1.f);
	TestEqual(TEXT("Twice as far as NearCm, it is half as loud"), PlaceSound(Head, 0, Head + FVector(600, 0, 0), NearCm, FarGain).Gain[0], 0.5f);
	TestEqual(TEXT("Far away, it stays audible"), PlaceSound(Head, 0, Head + FVector(5000, 0, 0), NearCm, FarGain).Gain[0], FarGain);
	const FEarMix Inside = PlaceSound(Head, 0, Head, NearCm, FarGain);
	TestTrue(TEXT("At the head, a sound is in the middle"), Inside.Gain[0] == 1 && Inside.Gain[1] == 1);
	return true;
}

#endif
