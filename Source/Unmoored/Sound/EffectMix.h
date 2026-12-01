#pragma once

#include "CoreMinimal.h"
#include "Monster/MonsterSystem.h"

// Всё, от чего зависят петли звуков событий.
struct FEffectMoment
{
	bool bWatch = false;            // идёт вахта, а не меню, итог или концовка
	bool bNight = false;
	bool bFog = false;
	bool bRainInFog = false;        // когда идёт дождь — из sound.json (RainInFog, RainAtNight)
	bool bRainAtNight = false;
	EMonsterState Monster = EMonsterState::Away;
	float MonsterShare = 0;         // доля прошедшего в состоянии монстра (UMonsterSystem::GetStateShare)
	bool bMonsterInside = false;
	float Noise = 0;                // шкала шума, от 0 до 1
	bool bLight = false;            // свет кабины запитан
	float SceneLamp = 1;            // лампа сцены: 1 — как обычно, 0 — погашена (UCutsceneSystem::GetLampShare)
	bool bPrinting = false;         // лента печатает
};

// Доли громкости петель, от 0 до 1. Как быстро звук идёт к своей доле, решает синтезатор (GainRampSeconds).
struct FEffectMix
{
	float Breath = 0;               // дыхание монстра
	bool bBreathOutside = true;     // он за окном: дыхание слышно через стекло
	float Steps = 0;                // его шаги по палубе: только снаружи
	float Rain = 0;
	float LampBuzz = 0;             // гул и треск лампы, пока она мигает или притушена
	float Teletype = 0;
};

// Монстр подходит — слышны шаги и всё громче дыхание; слушает — дыхание тем громче, чем больше шум (он наклоняется
// ближе); уходит — то же в обратную сторону. Своё сердце бьётся отдельно (Sound/Heartbeat). Дождь — в тумане или ночью,
// как велит sound.json. Лампа гудит, пока мигает при подходе монстра или притушена сценой. Лента стрекочет, пока печатает.
FEffectMix MixEffects(const FEffectMoment& Moment);
