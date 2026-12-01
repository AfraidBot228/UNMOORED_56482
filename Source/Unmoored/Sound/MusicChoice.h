#pragma once

#include "CoreMinimal.h"

// Музыка: четыре дорожки — записи music_menu, music_day, music_night, music_chase. None — тишина.
enum class EMusic : int8
{
	None = -1,
	Menu,   // меню, итог вахты, концовка
	Day,
	Night,
	Chase,  // погоня кита и финал
};
const int32 MusicCount = 4;

// Всё, от чего зависит музыка.
struct FMusicMoment
{
	bool bScene = false;        // идёт сцена
	FString SceneMusic;         // музыка сцены (Music в cutscenes.json): пусто — как в вахте
	bool bWatch = false;        // идёт вахта, а не меню, итог или концовка
	bool bNight = false;
	bool bWhaleChase = false;
	bool bMonsterNear = false;  // монстр пришёл и ещё не ушёл
};

// Сцена со своей музыкой — её музыка. Меню, итог и концовка — музыка меню. Вахта и сцена после неё — музыка вахты:
// погоня кита, ночь или день. Ночью, пока монстр рядом, — тишина: игрок должен слышать его шаги.
EMusic ChooseMusic(const FMusicMoment& Moment);
