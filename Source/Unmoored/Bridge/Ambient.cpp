#include "Bridge/Ambient.h"

FRotator HangSway(const FSeaData& Sea, float Seconds, float Gain, float LagSeconds, bool bRollOnly)
{
	// Та же формула, что поворачивает море в AOcean::Tick, только позже на LagSeconds и в Gain раз сильнее.
	const float Late = Seconds - LagSeconds;
	const auto Wave = [Late](float Period) { return Period > 0 ? FMath::Sin(2.f * PI * Late / Period) : 0.f; };
	return FRotator(bRollOnly ? 0.f : Gain * Sea.PitchDegrees * Wave(Sea.PitchSeconds), 0, Gain * Sea.RollDegrees * Wave(Sea.RollSeconds));
}

float BlinkShare(float Seconds, float PeriodSeconds, float OnShare, float RampSeconds)
{
	if (PeriodSeconds <= 0)
	{
		return 1;
	}
	// Время от начала вспышки; огонь разгорается за Ramp с её начала и гаснет за Ramp после конца.
	const float Into = FMath::Fmod(FMath::Max(Seconds, 0.f), PeriodSeconds);
	const float Lit = OnShare * PeriodSeconds;
	const float Ramp = FMath::Max(RampSeconds, 1e-3f);
	return FMath::Clamp(FMath::Min(Into / Ramp, (Lit + Ramp - Into) / Ramp), 0.f, 1.f);
}

float ScreenShimmer(float Seconds, float Depth)
{
	// Два синуса с несоизмеримыми периодами: яркость плывёт и не повторяется ровно, а быстрее чем за секунду не меняется.
	const float Swing = 0.6f * FMath::Sin(2.f * PI * Seconds / 3.7f) + 0.4f * FMath::Sin(2.f * PI * Seconds / 1.3f + 1.1f);
	return 1.f - Depth * (0.5f + 0.5f * Swing);
}

FFloatPose FloatOnWater(float Front, float Back, float Left, float Right, float Reach, float Tilt)
{
	FFloatPose Pose;
	Pose.Heave = (Front + Back + Left + Right) / 4;
	const float Span = 2 * FMath::Max(Reach, 1.f);
	Pose.PitchDegrees = Tilt * FMath::RadiansToDegrees(FMath::Atan2(Front - Back, Span));
	Pose.RollDegrees = -Tilt * FMath::RadiansToDegrees(FMath::Atan2(Right - Left, Span));  // справа вода выше — правый борт поднимается
	return Pose;
}
