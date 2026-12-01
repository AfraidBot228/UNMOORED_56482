#pragma once

#include "CoreMinimal.h"

// Буксир вокруг рубки — сверху, в осях кабины (X — к носу, Y — вправо, Z — вверх, ноль — пол кабины; кабина стоит
// в начале координат мира). Палуба у бортов рубки и на корме — на уровне пола кабины. Вдоль рубки её огораживает глухой
// фальшборт, за рубкой (от X = AftCm к корме) — леера на стойках той же высоты: сквозь них с воды видно палубу и того,
// кто на ней сидит; углы кормы в плане скруглены. За кромкой борт уходит в воду. Впереди рубки — поднятый бак (носовая палуба на высоте подоконника, с леерами
// по краю, AShipExterior): там фигуры не ходят.
// По этому плану стоят борта и корма (ABridgeRoom), фигуры перелезают через фальшборт (UMonsterBody), монстр идёт к окнам
// (AMonsterFigure), а тест Unmoored.Cutscene.Arrivals проверяет, что никто не стоит на открытой воде и не проходит сквозь палубу.
namespace ShipHull
{
	const float DeckZ = 0.f;            // палуба у рубки и на корме
	const float WaterZ = -150.f;        // уровень моря (sea.json, LevelCm)
	const float CabinCm = 200.f;        // стены рубки: |X| и |Y|
	const float SideCm = 283.f;         // середина фальшборта у бортов: |Y|
	const float SternCm = -880.f;       // середина лееров на корме: X
	const float AftCm = -230.f;         // от этого X к корме вместо глухого фальшборта — леера
	const float SternRoundCm = 150.f;   // углы кормы скруглены этим радиусом: транец прямой при |Y| до SideCm - SternRoundCm
	const float BowCm = 230.f;          // дальше к носу — бак
	const float StemCm = 560.f;         // форштевень: дальше — вода
	const float SideRailZ = 100.f;      // верх фальшборта и лееров у бортов
	const float SternRailZ = 80.f;      // на корме поручень ниже: виден кильватерный след
	const float BowDeckZ = 95.f;        // палуба бака — на высоте подоконника; фальшборта у неё нет, только леера
	const float BulwarkHalfCm = 4.f;    // полутолщина фальшборта (и борта под ним)
	// Полоса у фальшборта, где через него перелезают: столько снаружи (висит на борту) и внутри (переступает).
	const float RailOutsideCm = 60.f;
	const float RailInsideCm = 30.f;

	// Дверь в кормовой стене рубки открывается наружу, на корму. Петли — у левого борта (изнутри — у правого косяка), их ось —
	// у наружной стороны полотна: открытая дверь ложится вдоль косяка и проём не перекрывает. Полотно толщиной DoorThicknessCm
	// лежит от оси внутрь, к кабине. По этому плану полотно двигает ABridgeRoom, а тест Unmoored.Cutscene.Arrivals не пускает
	// фигуры сцен сквозь него.
	const FVector2D DoorHingeAt(-188.5f, -41.f);
	const float DoorLeafCm = 82.f;
	const float DoorThicknessCm = 3.f;
	const float DoorOpenDegrees = 90.f;

	// Свободный край полотна, когда дверь открыта на эту долю: 0 — закрыта (край со стороны правого борта, Y +41), 1 — открыта
	// (край в DoorLeafCm от петель к корме).
	inline FVector2D DoorEdge(float Share)
	{
		const float Angle = FMath::DegreesToRadians(DoorOpenDegrees * Share);
		return DoorHingeAt + DoorLeafCm * FVector2D(-FMath::Sin(Angle), FMath::Cos(Angle));
	}

	// Полуширина бака на этом X: от бортов рубки (SideCm при BowCm) к форштевню (StemCm) по четверти эллипса —
	// нос буксира тупой и круглый. По этой линии стоят палуба, леера и кранец бака (AShipExterior).
	inline float BowHalfWidth(float X)
	{
		const float Along = FMath::Clamp((X - BowCm) / (StemCm - BowCm), 0.f, 1.f);
		return SideCm * FMath::Sqrt(1.f - Along * Along);
	}

