#pragma once

#include "CoreMinimal.h"
#include "Bridge/Station.h"
#include "Monster/MonsterSystem.h"

#if !UE_BUILD_SHIPPING

class UPowerSystem;
class URadioSystem;
class URepairSystem;
class UShipState;
class UUpgradeSystem;
class UWatchDirector;
struct FSignalData;

// «Игрок» для кадров проверки (-AutoPlay) и теста баланса: выполняет квоту вахты самым прямым путём —
// чинит сломанное, поднимает находку, если стоит у неё, ловит сигналы по квоте, идёт к ближайшей нужной точке,
// днём жмёт «Отбой». Поднятую деталь сразу устанавливает (UUpgradeSystem::Install — без ящика и гнезда: ими занят игрок). Ночью, пока монстр рядом, замирает: обесточивает шумное, не дышит и смотрит в сторону от него;
// держит курсор в круге тишины, у двери щёлкает, когда стрелка скилл-чека в зоне, от руки отводит голову медленно.
// Залитое стекло чистит рукоятью очистителя от упора до упора медленнее, чем щётка скачет; кракен держит судно —
// заводит двигатель ключом, только когда хватка ослаблена. DeltaSeconds — шаг времени (по нему ведёт рукоять).
// Нажимает те же методы систем, что и приборы, и держит запитанным только то, что нужно в этом шаге.
// Возвращает пост, к которому повернулся бы игрок.
EStation PilotStep(UShipState& Ship, URadioSystem& Radio, UPowerSystem& Power, URepairSystem& Repair, UMonsterSystem& Monster,
	UWatchDirector& Director, UUpgradeSystem& Upgrades, const TArray<FSignalData>& Signals, float HearRange, float DeltaSeconds);

// Что автопилот выбивает у двери (ключ -DoorPress — кадры итогов скилл-чека): Great (как обычно), Good, Miss — щелчок раньше
// зоны, None — не нажимать: стрелка проходит круг.
void SetPilotDoorAim(ECheckResult Aim);

#endif
