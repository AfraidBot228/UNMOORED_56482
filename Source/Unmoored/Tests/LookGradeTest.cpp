#include "Bridge/PhaseLight.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Цвет кадра по фазам и мигание лампы на настоящих look.json и sea.json: фаза выбирает свой набор, туман ложится поверх,
// туманная ночь остаётся темнее туманного дня; в сумерки кадр темнеет ровно вместе с дневным светом, небо днём светлее,
// луна тусклее; лампа мигает нерегулярно, не чаще трёх раз в секунду и не гаснет совсем.
// Упал на числах — править look.json, а не тест.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLookGradeTest, "Unmoored.Look.Grade", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FLookGradeTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FLookData& Look = Data->GetLook();

	// Доли: дневной свет (1 — день), погоня, туман.
	TestEqual(TEXT("Day takes the day grade"), ChooseGrade(Look, 1, 0, 0).WhiteTemp, Look.GradeDay.WhiteTemp);
	TestEqual(TEXT("Night takes the night grade"), ChooseGrade(Look, 0, 0, 0).Exposure, Look.GradeNight.Exposure);
	TestEqual(TEXT("The chase night takes the chase grade"), ChooseGrade(Look, 0, 1, 0).WhiteTemp, Look.GradeChase.WhiteTemp);
	// Погоня (задача 52; пользователь: «освещение стало чуть более кроваво-красным, но всё равно темно было»): свет
	// заметно кровавый — кадр теплее ночи, в светах, тенях и отсвете окон красное над зелёным и синим, — а светлее не стал:
	// света не усилены, экспозиция не выше прежней (−0,05), отсвет окон не ярче прежнего голубого (0,9 × 0,50).
	const FGradeData& Chase = Look.GradeChase;
	const auto Luma = [](const FLinearColor& Color) { return 0.2126f * Color.R + 0.7152f * Color.G + 0.0722f * Color.B; };
	TestTrue(TEXT("The chase is warmer than the night"), Chase.WhiteTemp > Look.GradeNight.WhiteTemp + 1000.f);
	TestTrue(TEXT("...its highlights are blood-red"), Chase.Highlights.R > 1.3f * Chase.Highlights.G && Chase.Highlights.G >= Chase.Highlights.B);
	TestTrue(TEXT("...its shadows too"), Chase.Shadows.R > Chase.Shadows.G && Chase.Shadows.R > Chase.Shadows.B);
	TestTrue(TEXT("...and the light from the windows"), Chase.WindowColor.R > 2.f * Chase.WindowColor.G && Chase.WindowColor.R > 2.f * Chase.WindowColor.B);
	TestTrue(TEXT("The chase is not brighter: highlights not lifted"), Luma(Chase.Highlights) <= 1.f && Chase.Exposure <= -0.05f);
	TestTrue(TEXT("...the window light not brighter than before"), Chase.WindowShare * Luma(Chase.WindowColor) <= 0.9f * 0.50f);
	TestTrue(TEXT("...the shadows barely lifted"), Luma(Chase.Shadows) <= 0.004f);
	TestEqual(TEXT("A foggy day is all fog"), ChooseGrade(Look, 1, 0, 1).Saturation, Look.GradeFog.Saturation);
	TestTrue(TEXT("A foggy night stays darker than a foggy day"), ChooseGrade(Look, 0, 0, 1).Exposure < ChooseGrade(Look, 1, 0, 1).Exposure);
	const FGradeData Half = MixGrades(Look.GradeDay, Look.GradeNight, 0.5f);
	TestEqual(TEXT("Half way between day and night"), Half.Exposure, (Look.GradeDay.Exposure + Look.GradeNight.Exposure) / 2, 1e-4f);

	// Сумерки и рассвет: кадр темнеет вместе с дневным светом, без скачка; небо и мгла днём светлее ночных, луна днём
	// тусклее; середина сумерек — между днём и ночью.
	float Darker = ChooseGrade(Look, 1, 0, 0).Exposure;
	for (float Daylight = 0.95f; Daylight >= 0; Daylight -= 0.05f)
	{
		const float Exposure = ChooseGrade(Look, Daylight, 0, 0).Exposure;
		TestTrue(TEXT("The frame darkens steadily with the daylight"), Exposure <= Darker + 1e-4f && Darker - Exposure < 0.1f);
		Darker = Exposure;
	}
	const FSeaData& Sea = Data->GetSea();
	TestTrue(TEXT("The day sky is lighter than the night sky"), MixSky(Sea, 1, 0, 0).Horizon.GetLuminance() > MixSky(Sea, 0, 0, 0).Horizon.GetLuminance()
		&& MixSky(Sea, 1, 0, 0).Zenith.GetLuminance() > MixSky(Sea, 0, 0, 0).Zenith.GetLuminance());
	TestTrue(TEXT("The day mist is lighter than the night mist"), MixSky(Sea, 1, 0, 0).Mist.GetLuminance() > MixSky(Sea, 0, 0, 0).Mist.GetLuminance());
	TestTrue(TEXT("The moon hides behind the day clouds"), MixSky(Sea, 1, 0, 0).Moon.GetLuminance() < MixSky(Sea, 0, 0, 0).Moon.GetLuminance());
	TestEqual(TEXT("Half the daylight is half way"), MixSky(Sea, 0.5f, 0, 0).Horizon.G, (Sea.SkyHorizonColor.G + Sea.DaySkyHorizonColor.G) / 2, 1e-4f);
	TestEqual(TEXT("The finale dawn still brightens the night sky"), MixSky(Sea, 0, 0, 1).Brightness, Sea.DawnBrightness);
	TestTrue(TEXT("At dusk the last light smoulders at the horizon"), MixSky(Sea, 0.5f, 1, 0).Mist.R > MixSky(Sea, 0.5f, 0, 0).Mist.R
		&& Sea.DuskColor.R > Sea.DuskColor.B);

	// Мигание за минуту подхода монстра: провалы есть, в любой секунде их не больше трёх, промежутки между ними
	// разные (не синусоида), яркость не ниже 1 − FlickerDepth. И в начале подхода, и в конце, когда мигает чаще.
	TestTrue(TEXT("Flicker slot is long enough for 12+"), Look.FlickerSlotSeconds >= 1.f / 3.f - 1e-4f);
	TestEqual(TEXT("No chance, no flicker"), ElectricFlicker(12.3f, Look.FlickerSlotSeconds, 0.f, Look.FlickerDepth), 1.f);
	TestTrue(TEXT("Closer, the lamp flickers more often"), Look.FlickerMonsterLateChance >= Look.FlickerMonsterChance && Look.FlickerMonsterLateChance < 1);
	for (const float Chance : { Look.FlickerMonsterChance, Look.FlickerMonsterLateChance })
	{
		TArray<float> Starts;
		float Lowest = 1.f;
		bool bWasDown = false;
		for (int32 Frame = 0; Frame < 60 * 120; ++Frame)
		{
			const float Time = Frame / 120.f;
			const float Share = ElectricFlicker(Time, Look.FlickerSlotSeconds, Chance, Look.FlickerDepth);
			Lowest = FMath::Min(Lowest, Share);
			const bool bDown = Share < 0.95f;
			if (bDown && !bWasDown)
			{
				Starts.Add(Time);
			}
			bWasDown = bDown;
		}
		int32 MostInSecond = 0;
		float ShortestGap = 60.f;
		float LongestGap = 0.f;
		for (int32 Index = 0; Index < Starts.Num(); ++Index)
		{
			int32 InSecond = 0;
			for (int32 Next = Index; Next < Starts.Num() && Starts[Next] < Starts[Index] + 1.f; ++Next)
			{
				++InSecond;
			}
			MostInSecond = FMath::Max(MostInSecond, InSecond);
			if (Index > 0)
			{
				ShortestGap = FMath::Min(ShortestGap, Starts[Index] - Starts[Index - 1]);
				LongestGap = FMath::Max(LongestGap, Starts[Index] - Starts[Index - 1]);
			}
		}
		const FString Which = FString::Printf(TEXT(" (chance %.2f)"), Chance);
		TestTrue(TEXT("The lamp does flicker while the monster comes") + Which, Starts.Num() > 30);
		TestTrue(TEXT("At most three dips in any second") + Which, MostInSecond <= 3);
		TestTrue(TEXT("Dips come at uneven gaps") + Which, LongestGap > 2.f * ShortestGap);
		TestTrue(TEXT("The lamp never goes out") + Which, Lowest >= 1.f - Look.FlickerDepth - 1e-4f);
	}
	return true;
}

#endif
