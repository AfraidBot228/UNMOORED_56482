#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"

// Свет и цвет кадра по фазам игры — чистые функции, их проверяет тест Unmoored.Look.Grade.

// Смесь двух наборов цвета кадра: 0 — A, 1 — B.
FGradeData MixGrades(const FGradeData& A, const FGradeData& B, float Share);

// Цвет кадра вахты по долям, каждая от 0 до 1: Daylight — дневной свет (1 — день, 0 — ночь, между ними — сумерки
// и рассвет), Chase — ночь погони вместо обычной ночи, Fog — туман поверх (ночью — только долей GradeFogAtNight).
FGradeData ChooseGrade(const FLookData& Look, float Daylight, float Chase, float Fog);

// Небо и вода при доле дневного света Daylight (0 — ночные цвета sea.json, 1 — серый день Day*), закате Dusk (горизонт
// и мгла тлеют DuskColor) и доле рассвета финала Dawn поверх. Mist — цвет мглы у горизонта, Brightness — множитель неба
// и воды.
struct FSkyMix
{
	FLinearColor Zenith;
	FLinearColor Horizon;
	FLinearColor Moon;
	FLinearColor Mist;
	float Brightness = 1;
};
FSkyMix MixSky(const FSeaData& Sea, float Daylight, float Dusk, float Dawn);

// Яркость мигающей лампы, от 1 (горит ровно) до 1 − Depth. Время делится на промежутки по SlotSeconds; в каждом
// с вероятностью Chance лампа проседает — резко вниз и чуть медленнее обратно, глубина у каждого провала своя.
// Провалов не больше одного за промежуток: это не синусоида и не стробоскоп.
float ElectricFlicker(float Seconds, float SlotSeconds, float Chance, float Depth);

// Страх в кадре, от 0 до 1: монстра нет или он уходит — 0, вот-вот придёт — до FearDread по нарастанию Dread
// (UMonsterSystem::GetDread, от 0 до 1), подходит — от FearDread до FearApproach по доле подхода ApproachShare,
// слушает — от FearListen в тишине до 1, когда шум у предела. Кадр догоняет это число плавно (ABridgePawn:
// растёт за FearRampSeconds, спадает за FearReleaseSeconds).
float FearTarget(const FLookData& Look, bool bApproach, bool bListen, float Noise, float Dread = 0, float ApproachShare = 1);