	enum class EArea : uint8
	{
		Cabin,  // в рубке
		Deck,   // на палубе у бортов рубки или на корме
		Rail,   // у фальшборта: висит на борту или переступает через него
		Water,  // за бортом
		Bow,    // на баке
	};

	// Середина скругления угла кормы (правого; у левого Y с минусом).
	inline FVector2D SternCorner()
	{
		return FVector2D(SternCm + SternRoundCm, SideCm - SternRoundCm);
	}

	// Точка в углу кормы: там кромка — дуга, а не борт и не транец.
	inline bool IsSternCorner(const FVector& Point)
	{
		return Point.X < SternCorner().X && FMath::Abs(Point.Y) > SternCorner().Y;
	}

	// Насколько точка за бортом, по горизонтали: плюс — снаружи от середины фальшборта, минус — над палубой.
	inline float Outside(const FVector& Point)
	{
		if (IsSternCorner(Point))
		{
			return float(FVector2D(Point.X - SternCorner().X, FMath::Abs(Point.Y) - SternCorner().Y).Size()) - SternRoundCm;
		}
		const float Side = Point.X > BowCm ? BowHalfWidth(Point.X) : SideCm;
		return FMath::Max3(FMath::Abs(float(Point.Y)) - Side, SternCm - float(Point.X), float(Point.X) - StemCm);
	}

	// Высота поручня над точкой кромки: у бортов — SideRailZ, на транце — SternRailZ, по дуге угла — плавно между ними.
	inline float RailZ(const FVector& Point)
	{
		if (IsSternCorner(Point))
		{
			const float Turn = FMath::Atan2(float(SternCorner().X - Point.X), float(FMath::Abs(Point.Y) - SternCorner().Y)) / HALF_PI;  // 0 — у борта, 1 — у транца
			return FMath::Lerp(SideRailZ, SternRailZ, FMath::SmoothStep(0.f, 1.f, Turn));
		}
		return FMath::Abs(Point.Y) <= SternCorner().Y ? SternRailZ : SideRailZ;
	}

	// Кромка кормы в плане: от левого борта (X = FromX) к корме, по скруглённому углу, по транцу, по второму углу
	// и вдоль правого борта обратно до FromX. Inset — на столько внутрь от середины лееров (минус — наружу).
	// На каждую дугу — CornerSteps отрезков. По этой линии стоят палуба, борт, ватервейс и леера (AShipExterior),
	// привальный брус (AMenuStage).
	inline TArray<FVector2D> SternEdge(float FromX, float Inset, int32 CornerSteps)
	{
		const FVector2D Corner = SternCorner();
		const float Radius = SternRoundCm - Inset;
		TArray<FVector2D> Edge;
		Edge.Add(FVector2D(FromX, -(SideCm - Inset)));
		for (const float Sign : { -1.f, 1.f })
		{
			for (int32 Step = 0; Step <= CornerSteps; ++Step)
			{
				// Левый угол — от борта к транцу, правый — от транца к борту.
				const float Turn = HALF_PI * (Sign < 0 ? Step : CornerSteps - Step) / CornerSteps;
				Edge.Add(FVector2D(Corner.X - Radius * FMath::Sin(Turn), Sign * (Corner.Y + Radius * FMath::Cos(Turn))));
			}
		}
		Edge.Add(FVector2D(FromX, SideCm - Inset));
		return Edge;
	}

	// Насколько точка снаружи рубки по горизонтали: до ближайшей стены, за углом — до угла; внутри — минус (тест Unmoored.Monster.Outside).
	inline float FromCabin(const FVector& Point)
	{
		const float X = FMath::Abs(float(Point.X)) - CabinCm;
		const float Y = FMath::Abs(float(Point.Y)) - CabinCm;
		return (X <= 0 && Y <= 0) ? FMath::Max(X, Y) : float(FVector2D(FMath::Max(X, 0.f), FMath::Max(Y, 0.f)).Size());
	}

	inline EArea Find(const FVector& Point)
	{
		if (FMath::Abs(Point.X) < CabinCm && FMath::Abs(Point.Y) < CabinCm)
		{
			return EArea::Cabin;
		}
		const float Out = Outside(Point);
		if (Out > RailOutsideCm)
		{
			return EArea::Water;
		}
		if (Point.X > BowCm)
		{
			return EArea::Bow;
		}
		return Out > -RailInsideCm ? EArea::Rail : EArea::Deck;
	}

