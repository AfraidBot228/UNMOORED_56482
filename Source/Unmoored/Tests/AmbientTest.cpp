#include "Bridge/Ambient.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Живой фон на настоящих look.json и sea.json: подвешенное качается вслед за морем, позже и сильнее; огни в море
// разгораются и гаснут плавно; экраны дышат яркостью неглубоко и без мигания (12+); вещь на воде поднимается и
// кренится по наклону воды. Упал на числах — править JSON, а не тест.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAmbientTest, "Unmoored.Look.Ambient", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAmbientTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FSeaData& Sea = Data->GetSea();
	const FLookData& Look = Data->GetLook();

	// Качание: в Gain раз сильнее качки и на LagSeconds позже; куртка — только с борта на борт.
	const float Quarter = Sea.RollSeconds / 4;
	TestEqual(TEXT("A hanging thing leans with the roll, Gain times as far"), float(HangSway(Sea, Quarter + 0.5f, 3, 0.5f).Roll), 3 * Sea.RollDegrees, 1e-3f);
	TestEqual(TEXT("It lags behind the sea"), float(HangSway(Sea, 0.5f, 3, 0.5f).Roll), 0.f, 1e-3f);
	TestEqual(TEXT("Roll only: no pitch"), float(HangSway(Sea, Sea.PitchSeconds / 4, 2, 0, true).Pitch), 0.f);
	float Widest = 0;
	for (int32 Step = 0; Step < 6000; ++Step)
	{
		const FRotator Sway = HangSway(Sea, Step * 0.05f, 4, 0.6f);
		Widest = FMath::Max(Widest, float(FMath::Max(FMath::Abs(Sway.Pitch), FMath::Abs(Sway.Roll))));
	}
	TestTrue(TEXT("The swing stays within Gain times the sea"), Widest <= 4 * FMath::Max(Sea.RollDegrees, Sea.PitchDegrees) + 1e-3f);
	TestTrue(TEXT("The lamps do swing"), Widest > 1.f);

	// Огонь: горит долю периода и меняется не быстрее, чем за время разгорания.
	const float Period = 3.f;
	const float Ramp = 0.25f;
	float Lit = 0;
	float Steepest = 0;
	float Before = BlinkShare(0, Period, 0.3f, Ramp);
	for (int32 Frame = 1; Frame <= 120 * 30; ++Frame)
	{
		const float Share = BlinkShare(Frame / 120.f, Period, 0.3f, Ramp);
		TestTrue(TEXT("Blink share stays within 0..1"), Share >= 0 && Share <= 1);
		Lit += Share / 120.f;
		Steepest = FMath::Max(Steepest, FMath::Abs(Share - Before));
		Before = Share;
	}
	TestEqual(TEXT("The light burns its share of the period"), Lit / 30.f, 0.3f, 0.02f);
	TestTrue(TEXT("It never jumps: no flash"), Steepest <= (1 / 120.f) / Ramp + 1e-3f);

	// Экран: не тусклее 1 − глубина ночью, глубина неглубокая, за кадр почти не меняется — дыхание, а не мигание.
	TestTrue(TEXT("Screens shimmer only a little"), Look.ScreenShimmerNight > 0 && Look.ScreenShimmerNight <= 0.15f && Look.ScreenShimmerDay <= Look.ScreenShimmerNight);
	float Dimmest = 1;
	float Fastest = 0;
	Before = ScreenShimmer(0, Look.ScreenShimmerNight);
	for (int32 Frame = 1; Frame <= 120 * 60; ++Frame)
	{
		const float Share = ScreenShimmer(Frame / 120.f, Look.ScreenShimmerNight);
		Dimmest = FMath::Min(Dimmest, Share);
		Fastest = FMath::Max(Fastest, FMath::Abs(Share - Before) * 120.f);
		Before = Share;
	}
	TestTrue(TEXT("A screen never dims below its depth"), Dimmest >= 1.f - Look.ScreenShimmerNight - 1e-4f);
	TestTrue(TEXT("A screen does shimmer"), Dimmest < 1.f - Look.ScreenShimmerNight * 0.5f);
	TestTrue(TEXT("No faster than its whole depth in half a second"), Fastest <= 2.f * Look.ScreenShimmerNight);

	// На воде: ровная вода — ровно; вода впереди выше — нос вверх; справа выше — правый борт поднимается.
	const FFloatPose Flat = FloatOnWater(-150, -150, -150, -150, 100, 1);
	TestEqual(TEXT("On flat water it stands level"), Flat.PitchDegrees + Flat.RollDegrees, 0.f);
	TestEqual(TEXT("It rises with the water"), FloatOnWater(-120, -140, -130, -130, 100, 1).Heave, -130.f, 1e-3f);
	TestTrue(TEXT("Water higher ahead lifts the nose"), FloatOnWater(-140, -160, -150, -150, 100, 1).PitchDegrees > 0);
	TestTrue(TEXT("Water higher on the right lifts the right side"), FloatOnWater(-150, -150, -160, -140, 100, 1).RollDegrees < 0);
	TestEqual(TEXT("Tilt exaggerates the slope"), FloatOnWater(-140, -160, -150, -150, 100, 2).PitchDegrees,
		2 * FloatOnWater(-140, -160, -150, -150, 100, 1).PitchDegrees, 1e-3f);
	return true;
}

#endif
