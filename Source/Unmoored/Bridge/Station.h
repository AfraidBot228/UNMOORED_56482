#pragma once

#include "CoreMinimal.h"

// Посты кабины. Игрок стоит в центре и поворачивается к одному из них.
// Порядок — по кругу по часовой стрелке, если смотреть сверху: сосед справа — следующий, сосед слева — предыдущий.
enum class EStation : uint8
{
	Radio,      // слева: приёмник
	Course,     // прямо по носу: курс и ход
	Finds,      // справа: лебёдка и находки
	Inventory,  // сзади, у глухой стены: собранное за игру
};
const int32 StationCount = 4;

// Куда смотрит игрок на посту, в градусах: курс — 0, находки — 90, инвентарь — 180, эфир — минус 90.
inline float GetStationYaw(EStation Station)
{
	return (int32(Station) - 1) * 90.f;
}

// Сосед поста: Direction +1 — справа, -1 — слева.
inline EStation GetNeighbourStation(EStation Station, int32 Direction)
{
	return EStation((int32(Station) + Direction + StationCount) % StationCount);
}