	// Оборудование кормы выше щиколотки (строит его AShipExterior::AddSternGear): где стоит и сколько места занимает в плане.
	// Фигуры ходят мимо: по оси судна от двери к транцу, наискось с правого борта (APortholeGlimpse), вдоль левого борта
	// у X -440 (главное меню) и через транец при Y от -155 до 60 — там пусто. Низкое (бухта троса, швы, лужи) сюда не входит:
	// через него переступают.
	const FVector2D TowHookAt(-330, -70);       // тумба буксирного гака; сам гак смотрит в корму
	const FVector2D TowHookTipAt(-385, -70);
	const FVector2D SternHatchAt(-670, -125);   // люк с задрайками
	const FVector2D SternVentAt(-470, 240);     // грибок вентиляции
	const FVector2D SternBittsAt(-770, 225);    // кнехт у правого борта; левый — зеркально. Тумбы — на BittsPostCm в стороны по Y
	const float BittsPostCm = 26.f;
	const FVector2D CapstanAt(-740, 95);        // шпиль
	const FVector2D SternLampPostAt(-839, -224); // стойка палубного прожектора у лееров левой раковины: от тени пробуждения (Y -120) — в стороне
	struct FDeckGear
	{
		FVector2D At;
		float Radius;
	};
	const FDeckGear SternGear[] = {
		{ TowHookAt, 27.f }, { TowHookTipAt, 24.f }, { SternHatchAt, 58.f }, { SternVentAt, 20.f }, { CapstanAt, 31.f }, { SternLampPostAt, 6.f },
		{ SternBittsAt + FVector2D(0, BittsPostCm), 15.f }, { SternBittsAt - FVector2D(0, BittsPostCm), 15.f },
		{ FVector2D(SternBittsAt.X, -SternBittsAt.Y + BittsPostCm), 15.f }, { FVector2D(SternBittsAt.X, -SternBittsAt.Y - BittsPostCm), 15.f },
	};

	// Стоит ли точка в оборудовании кормы: ближе BodyHalfCm к его краю.
	inline bool InSternGear(const FVector& Point, float BodyHalfCm)
	{
		for (const FDeckGear& Gear : SternGear)
		{
			if (FVector2D::Distance(FVector2D(Point), Gear.At) < Gear.Radius + BodyHalfCm)
			{
				return true;
			}
		}
		return false;
	}

	// Ближайшая точка на верху фальшборта и куда от неё вода (по горизонтали). У бака фальшборта нет: там false.
	inline bool NearestRail(const FVector& Point, FVector& OutRail, FVector& OutOutward)
	{
		const float Side = FMath::Abs(float(Point.Y)) - SideCm;
		const float Stern = SternCm - float(Point.X);
		if (Point.X > BowCm)
		{
			return false;
		}
		if (IsSternCorner(Point))
		{
			// В углу кормы поручень идёт по дуге: ближайшая точка — на ней, наружу — от середины дуги.
			const float Sign = Point.Y < 0 ? -1.f : 1.f;
			const FVector2D Out = FVector2D(Point.X - SternCorner().X, FMath::Abs(Point.Y) - SternCorner().Y).GetSafeNormal();
			OutOutward = FVector(Out.X, Sign * Out.Y, 0);
			OutRail = FVector(SternCorner().X + Out.X * SternRoundCm, Sign * (SternCorner().Y + Out.Y * SternRoundCm), 0);
			OutRail.Z = RailZ(OutRail);
			return true;
		}
		if (Side >= Stern)
		{
			const float Sign = Point.Y < 0 ? -1.f : 1.f;
			OutRail = FVector(FMath::Clamp(float(Point.X), SternCm, BowCm), Sign * SideCm, SideRailZ);
			OutOutward = FVector(0, Sign, 0);
		}
		else
		{
			OutRail = FVector(SternCm, FMath::Clamp(float(Point.Y), -SideCm, SideCm), SternRailZ);
			OutOutward = FVector(-1, 0, 0);
		}
		return true;
	}
}
