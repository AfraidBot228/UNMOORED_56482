#include "Misc/AutomationTest.h"
#include "Sound/EffectMix.h"

#if WITH_DEV_AUTOMATION_TESTS

// Петли звуков событий: дыхание и шаги монстра, дождь, лампа, лента (своё сердце — Unmoored.Sound.Heart).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEffectMixTest, "Unmoored.Sound.Effects", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEffectMixTest::RunTest(const FString& Parameters)
{
	FEffectMoment Day;
	Day.bWatch = true;
	Day.bLight = true;
	const FEffectMix Quiet = MixEffects(Day);
	TestTrue(TEXT("A quiet day plays no event loops"), Quiet.Breath == 0 && Quiet.Steps == 0 && Quiet.Rain == 0
		&& Quiet.LampBuzz == 0 && Quiet.Teletype == 0);

	// Монстр за окном: подходит — шаги и тихое дыхание через стекло, слушает — дыхание громче по шуму, шагов нет.
	FEffectMoment Outside = Day;
	Outside.bNight = true;
	Outside.Monster = EMonsterState::Approach;
	Outside.MonsterShare = 0.5f;
	FEffectMix Mix = MixEffects(Outside);
	TestEqual(TEXT("Steps grow as he comes"), Mix.Steps, 0.5f);
	TestEqual(TEXT("Approaching, he breathes at half"), Mix.Breath, 0.25f);
	TestTrue(TEXT("Outside, the breath comes through the glass"), Mix.bBreathOutside);
	TestEqual(TEXT("The lamp buzzes while it flickers"), Mix.LampBuzz, 1.f);
	Outside.Monster = EMonsterState::Listen;
	Outside.Noise = 0;
	Mix = MixEffects(Outside);
	TestEqual(TEXT("Listening in silence, he breathes at 0.6"), Mix.Breath, 0.6f);
	TestEqual(TEXT("Standing at the glass, he makes no steps"), Mix.Steps, 0.f);
	TestEqual(TEXT("The lamp stops buzzing once he stands"), Mix.LampBuzz, 0.f);
	Outside.Noise = 1;
	TestEqual(TEXT("At full noise he breathes at full"), MixEffects(Outside).Breath, 1.f);
	Outside.Monster = EMonsterState::Leave;
	Outside.MonsterShare = 1;
	Outside.Noise = 0;
	Mix = MixEffects(Outside);
	TestTrue(TEXT("Gone, he is silent"), Mix.Breath == 0 && Mix.Steps == 0);

	// В кабине он поднимается из-под пола: шагов нет, дыхание без стекла.
	FEffectMoment Inside = Outside;
	Inside.bMonsterInside = true;
	Inside.Monster = EMonsterState::Approach;
	Inside.MonsterShare = 0.5f;
	Mix = MixEffects(Inside);
	TestEqual(TEXT("Inside, he makes no steps"), Mix.Steps, 0.f);
	TestFalse(TEXT("Inside, the breath is not behind glass"), Mix.bBreathOutside);
	Inside.bLight = false;
	TestEqual(TEXT("An unpowered lamp does not buzz"), MixEffects(Inside).LampBuzz, 0.f);

	// Дождь — как велит sound.json: в тумане и (или) ночью, только в вахте.
	FEffectMoment Fog = Day;
	Fog.bFog = true;
	TestEqual(TEXT("Fog without RainInFog is dry"), MixEffects(Fog).Rain, 0.f);
	Fog.bRainInFog = true;
	TestEqual(TEXT("Fog with RainInFog rains"), MixEffects(Fog).Rain, 1.f);
	Fog.bWatch = false;
	TestEqual(TEXT("No rain on screens"), MixEffects(Fog).Rain, 0.f);
	FEffectMoment Night = Day;
	Night.bNight = true;
	Night.bRainAtNight = true;
	TestEqual(TEXT("RainAtNight rains at night"), MixEffects(Night).Rain, 1.f);

	// Лампа сцены: притушена — гудит; погашена или как обычно — нет.
	FEffectMoment Scene = Day;
	Scene.SceneLamp = 0.5f;
	TestEqual(TEXT("A dimmed lamp buzzes"), MixEffects(Scene).LampBuzz, 1.f);
	Scene.SceneLamp = 0;
	TestEqual(TEXT("A dark lamp is silent"), MixEffects(Scene).LampBuzz, 0.f);

	FEffectMoment Tape = Day;
	Tape.bPrinting = true;
	TestEqual(TEXT("The tape chatters while printing"), MixEffects(Tape).Teletype, 1.f);
	return true;
}

#endif
