#include "Bridge/CrawlerGait.h"

#include "Bridge/ShipHull.h"

namespace
{
	using namespace CrawlerGait;

	// Соседи лапы: той же пары (руки или ноги) и той же стороны. Пока сосед в воздухе, лапу не поднять.
	const int32 Neighbours[LimbCount][2] = {
		{ RightHand, LeftFoot },
		{ LeftHand, RightFoot },
		{ RightFoot, LeftHand },
		{ LeftFoot, RightHand },
	};
	const float DangleShare = 0.85f;   // свисая, лапа вытянута на столько своей длины
	const float DanglePerSecond = 6.f; // и идёт к этому месту плавно

	// Столы постов вдоль стен (Bridge/BridgeRoom.cpp, Desks): поворот поста, стол вдоль стены от и до, сдвиг к стене.
	// Профиль (Bridge/Desk.cpp): кромка у игрока на 74 см от середины рубки и 72 см над полом, панель под 36° от 75,5 см
	// (75,3 см над полом) до верхней кромки на 105 см, задняя стенка — на 128 см.
	struct FDeskSpan
	{
		float Yaw;
		float FromY;
		float ToY;
		float ShiftX;
	};
	const FDeskSpan DeskSpans[] = { { -90, -95, 128, 0 }, { 0, -128, 128, 0 }, { 90, -128, 95, 0 }, { 180, -188, -50, 62 } };
	const float DeskLipX = 74.f;
	const float DeskLipZ = 72.f;
	const float DeskPanelX = 75.5f;
	const float DeskPanelZ = 75.3f;
	const float DeskSlope = 0.7265f;   // tan 36°
	const float DeskTopZ = 105.f;
	const float DeskBackX = 128.f;
}

bool CrawlerGait::DeskTop(const FVector& Point, float& OutZ)
{
	for (const FDeskSpan& Desk : DeskSpans)
	{
		const FVector Local = FRotator(0, -Desk.Yaw, 0).RotateVector(Point);
		const float X = float(Local.X) - Desk.ShiftX;
		if (X >= DeskLipX && X <= DeskBackX && Local.Y >= Desk.FromY && Local.Y <= Desk.ToY)
		{
			OutZ = X < DeskPanelX ? DeskLipZ : FMath::Min(DeskTopZ, DeskPanelZ + (X - DeskPanelX) * DeskSlope);
			return true;
		}
	}
	return false;
}

bool CrawlerGait::FindFoothold(const FVector& Ideal, const FVector& Root, float Reach, const FVector& HoleCentre, float HoleRadius, FVector& Out)
{
	FVector Point = Ideal;
	if (HoleRadius > 0)
	{
		// Из лужи он вылезает, цепляясь за её край: на её месте пола нет.
		const FVector2D Away(Point.X - HoleCentre.X, Point.Y - HoleCentre.Y);
		if (Away.Size() < HoleRadius)
		{
			const FVector2D Dir = Away.IsNearlyZero() ? FVector2D(1, 0) : Away.GetSafeNormal();
			Point.X = HoleCentre.X + Dir.X * HoleRadius;
			Point.Y = HoleCentre.Y + Dir.Y * HoleRadius;
		}
	}
	FVector Rail;
	FVector Outward;
	float Desk = 0;
	switch (ShipHull::Find(Point))
	{
	case ShipHull::EArea::Cabin:
		Point.Z = DeskTop(Point, Desk) ? Desk : ShipHull::DeckZ;  // у поста — когти на пульте
		break;
	case ShipHull::EArea::Deck:
		Point.Z = ShipHull::DeckZ;
		break;
	case ShipHull::EArea::Bow:
		Point.Z = ShipHull::BowDeckZ;
		break;
	case ShipHull::EArea::Rail:
	case ShipHull::EArea::Water:
		// У фальшборта и за бортом лапа хватается за его верх (у бака фальшборта нет — там только палуба).
		if (!ShipHull::NearestRail(Point, Rail, Outward))
		{
			return false;
		}
		Point = Rail;
		break;
	}
	if (FVector::Dist(Point, Root) > Reach)
	{
		return false;
	}
	Out = Point;
	return true;
}

