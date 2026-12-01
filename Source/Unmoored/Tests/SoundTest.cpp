#include "Misc/AutomationTest.h"
#include "Radio/RadioSystem.h"
#include "Sound/RadioMix.h"

#if WITH_DEV_AUTOMATION_TESTS

// Звук эфира: далеко от сигнала — один шум, ближе — тон громче, а шум тише, в зелёной зоне — чистый тон.
// Обесточенный приёмник молчит.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSoundRadioMixTest, "Unmoored.Sound.RadioMix", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSoundRadioMixTest::RunTest(const FString& Parameters)
{
	const float Tolerance = 0.001f;

	const FRadioMix Far = MixRadio(ERadioStatus::Noise, 0, false);
	TestEqual(TEXT("far from a signal: full noise"), Far.Noise, 1.f, Tolerance);
	TestEqual(TEXT("far from a signal: no tone"), Far.Tone, 0.f, Tolerance);

	const FRadioMix Edge = MixRadio(ERadioStatus::Near, 0.2f, false);
	const FRadioMix Close = MixRadio(ERadioStatus::Near, 0.7f, false);
	TestTrue(TEXT("closer: the tone is louder"), Close.Tone > Edge.Tone && Edge.Tone > Far.Tone);
	TestTrue(TEXT("closer: the noise is quieter"), Close.Noise < Edge.Noise && Edge.Noise < Far.Noise);
	TestEqual(TEXT("equal power: the loudness does not sag"), Close.Noise * Close.Noise + Close.Tone * Close.Tone, 1.f, Tolerance);

	const FRadioMix Green = MixRadio(ERadioStatus::Decoding, 0.9f, true);
	TestEqual(TEXT("green zone: no noise"), Green.Noise, 0.f, Tolerance);
	TestEqual(TEXT("green zone: full tone"), Green.Tone, 1.f, Tolerance);

	const FRadioMix Off = MixRadio(ERadioStatus::NoPower, 0.9f, true);
	TestEqual(TEXT("no power: silence"), Off.Noise + Off.Tone, 0.f, Tolerance);

	const FRadioMix Beyond = MixRadio(ERadioStatus::Near, 1.5f, false);
	TestTrue(TEXT("clarity is clamped: volumes never exceed 1"), Beyond.Tone <= 1 && Beyond.Noise >= 0);
	return true;
}

#endif
