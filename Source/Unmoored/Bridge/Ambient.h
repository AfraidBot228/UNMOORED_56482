#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"

// Живой фон — как качаются, плывут и мигают вещи рубки, судна и моря. Чистые функции, их проверяет тест Unmoored.Look.Ambient.

// Подвешенная вещь висит по отвесу, а отвес в осях кабины наклоняется вместе с морем (качка — как в AOcean::Tick).
// Вещь отстаёт от него на LagSeconds и качается в Gain раз сильнее самого судна. Поворот — в осях кабины;
// bRollOnly — только с борта на борт (куртка прижата к стене и к ней не отклоняется).
FRotator HangSway(const FSeaData& Sea, float Seconds, float Gain, float LagSeconds, bool bRollOnly = false);

// Огонь в море мигает с периодом PeriodSeconds: горит долю OnShare периода, разгорается и гаснет за RampSeconds, как
// лампа накаливания, — без вспышек. 1 — горит, 0 — погас.
float BlinkShare(float Seconds, float PeriodSeconds, float OnShare, float RampSeconds);

// Экран-кинескоп чуть дышит яркостью: множитель от 1 до 1 − Depth, медленно и неровно (два медленных синуса), без мигания.
float ScreenShimmer(float Seconds, float Depth);

// Вещь на воде по высоте воды в четырёх точках на Reach от её середины (вперёд, назад, влево, вправо в её осях):
// подъём — средняя высота, дифферент и крен — по наклону воды, умноженному на Tilt.
struct FFloatPose
{
	float Heave = 0;
	float PitchDegrees = 0;  // нос вверх — больше нуля, как Pitch у FRotator
	float RollDegrees = 0;   // правый борт вниз — больше нуля, как Roll у FRotator
};
FFloatPose FloatOnWater(float Front, float Back, float Left, float Right, float Reach, float Tilt);
