#include "Sound/EffectMix.h"

namespace
{
	const float BreathApproach = 0.5f;  // подходя и уходя, он дышит тише, чем слушая
	const float BreathListen = 0.6f;    // слушает: от этой доли при тишине до полной при полном шуме
	const float LampDimFrom = 0.02f;    // лампа сцены между погашенной и обычной — притушена и гудит
	const float LampDimTo = 0.98f;
}

FEffectMix MixEffects(const FEffectMoment& Moment)
{
	FEffectMix Mix;

	// Насколько монстр рядом — как у фигуры (AMonsterFigure): подходит — от 0 к 1, слушает — 1, уходит — от 1 к 0.
	float Near = 0;
	switch (Moment.Monster)
	{
	case EMonsterState::Approach: Near = FMath::SmoothStep(0.f, 1.f, Moment.MonsterShare); break;
	case EMonsterState::Listen:   Near = 1; break;
	case EMonsterState::Leave:    Near = 1 - FMath::SmoothStep(0.f, 1.f, Moment.MonsterShare); break;
	default: break;
	}
	const bool bListen = Moment.Monster == EMonsterState::Listen;
	Mix.Breath = bListen ? FMath::Lerp(BreathListen, 1.f, Moment.Noise) : BreathApproach * Near;
	Mix.bBreathOutside = !Moment.bMonsterInside;
	Mix.Steps = (Moment.bMonsterInside || bListen) ? 0.f : Near;  // в кабине он поднимается из-под пола, а не идёт

	const bool bRain = (Moment.bRainInFog && Moment.bFog) || (Moment.bRainAtNight && Moment.bNight);
	Mix.Rain = (Moment.bWatch && bRain) ? 1.f : 0.f;
	const bool bFlicker = Moment.Monster == EMonsterState::Approach || (Moment.SceneLamp > LampDimFrom && Moment.SceneLamp < LampDimTo);
	Mix.LampBuzz = (Moment.bLight && bFlicker) ? 1.f : 0.f;
	Mix.Teletype = Moment.bPrinting ? 1.f : 0.f;
	return Mix;
}
