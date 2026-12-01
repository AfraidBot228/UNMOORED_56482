#pragma once

#include "CoreMinimal.h"

// Походка ползуна — монстра финальной стадии (Bridge/CrawlerBody): на четырёх лапах, как зверь, а не как человек.
// Чистые функции и состояние, их проверяет тест Unmoored.Monster.Crawler.
// Лапа стоит на опоре и не скользит. Тело ушло от неё дальше шага — она переступает дугой туда, где будет нужна чуть
// позже. Поднять лапу можно, только пока стоят обе соседние (той же стороны и той же пары): в воздухе не больше двух
// лап, и накрест. Опоры нет (висит за бортом, поднимается из лужи) — лапа свисает к тому месту, куда тянется.
namespace CrawlerGait
{
	enum ELimb : int32
	{
		LeftHand,
		RightHand,
		LeftFoot,
		RightFoot,
		LimbCount
	};

	// Высота стола поста над точкой кабины (столы — как в Bridge/BridgeRoom.cpp, профиль — Bridge/Desk.cpp): кромка у игрока,
	// наклонная панель, верхняя кромка. false — там не стол, а пол.
	bool DeskTop(const FVector& Point, float& OutZ);

	// Где лапе опереться рядом с Ideal: палуба у рубки и на корме, пол кабины, стол поста, бак или верх фальшборта (за бортом
	// хватается за него). Root — плечо или бедро, Reach — длина лапы: дальше она не достаёт. Hole — дыра в полу, из
	// которой он поднимается (лужа): точки внутри HoleRadius от HoleCentre выносятся на её край; 0 — дыры нет.
	bool FindFoothold(const FVector& Ideal, const FVector& Root, float Reach, const FVector& HoleCentre, float HoleRadius, FVector& Out);
}

struct FCrawlerGaitSettings
{
	float StepCm = 32.f;           // стоя на месте, лапа переступает, когда отстала на столько
	float StepPerSpeed = 0.25f;    // на ходу шаг длиннее: столько сантиметров на каждый см/с скорости
	float MaxStepCm = 70.f;
	float SwingSeconds = 0.34f;    // лапа в воздухе: медленно — так долго
	float FastSwingSeconds = 0.18f;  // на бегу — так быстро
	float FastSpeed = 220.f;       // см/с: с этой скорости шаги самые быстрые
	float ArcCm = 14.f;            // как высоко поднимается лапа на шаге в StepCm
	float Lead = 0.7f;             // ставится впереди нужного места на эту долю пути, пока лапа в воздухе
};

struct FCrawlerLimb
{
	FVector Contact = FVector::ZeroVector;  // где лапа стоит (мир); в воздухе — откуда шагнула
	FVector To = FVector::ZeroVector;       // куда переступает
	float Swing = -1;                       // меньше нуля — стоит; от 0 до 1 — в воздухе
	float SwingSeconds = 0.3f;
	float Arc = 0;                          // высота дуги этого шага
	bool bSupported = false;                // стоит на опоре; нет — свисает
};

struct FCrawlerGait
{
	FCrawlerLimb Limbs[CrawlerGait::LimbCount];
	int32 Plants = 0;                       // сколько раз лапа встала на опору: выросло — шаг (звук)
	FVector LastPlant = FVector::ZeroVector;  // где встала последняя
	int32 LastLimb = 0;                     // и какая

	// Ideal — где лапе стоять сейчас (мир, без опоры), Roots — плечо или бедро, Reach — длина лапы, Velocity — скорость
	// тела. Первый шаг (и после Reset) ставит лапы сразу, без шагов.
	void Advance(float DeltaSeconds, const FVector (&Ideal)[CrawlerGait::LimbCount], const FVector (&Roots)[CrawlerGait::LimbCount],
		const float (&Reach)[CrawlerGait::LimbCount], const FVector& Velocity, const FVector& HoleCentre, float HoleRadius,
		const FCrawlerGaitSettings& Settings);
	void Reset() { bReady = false; }

	// Где лапа сейчас, с дугой шага.
	FVector GetPaw(int32 Limb) const;
	bool IsSwinging(int32 Limb) const { return Limbs[Limb].Swing >= 0; }
	int32 CountSwinging() const;

private:
	bool bReady = false;
};
