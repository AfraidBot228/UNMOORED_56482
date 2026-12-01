#include "Bridge/PhaseLight.h"

#include "Misc/Crc.h"

FGradeData MixGrades(const FGradeData& A, const FGradeData& B, float Share)
{
	FGradeData Mix;
	Mix.Exposure = FMath::Lerp(A.Exposure, B.Exposure, Share);
	Mix.WhiteTemp = FMath::Lerp(A.WhiteTemp, B.WhiteTemp, Share);
	Mix.WhiteTint = FMath::Lerp(A.WhiteTint, B.WhiteTint, Share);
	Mix.Saturation = FMath::Lerp(A.Saturation, B.Saturation, Share);
	Mix.Contrast = FMath::Lerp(A.Contrast, B.Contrast, Share);
	Mix.Shadows = FMath::Lerp(A.Shadows, B.Shadows, Share);
	Mix.Highlights = FMath::Lerp(A.Highlights, B.Highlights, Share);
	Mix.WindowShare = FMath::Lerp(A.WindowShare, B.WindowShare, Share);
	Mix.WindowColor = FMath::Lerp(A.WindowColor, B.WindowColor, Share);
	return Mix;
}

FGradeData ChooseGrade(const FLookData& Look, float Daylight, float Chase, float Fog)
{
	const FGradeData Dark = MixGrades(Look.GradeNight, Look.GradeChase, Chase);
	const FGradeData Watch = MixGrades(Dark, Look.GradeDay, Daylight);
	return MixGrades(Watch, Look.GradeFog, Fog * FMath::Lerp(Look.GradeFogAtNight, 1.f, Daylight));
}

FSkyMix MixSky(const FSeaData& Sea, float Daylight, float Dusk, float Dawn)
{
	FSkyMix Sky;
	Sky.Zenith = FMath::Lerp(FMath::Lerp(Sea.SkyZenithColor, Sea.DaySkyZenithColor, Daylight), Sea.DawnZenithColor, Dawn);
	const FLinearColor Horizon = FMath::Lerp(FMath::Lerp(Sea.SkyHorizonColor, Sea.DaySkyHorizonColor, Daylight), Sea.DuskColor, Dusk);
	Sky.Horizon = FMath::Lerp(Horizon, Sea.DawnHorizonColor, Dawn);
	Sky.Moon = FMath::Lerp(Sea.MoonColor, Sea.DayMoonColor, Daylight);
	Sky.Mist = FMath::Lerp(FMath::Lerp(Sea.MistColor, Sea.DayMistColor, Daylight), Sea.DuskColor, Dusk);
	Sky.Brightness = FMath::Lerp(1.f, Sea.DawnBrightness, Dawn);
	return Sky;
}

float ElectricFlicker(float Seconds, float SlotSeconds, float Chance, float Depth)
{
	if (SlotSeconds <= 0 || Chance <= 0)
	{
		return 1.f;
	}
	const float Slots = Seconds / SlotSeconds;
	const int32 Slot = FMath::FloorToInt(Slots);
	const float Phase = Slots - Slot;  // где мы внутри промежутка, от 0 до 1

	// Случай — хэш номера промежутка: тот же промежуток всегда даёт тот же провал, соседние между собой не связаны.
	const uint32 Hash = FCrc::MemCrc32(&Slot, sizeof(Slot));
	if ((Hash & 0xFFFF) / 65535.f >= Chance)
	{
		return 1.f;
	}
	const float Strength = 0.5f + 0.5f * ((Hash >> 16) & 0xFF) / 255.f;

	// Провал: за десятую долю промежутка вниз, держится, с четверти до середины промежутка — обратно к полному свету.
	const float Dip = Phase < 0.1f ? Phase / 0.1f : FMath::Clamp(1.f - (Phase - 0.25f) / 0.3f, 0.f, 1.f);
	return 1.f - Depth * Strength * Dip;
}

float FearTarget(const FLookData& Look, bool bApproach, bool bListen, float Noise, float Dread, float ApproachShare)
{
	if (bListen)
	{
		return FMath::Lerp(Look.FearListen, 1.f, FMath::Clamp(Noise, 0.f, 1.f));
	}
	return bApproach ? FMath::Lerp(Look.FearDread, Look.FearApproach, FMath::Clamp(ApproachShare, 0.f, 1.f)) : Look.FearDread * FMath::Clamp(Dread, 0.f, 1.f);
}
