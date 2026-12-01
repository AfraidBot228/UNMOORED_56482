#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

// Вещи в ячейках ящика «Инвентаря» (AInventoryBox). Каждая — своей формы, из тех же деталей, что приборы
// (Instruments/InstrumentParts): точёные тела, накладки со скруглёнными углами.
// Оси ячейки: X — вверх по панели, Y — вправо, Z — от дна ячейки вверх; ноль — середина дна. Ячейка 20 × 17 см.
//
// Key — FindId детали (FindIds) или Id точки вещи из прошлого в watches.json. Неизвестная вещь — false, ячейка пуста.
bool AddInventoryItem(AActor* Owner, USceneComponent* Cell, const FString& Key);