void FCrawlerGait::Advance(float DeltaSeconds, const FVector (&Ideal)[LimbCount], const FVector (&Roots)[LimbCount], const float (&Reach)[LimbCount],
	const FVector& Velocity, const FVector& HoleCentre, float HoleRadius, const FCrawlerGaitSettings& Settings)
{
	const auto Dangle = [&](int32 Limb)
	{
		return Roots[Limb] + (Ideal[Limb] - Roots[Limb]).GetSafeNormal() * Reach[Limb] * DangleShare;
	};
	if (!bReady)
	{
		bReady = true;
		for (int32 Limb = 0; Limb < LimbCount; ++Limb)
		{
			FCrawlerLimb& Each = Limbs[Limb];
			Each.Swing = -1;
			Each.bSupported = FindFoothold(Ideal[Limb], Roots[Limb], Reach[Limb], HoleCentre, HoleRadius, Each.Contact);
			if (!Each.bSupported)
			{
				Each.Contact = Dangle(Limb);
			}
			Each.To = Each.Contact;
		}
		return;
	}

	// Лапы в воздухе идут к цели; встала — шаг.
	for (int32 Limb = 0; Limb < LimbCount; ++Limb)
	{
		FCrawlerLimb& Each = Limbs[Limb];
		if (Each.Swing < 0)
		{
			continue;
		}
		Each.Swing += DeltaSeconds / FMath::Max(Each.SwingSeconds, 0.05f);
		if (Each.Swing >= 1)
		{
			Each.Swing = -1;
			Each.Contact = Each.To;
			if (Each.bSupported)
			{
				++Plants;
				LastPlant = Each.Contact;
				LastLimb = Limb;
			}
		}
	}

	// Какие лапы пора переставить: стоящие, от которых тело ушло дальше шага, и висящие, которым нашлась опора.
	const float Speed = float(Velocity.Size2D());
	const float Step = FMath::Min(Settings.StepCm + Speed * Settings.StepPerSpeed, Settings.MaxStepCm);
	const float SwingSeconds = FMath::Lerp(Settings.SwingSeconds, Settings.FastSwingSeconds, FMath::Clamp(Speed / Settings.FastSpeed, 0.f, 1.f));
	float Urgency[LimbCount] = {};
	FVector Targets[LimbCount];
	bool bTargetSupported[LimbCount] = {};
	for (int32 Limb = 0; Limb < LimbCount; ++Limb)
	{
		FCrawlerLimb& Each = Limbs[Limb];
		if (Each.Swing >= 0)
		{
			continue;
		}
		const FVector Ahead = Ideal[Limb] + Velocity * SwingSeconds * Settings.Lead;
		bTargetSupported[Limb] = FindFoothold(Ahead, Roots[Limb], Reach[Limb], HoleCentre, HoleRadius, Targets[Limb]);
		if (!Each.bSupported)
		{
			// Висит: тянется к нужному месту, а найдёт опору — переступит на неё.
			Each.Contact = FMath::VInterpTo(Each.Contact, Dangle(Limb), DeltaSeconds, DanglePerSecond);
			Urgency[Limb] = bTargetSupported[Limb] ? 1000.f : 0.f;
			continue;
		}
		const bool bLost = FVector::Dist(Each.Contact, Roots[Limb]) > Reach[Limb] * 1.02f;  // тело ушло — лапа не достаёт
		const float Behind = float(FVector::Dist2D(Each.Contact, Ideal[Limb]));
		Urgency[Limb] = bLost ? 2000.f : (Behind > Step ? Behind : 0.f);
	}
	for (int32 Pass = 0; Pass < LimbCount; ++Pass)
	{
		int32 Best = INDEX_NONE;
		for (int32 Limb = 0; Limb < LimbCount; ++Limb)
		{
			if (Urgency[Limb] > 0 && (Best == INDEX_NONE || Urgency[Limb] > Urgency[Best]))
			{
				Best = Limb;
			}
		}
		if (Best == INDEX_NONE)
		{
			break;
		}
		Urgency[Best] = 0;
		FCrawlerLimb& Each = Limbs[Best];
		const bool bFree = !IsSwinging(Neighbours[Best][0]) && !IsSwinging(Neighbours[Best][1]);
		if (!bFree && Each.bSupported)
		{
			continue;  // соседи в воздухе: подождёт, стоя
		}
		Each.To = bTargetSupported[Best] ? Targets[Best] : Dangle(Best);
		Each.Arc = Settings.ArcCm * FMath::Clamp(float(FVector::Dist(Each.Contact, Each.To)) / Settings.StepCm, 0.4f, 1.6f);
		Each.SwingSeconds = SwingSeconds;
		Each.Swing = 0;
		Each.bSupported = bTargetSupported[Best];
	}
}

FVector FCrawlerGait::GetPaw(int32 Limb) const
{
	const FCrawlerLimb& Each = Limbs[Limb];
	if (Each.Swing < 0)
	{
		return Each.Contact;
	}
	const float Along = FMath::SmoothStep(0.f, 1.f, Each.Swing);
	return FMath::Lerp(Each.Contact, Each.To, double(Along)) + FVector(0, 0, Each.Arc * FMath::Sin(PI * Each.Swing));
}

int32 FCrawlerGait::CountSwinging() const
{
	int32 Count = 0;
	for (const FCrawlerLimb& Each : Limbs)
	{
		Count += Each.Swing >= 0 ? 1 : 0;
	}
	return Count;
}
