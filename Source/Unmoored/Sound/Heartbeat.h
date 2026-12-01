#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Monster/MonsterSystem.h"

// Своё сердце и мир вокруг, пока монстр рядом (задача 24, 28.11.2026). Всё держится на одном числе — напряжении:
// 0 — покой, 1 — он слушает, а шум у предела. Цель напряжения — по тому, что сейчас с монстром (GetTensionGoal):
// предвестие (нарастание перед приходом) — немного, подход — больше, слушает — много и тем больше, чем громче игрок.
// Само напряжение догоняет цель не быстрее TensionRiseSeconds, а спадает за TensionReleaseSeconds: ушёл — разрядка,
// а не обрыв. Ушёл — значит, уходя, закинул руку на поручень (задача 39): до того сердце колотится, как пока он слушал. От напряжения — частота и громкость ударов сердца, туннель слуха (море, ветер, скрипы, гул, дождь
// и музыка глохнут и стихают) и то, как кадр бьётся в такт. Задержанное дыхание сердце ускоряет и делает громче.
// Числа — sound.json; это только отображение: в состояние и системы ничего не пишется.

// Что сейчас с монстром и с игроком.
struct FHeartMoment
{
	bool bNight = false;            // идёт ночная вахта: днём, в меню и на экранах сердца не слышно
	EMonsterState Monster = EMonsterState::Away;
	float MonsterShare = 0;         // доля прошедшего в состоянии монстра (UMonsterSystem::GetStateShare)
	float Dread = 0;                // нарастание перед приходом (UMonsterSystem::GetDread)
	float Noise = 0;                // шкала шума, от 0 до 1
	bool bLingering = false;        // уходит, но ещё не закинул руку на поручень (AMonsterFigure::IsNear): напряжение держится
};

// К какому напряжению идёт сердце сейчас.
float GetTensionGoal(const FHeartMoment& Moment, const FSoundData& Mix);

// Сердце игрока. Удары — по фазе: частота меняется плавно, ритм не дёргается.
struct FHeart
{
	// Шаг времени к цели Goal; bHolding — игрок не дышит. true — в этом шаге удар.
	bool Advance(float DeltaSeconds, float Goal, bool bHolding, const FSoundData& Mix);

	float GetTension() const { return Tension; }
	float GetTunnel() const;                         // насколько оглох мир, от 0 до 1: он отступает раньше, чем разгоняется сердце
	float GetBpm(const FSoundData& Mix) const;       // ударов в минуту
	float GetLoudness(const FSoundData& Mix) const;  // доля громкости удара (строка heartbeat в Effects); 0 — не слышно
	float GetRate(const FSoundData& Mix) const;      // скорость записи удара: чем чаще бьётся, тем удар короче и плотнее
	float GetPulse(const FSoundData& Mix) const;     // кадр в такт: после удара мягко нарастает и спадает, от 0 до 1

	// Гул на грани слышимости и диссонанс страха (задача 51), доли громкости от 0 до 1. Идут за напряжением: гул — корень
	// из него (приходит с предвестием, раньше сердца), диссонанс — само напряжение (сильнее всего, пока он слушает);
	// спадают с разрядкой. Под красным таймером до рассвета (bUnderTimer) держатся тихо — как при DreadFinalShare.
	// Днём напряжения нет, и их нет.
	float GetDrone(bool bUnderTimer, const FSoundData& Mix) const;
	float GetDiscord(bool bUnderTimer, const FSoundData& Mix) const;

private:
	float Tension = 0;
	float Phase = 0;           // доля пути до следующего удара
	float SinceBeat = 1000;    // секунд с прошлого удара
	float BeatLoudness = 0;    // громкость прошлого удара: по ней бьётся кадр
	bool bHolding = false;
};
