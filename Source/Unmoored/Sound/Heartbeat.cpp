#include "Sound/Heartbeat.h"

namespace
{
	// Сердце проявляется из тишины, пока напряжение не дошло до этой доли (почти всё предвестие), и так же тает в конце
	// разрядки: без первого и последнего удара, громкого на фоне тишины. Удар тише MinBeat не звучит вовсе.
	const float HeardFromTension = 0.12f;
	const float MinBeat = 0.05f;
	// Кадр в такт: первые 40 % удара — нарастание, остальное — спад; оба по синусу, без ступеньки и вспышки.
	const float PulseRiseShare = 0.4f;
}

float GetTensionGoal(const FHeartMoment& Moment, const FSoundData& Mix)
{
	if (!Moment.bNight)
	{
		return 0;
	}
	switch (Moment.Monster)
	{
	case EMonsterState::Approach: return FMath::Lerp(Mix.TensionDread, Mix.TensionApproach, FMath::SmoothStep(0.f, 1.f, Moment.MonsterShare));
	case EMonsterState::Listen:   return FMath::Lerp(Mix.TensionListen, 1.f, FMath::Clamp(Moment.Noise, 0.f, 1.f));
	// Уходит: пока не закинул руку на поручень — сердце колотится, как пока он слушал; закинул — разрядка за TensionReleaseSeconds.
	case EMonsterState::Leave:    return Moment.bLingering ? Mix.TensionListen : 0.f;
	default:                      return Mix.TensionDread * FMath::Clamp(Moment.Dread, 0.f, 1.f);
	}
}

bool FHeart::Advance(float DeltaSeconds, float Goal, bool bInHolding, const FSoundData& Mix)
{
	const float Rise = DeltaSeconds / FMath::Max(Mix.TensionRiseSeconds, 0.01f);
	const float Fall = DeltaSeconds / FMath::Max(Mix.TensionReleaseSeconds, 0.01f);
	Tension = FMath::Clamp(FMath::Clamp(Goal, 0.f, 1.f), Tension - Fall, Tension + Rise);
	bHolding = bInHolding;
	SinceBeat += DeltaSeconds;
	if (GetLoudness(Mix) < MinBeat)
	{
		Phase = 1;  // покой: стало слышно — первый удар сразу
		return false;
	}
	Phase += DeltaSeconds * GetBpm(Mix) / 60;
	if (Phase < 1)
	{
		return false;
	}
	Phase = FMath::Frac(Phase);
	SinceBeat = 0;
	BeatLoudness = GetLoudness(Mix);
	return true;
}

float FHeart::GetTunnel() const
{
	return FMath::Sqrt(Tension);
}

float FHeart::GetBpm(const FSoundData& Mix) const
{
	return FMath::Lerp(Mix.HeartRestBpm, Mix.HeartPeakBpm, Tension) + (bHolding ? Mix.HeartHoldBpm : 0.f);
}

float FHeart::GetLoudness(const FSoundData& Mix) const
{
	const float Heard = FMath::SmoothStep(0.f, HeardFromTension, Tension);
	return Heard * FMath::Min(FMath::Lerp(Mix.HeartQuietShare, 1.f, Tension) + (bHolding ? Mix.HeartHoldShare : 0.f), 1.f);
}

float FHeart::GetRate(const FSoundData& Mix) const
{
	const float Fastest = Mix.HeartPeakBpm + Mix.HeartHoldBpm - Mix.HeartRestBpm;
	return FMath::Lerp(1.f, Mix.HeartFastRate, FMath::Clamp((GetBpm(Mix) - Mix.HeartRestBpm) / FMath::Max(Fastest, 1.f), 0.f, 1.f));
}

float FHeart::GetDiscord(bool bUnderTimer, const FSoundData& Mix) const
{
	return FMath::Max(Tension, bUnderTimer ? Mix.DreadFinalShare : 0.f);
}

float FHeart::GetDrone(bool bUnderTimer, const FSoundData& Mix) const
{
	return FMath::Sqrt(GetDiscord(bUnderTimer, Mix));
}

float FHeart::GetPulse(const FSoundData& Mix) const
{
	const float Share = SinceBeat / FMath::Max(Mix.HeartPulseSeconds, 0.01f);
	if (Share >= 1)
	{
		return 0;
	}
	const float Shape = Share < PulseRiseShare ? FMath::Sin(UE_HALF_PI * Share / PulseRiseShare)
		: FMath::Cos(UE_HALF_PI * (Share - PulseRiseShare) / (1 - PulseRiseShare));
	return BeatLoudness * Shape;
}
