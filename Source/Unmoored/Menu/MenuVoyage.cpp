#include "Menu/MenuVoyage.h"

#include "Bridge/ShipHull.h"
#include "Hash/CityHash.h"

namespace
{
	// Монстр взбирается на левом борту между рубкой и первой буксирной аркой (X −560; между арками его силуэт терялся
	// среди их стоек): подтягивается на руках, повисает грудью над планширем и слушает, перелезает на палубу, стоит
	// у борта во весь рост лицом к двери рубки — и садится тут же на палубу; услышал игрока — встаёт (GetFigure).
	// Уходит тем же путём — через планширь в воду. Камера меню стоит с правой раковины и в это время смотрит через
	// него на луну: у борта он — силуэт на лунной дорожке (посреди тёмной палубы его было не разглядеть: чёрный на чёрном).
	// Узел фигуры — на 40 см выше ступней (UMonsterBody): стоя на палубе, он на высоте StandZ; ниже SunkZ он под водой весь.
	const float StandZ = ShipHull::DeckZ + 40.f;
	const float SunkZ = -330.f;
	const float RailX = -440.f;
	const float OutsideY = -(ShipHull::SideCm + 29.f);
	const float DeckY = -(ShipHull::SideCm - 55.f);  // стоит в полушаге от фальшборта: за планширь уже не держится
	// Сев, он ниже стоящего на столько (ноги UMonsterBody прячет под палубой). Садится на корточки, не ниже: камере
	// видно только то, что выше планширя, — у севшего ниже над бортом оставалась одна голова, и рядом с покрышкой-кранцем
	// она читалась второй покрышкой.
	const float SeatDropCm = 26.f;
	const FVector Seat(RailX, DeckY, StandZ - SeatDropCm);
	const FVector2D DoorPoint(-200, 0);        // дверь рубки: к ней он повёрнут
	const float SeatLean = 0.5f;               // сидя, сутулится
	const float SplashZ = -170.f;              // узел прошёл эту высоту — он вышел из воды или ушёл в неё

	struct FKey
	{
		float Seconds;
		FVector Place;
	};
	const FKey Arrive[] = {
		{ 0.0f, FVector(RailX, OutsideY, SunkZ) },
		{ 1.6f, FVector(RailX, OutsideY, -62) },     // плечи у планширя: ладони ложатся на него
		{ 4.2f, FVector(RailX, OutsideY, StandZ) },  // подтянулся: грудь над планширем
		{ 6.4f, FVector(RailX, OutsideY, StandZ) },  // висит на борту и слушает
		{ 7.8f, FVector(RailX, DeckY, StandZ) },     // переступил на палубу
		{ 11.8f, FVector(RailX, DeckY, StandZ) },    // стоит во весь рост
		{ 13.6f, Seat },                             // сел
	};
	const float StandUpSeconds = 1.6f;               // уходя, встаёт за столько
	const FKey Leave[] = {
		{ 0.0f, Seat },
		{ StandUpSeconds, FVector(RailX, DeckY, StandZ) },   // встал
		{ 3.0f, FVector(RailX, OutsideY, StandZ) },  // перешагнул за борт, держится руками
		{ 4.0f, FVector(RailX, OutsideY, -50) },     // спустился на руках
		{ 4.6f, FVector(RailX, OutsideY, SunkZ) },   // отпустил планширь — в воду, с ускорением
	};

	// Точка пути в момент Time: между ключами плавно; последний отрезок ухода — с ускорением (он падает).
	template <int32 Count>
	FVector Sample(const FKey (&Keys)[Count], float Time, bool bFall)
	{
		for (int32 Index = 1; Index < Count; ++Index)
		{
			if (Time < Keys[Index].Seconds)
			{
				const float Alpha = FMath::Clamp((Time - Keys[Index - 1].Seconds) / (Keys[Index].Seconds - Keys[Index - 1].Seconds), 0.f, 1.f);
				const float Eased = (bFall && Index == Count - 1) ? Alpha * Alpha : FMath::SmoothStep(0.f, 1.f, Alpha);
				return FMath::Lerp(Keys[Index - 1].Place, Keys[Index].Place, Eased);
			}
		}
		return Keys[Count - 1].Place;
	}

	template <int32 Count>
	float Length(const FKey (&Keys)[Count])
	{
		return Keys[Count - 1].Seconds;
	}

	// Где стоят вещи в море поперёк курса, см от линии курса (плюс — справа по ходу). Камера идёт справа сзади,
	// в 17 м от линии курса: вещь справа стоит либо между судном и камерой (она проходит по переднему плану), либо
	// дальше камеры; слева — за судном, на фоне лунной дорожки. Судно-призрак — только далеко слева.
	const FVector2D PortSide(1000, 5500);
	const FVector2D StarboardNear(650, 1000);
	const FVector2D CreatureNear(760, 880);  // буй, за которым прячется существо: проходит под самой камерой
	const FVector2D StarboardFar(2800, 4500);
	const FVector2D TrawlerSide(7000, 9500);
	// Ближний план монстра снимается с правой раковины, метрах в пятнадцати за миделем. Пока судно дойдёт до остановки
	// (лампа мигает, двигатель глохнет — ещё метров двадцать хода), вещь из этой полосы у правого борта встала бы
	// у самой камеры. Поэтому он приходит, когда в полосе пусто: поперёк курса и вдоль него от судна, см.
	const FVector2D ClearSide(300, 1250);
	const FVector2D ClearAhead(-300, 1800);
	const float PortShare = 0.4f;          // доля вещей слева
	const float StarboardNearShare = 0.35f;  // и справа между судном и камерой; остальные — справа вдали

	// Он слышит: мышь затихает за MouseFadeSeconds; слышно — когда громкость выше HearShare. Внимание гаснет не сразу.
	// Слышно дольше TurnAfterSeconds — он разворачивается к игроку всем телом; тихо дольше TurnBackSeconds — отворачивается.
	const float MouseFadeSeconds = 0.8f;
	const float HearShare = 0.5f;
	const float AttentionFadeSeconds = 2.8f;
	const float TurnAfterSeconds = 1.2f;
	const float TurnBackSeconds = 3.f;
	const float TurnSeconds = 2.2f;
	const float TurnAwaySeconds = 4.f;

	// Камера вглядывается, пока он близко: приближается за DreadInSeconds и отходит за DreadOutSeconds.
	const float DreadInSeconds = 9.5f;
	const float DreadOutSeconds = 7.f;
	// Свет гаснет на этой доле остановки; лампа села к этой доле тревоги; двигатель схватывает на этой доле пуска.
	const float LampOffShare = 0.55f;
	const float SagShare = 0.6f;
	const float EngineStartShare = 0.4f;

	// Дрейф (после «Побега»): судно без хода медленно водит носом.
	const float DriftYawDegrees = 22.f;
	const float DriftYawSeconds = 140.f;
	// У свай (после «Пробуждения»): помост с сигнальным огнём — у правого борта, в осях кабины.
	const FVector2D MooringPile(-120, 520);
	const int32 FixedCell = MIN_int32;  // вещь не с отрезка пути: стоит, пока меню открыто
}

void UMenuVoyage::Setup(const FMenuData& InMenu, float InViewYaw)
{
	Menu = InMenu;
	ViewYaw = InViewYaw;
}

int32 UMenuVoyage::ChooseStage(const FMenuData& Menu, bool bVoyage, int32 WatchIndex, const FString& LastEnding)
{
	if (!bVoyage && !LastEnding.IsEmpty())
	{
		const int32 After = Menu.Stages.IndexOfByPredicate([&LastEnding](const FMenuStageData& Each) { return Each.Ending == LastEnding; });
		if (After != INDEX_NONE)
		{
			return After;
		}
	}
	int32 Best = 0;
	for (int32 Index = 0; Index < Menu.Stages.Num(); ++Index)
	{
		const FMenuStageData& Each = Menu.Stages[Index];
		const bool bBestIsVoyage = Menu.Stages[Best].Ending.IsEmpty();
		if (Each.Ending.IsEmpty() && Each.FromWatch <= (bVoyage ? WatchIndex : 0) && (!bBestIsVoyage || Each.FromWatch >= Menu.Stages[Best].FromWatch))
		{
			Best = Index;
		}
	}
	return Best;
}

float UMenuVoyage::GetCourseSide(const FMenuData& Menu, float Along)
{
	return Menu.SwingACm * FMath::Sin(2.f * PI * Along / Menu.LengthACm) + Menu.SwingBCm * FMath::Sin(2.f * PI * Along / Menu.LengthBCm);
}

float UMenuVoyage::GetCourseSlope(const FMenuData& Menu, float Along)
{
	return Menu.SwingACm * 2.f * PI / Menu.LengthACm * FMath::Cos(2.f * PI * Along / Menu.LengthACm)
		+ Menu.SwingBCm * 2.f * PI / Menu.LengthBCm * FMath::Cos(2.f * PI * Along / Menu.LengthBCm);
}

void UMenuVoyage::Show(int32 InStage, int32 InSeed)
{
	if (!Menu.Stages.IsValidIndex(InStage))
	{
		return;  // без данных меню показывать нечего
	}
	Stage = InStage;
	Seed = InSeed;
	bShown = true;
	Time = 0;
	Phase = EMenuPhase::Sailing;
	PhaseTime = 0;
	const FMenuStageData& Now = GetStage();
	const bool bSail = Now.Ship == MenuShipIds::Sail;
	NextBoardIn = bSail && Now.BoardFirstSeconds > 0 ? Now.BoardFirstSeconds : -1.f;
	Along = 0;
	Underway = Now.Ship == MenuShipIds::Moored ? 0.f : 1.f;  // меню открывается на ходу: разгона не видно
	CourseAhead = Menu.CourseAheadCm;
	Sag = Dread = Swing = 0;
	bLeaving = false;
	LeaveTime = SitTime = QuietTime = LoudTime = MouseLoud = ClickLeft = Attention = Turn = 0;
	bWasInWater = true;
	bEngineWas = IsEngineOn();  // меню открывается с работающим двигателем: стартера не слышно
	Props.Reset();
	FilledFrom = 0;
	FilledTo = -1;
	MoveShip(0);

	// Вещи, которые стоят всё время: существо в середине круга, помост со сваями у борта.
	if (Now.Ship == MenuShipIds::Loop)
	{
		FMenuProp Middle;
		Middle.Cell = FixedCell;
		Middle.Kind = MenuPropIds::Creature;
		Middle.Sea = GetLoopCenter();
		Props.Add(Middle);
	}
	else if (Now.Ship == MenuShipIds::Moored)
	{
		FMenuProp Pile;
		Pile.Cell = FixedCell;
		Pile.Kind = MenuPropIds::Lantern;
		Pile.Sea = ShipSea + MooringPile.GetRotated(Heading);
		Props.Add(Pile);
	}
	FillSea();
}

void UMenuVoyage::Hide()
{
	bShown = false;
	Props.Reset();
	Phase = EMenuPhase::Sailing;
	Sag = Dread = Swing = 0;
}

void UMenuVoyage::HearMouse(float Speed)
{
	MouseLoud = FMath::Max(MouseLoud, FMath::Clamp(Speed / Menu.MouseLoudShare, 0.f, 1.f));
}

void UMenuVoyage::HearClick()
{
	ClickLeft = Menu.ClickHoldSeconds;
}

bool UMenuVoyage::IsCourseShown() const
{
	const FString& Ship = GetStage().Ship;
	return Ship == MenuShipIds::Sail || Ship == MenuShipIds::Loop;
}

float UMenuVoyage::GetLamp() const
{
	const FString& Ship = GetStage().Ship;
	if (Ship == MenuShipIds::Drift)
	{
		return 0.f;  // судно брошено: света нет
	}
	switch (Phase)
	{
	case EMenuPhase::Stopping: return PhaseTime < Menu.StopSeconds * LampOffShare ? 1.f : 0.f;
	case EMenuPhase::Hush:
	case EMenuPhase::Aboard:
	case EMenuPhase::After:    return 0.f;
	default:                   return 1.f;
	}
}

bool UMenuVoyage::IsEngineOn() const
{
	const FString& Ship = GetStage().Ship;
	if (Ship != MenuShipIds::Sail && Ship != MenuShipIds::Loop)
	{
		return false;
	}
	return Phase == EMenuPhase::Sailing || Phase == EMenuPhase::Dread || (Phase == EMenuPhase::Starting && PhaseTime >= Menu.StartSeconds * EngineStartShare);
}

FMenuFigure UMenuVoyage::GetFigure() const
{
	FMenuFigure Figure;
	if (Phase != EMenuPhase::Aboard)
	{
		return Figure;
	}
	Figure.bShown = true;
	Figure.Place = bLeaving ? Sample(Leave, LeaveTime, true) : Sample(Arrive, PhaseTime, false);
	// Услышал игрока надолго (Turn) — встаёт с палубы и поворачивается к нему; стихло — садится снова. Уходя, встаёт
	// с того места, где был: высота не скачет.
	const float Seated = FMath::Clamp((StandZ - float(Figure.Place.Z)) / SeatDropCm, 0.f, 1.f) * (Figure.Place.Y >= DeckY - 1.f ? 1.f : 0.f);
	const float Risen = FMath::SmoothStep(0.f, 1.f, Turn);
	Figure.Place.Z += Seated * Risen * SeatDropCm;
	Figure.Yaw = FMath::RadiansToDegrees(FMath::Atan2(DoorPoint.Y - float(Figure.Place.Y), DoorPoint.X - float(Figure.Place.X)));
	Figure.Attention = Attention;
	Figure.Turn = Turn;
	Figure.Lean = SeatLean * Seated * (1.f - Risen);  // сидя, сутулится
	return Figure;
}

bool UMenuVoyage::IsStarboardClear() const
{
	return !Props.ContainsByPredicate([this](const FMenuProp& Prop)
	{
		const float Side = float(Prop.Sea.Y) - GetCourseSide(Menu, float(Prop.Sea.X));
		const float Ahead = float(Prop.Sea.X - ShipSea.X);
		return Side > ClearSide.X && Side < ClearSide.Y && Ahead > ClearAhead.X && Ahead < ClearAhead.Y;
	});
}

bool UMenuVoyage::IsFigureWet() const
{
	return Phase == EMenuPhase::Aboard && !bLeaving && PhaseTime < Length(Arrive) + 3.f;
}

void UMenuVoyage::StartPhase(EMenuPhase NewPhase)
{
	Phase = NewPhase;
	PhaseTime = 0;
	if (NewPhase == EMenuPhase::Aboard)
	{
		bLeaving = false;
		LeaveTime = SitTime = QuietTime = LoudTime = Attention = Turn = 0;
		bWasInWater = true;
	}
	else if (NewPhase == EMenuPhase::Sailing)
	{
		NextBoardIn = GetStage().BoardGapSeconds > 0 ? GetStage().BoardGapSeconds : -1.f;
	}
}

void UMenuVoyage::Advance(float DeltaSeconds)
{
	if (!bShown || bCovered || DeltaSeconds <= 0)
	{
		return;
	}
	Time += DeltaSeconds;
	PhaseTime += DeltaSeconds;

	// Что он слышит: мышь затихает сама, щелчок он слушает ещё ClickHoldSeconds.
	ClickLeft = FMath::Max(ClickLeft - DeltaSeconds, 0.f);
	const bool bHeard = FMath::Max(MouseLoud, ClickLeft > 0 ? 1.f : 0.f) > HearShare;
	MouseLoud = FMath::FInterpConstantTo(MouseLoud, 0.f, DeltaSeconds, 1.f / MouseFadeSeconds);
	LoudTime = bHeard ? LoudTime + DeltaSeconds : 0.f;
	QuietTime = bHeard ? 0.f : QuietTime + DeltaSeconds;

	switch (Phase)
	{
	case EMenuPhase::Sailing:
		if (NextBoardIn >= 0)
		{
			// Срок вышел — он приходит, как только у правого борта нет вещей (IsStarboardClear).
			NextBoardIn = FMath::Max(NextBoardIn - DeltaSeconds, 0.f);
			if (NextBoardIn <= 0 && IsStarboardClear())
			{
				NextBoardIn = -1;
				StartPhase(EMenuPhase::Dread);
			}
		}
		break;

	case EMenuPhase::Dread:
		if (PhaseTime >= Menu.DreadSeconds)
		{
			StartPhase(EMenuPhase::Stopping);
		}
		break;

	case EMenuPhase::Stopping:
		if (PhaseTime >= Menu.StopSeconds)
		{
			StartPhase(EMenuPhase::Hush);
		}
		break;

	case EMenuPhase::Hush:
		if (PhaseTime >= Menu.HushSeconds)
		{
			StartPhase(EMenuPhase::Aboard);
		}
		break;

	case EMenuPhase::Aboard:
	{
		// Внимание: услышал — сразу (голова рывком), потом гаснет; слышит долго — разворачивается к игроку.
		Attention = bHeard ? 1.f : FMath::FInterpConstantTo(Attention, 0.f, DeltaSeconds, 1.f / AttentionFadeSeconds);
		const bool bTurned = LoudTime >= TurnAfterSeconds || (Turn > 0 && QuietTime < TurnBackSeconds);
		Turn = FMath::FInterpConstantTo(Turn, bTurned ? 1.f : 0.f, DeltaSeconds, 1.f / (bTurned ? TurnSeconds : TurnAwaySeconds));
		if (!bLeaving)
		{
			// Сидит не меньше SitSeconds и пока слышит игрока, но не дольше SitMaxSeconds.
			if (PhaseTime >= Length(Arrive))
			{
				SitTime += DeltaSeconds;
				if ((SitTime >= Menu.SitSeconds && QuietTime >= Menu.QuietSeconds) || SitTime >= Menu.SitMaxSeconds)
				{
					bLeaving = true;
					LeaveTime = 0;
				}
			}
		}
		else
		{
			LeaveTime += DeltaSeconds;
			if (LeaveTime >= Length(Leave))
			{
				StartPhase(EMenuPhase::After);
			}
		}
		// Всплеск: он вышел из воды или ушёл в неё.
		const bool bInWater = GetFigure().Place.Z < SplashZ;
		if (Phase == EMenuPhase::Aboard && bInWater != bWasInWater)
		{
			bWasInWater = bInWater;
			++Splashes;
		}
		break;
	}

	case EMenuPhase::After:
		if (PhaseTime >= Menu.AfterSeconds)
		{
			StartPhase(EMenuPhase::Starting);
		}
		break;

	case EMenuPhase::Starting:
		if (PhaseTime >= Menu.StartSeconds)
		{
			StartPhase(EMenuPhase::Sailing);
		}
		break;
	}

	// Лампа садится в тревогу и держится севшей, пока свет не погас; загоревшись снова, выравнивается за пуск.
	const bool bSagging = Phase == EMenuPhase::Dread || Phase == EMenuPhase::Stopping;
	Sag = FMath::FInterpConstantTo(Sag, bSagging ? 1.f : 0.f, DeltaSeconds, 1.f / (bSagging ? Menu.DreadSeconds * SagShare : Menu.StartSeconds));

	// Курс впереди стирается в тишине и рисуется снова при пуске.
	const bool bCourse = Phase == EMenuPhase::Sailing || Phase == EMenuPhase::Dread || Phase == EMenuPhase::Stopping || Phase == EMenuPhase::Starting;
	CourseAhead = FMath::FInterpConstantTo(CourseAhead, bCourse ? Menu.CourseAheadCm : 0.f, DeltaSeconds,
		Menu.CourseAheadCm / (bCourse ? Menu.StartSeconds : Menu.HushSeconds));

	// Камера идёт к борту, когда двигатель заглох (как гаснет свет, видно ещё с общего плана), держит борт, пока он
	// на борту, и ещё пустой борт, когда он ушёл в воду (After): уход виден целиком, а отходит она, когда зажигается свет.
	const bool bStopped = Phase == EMenuPhase::Stopping || Phase == EMenuPhase::Hush || Phase == EMenuPhase::Aboard || Phase == EMenuPhase::After;
	Dread = FMath::FInterpConstantTo(Dread, bStopped ? 1.f : 0.f, DeltaSeconds, 1.f / (bStopped ? DreadInSeconds : DreadOutSeconds));
	// Без хода судно не слушается руля: его разворачивает бортом к луне; пошло — возвращается на курс.
	Swing = FMath::FInterpConstantTo(Swing, bStopped ? 1.f : 0.f, DeltaSeconds, 1.f / FMath::Max(Menu.SwingSeconds, 0.1f));

	// Судно набирает и теряет ход плавно; ещё одна секунда хода в тревогу — и двигатель глохнет.
	const bool bGo = GetStage().Ship != MenuShipIds::Moored && (Phase == EMenuPhase::Sailing || Phase == EMenuPhase::Dread
		|| (Phase == EMenuPhase::Starting && IsEngineOn()) || GetStage().Ship == MenuShipIds::Drift);
	Underway = FMath::FInterpConstantTo(Underway, bGo ? 1.f : 0.f, DeltaSeconds, 1.f / Menu.UnderwaySeconds);
	if (IsEngineOn() && !bEngineWas)
	{
		++Starts;  // двигатель завёлся: стартер
	}
	bEngineWas = IsEngineOn();
	MoveShip(DeltaSeconds);
	FillSea();
}

void UMenuVoyage::MoveShip(float DeltaSeconds)
{
	const FString& Ship = GetStage().Ship;
	if (Ship == MenuShipIds::Loop)
	{
		// Круг вправо: нос всё время поворачивает, судно возвращается туда, откуда вышло.
		Along += Menu.ShipSpeedCm * Underway * DeltaSeconds;
		const float Angle = Along / Menu.LoopRadiusCm;
		ShipSea = FVector2D(Menu.LoopRadiusCm * FMath::Sin(Angle), Menu.LoopRadiusCm * (1 - FMath::Cos(Angle)));
		Heading = FRotator::NormalizeAxis(FMath::RadiansToDegrees(Angle));
		return;
	}
	if (Ship != MenuShipIds::Sail)
	{
		// Дрейф и стоянка: курса нет. В дрейфе судно едва ползёт и медленно водит носом.
		const bool bDrift = Ship == MenuShipIds::Drift;
		Along += bDrift ? Menu.ShipSpeedCm * Menu.DriftSpeedShare * Underway * DeltaSeconds : 0.f;
		ShipSea = FVector2D(Along, 0);
		Heading = bDrift ? DriftYawDegrees * FMath::Sin(2.f * PI * Time / DriftYawSeconds) : 0.f;
		return;
	}
	// По курсу: скорость — вдоль линии курса, поэтому путь вдоль оси растёт медленнее на поворотах.
	const float Slope = GetCourseSlope(Menu, Along);
	Along += Menu.ShipSpeedCm * Underway * DeltaSeconds / FMath::Sqrt(1 + Slope * Slope);
	ShipSea = FVector2D(Along, GetCourseSide(Menu, Along));
	const float Course = FMath::RadiansToDegrees(FMath::Atan(GetCourseSlope(Menu, Along)));
	Heading = FMath::Lerp(Course, ViewYaw + Menu.BoardBowDegrees, FMath::SmoothStep(0.f, 1.f, Swing));
}

float UMenuVoyage::Chance(int32 Cell, int32 Salt) const
{
	// Хеш с лавинным эффектом: соседние отрезки и соседние зёрна дают несвязанные доли. Простое сложение хешей давало
	// почти одно и то же море при любом зерне, а контрольная сумма CRC линейна — с ней море повторялось каждые четыре
	// отрезка (тест ловит обе ошибки).
	const int32 Key[3] = { Cell, Salt, Seed };
	return (CityHash32(reinterpret_cast<const char*>(Key), sizeof(Key)) >> 8) / float(0x1000000);
}

bool UMenuVoyage::MakeProp(int32 Cell, FMenuProp& OutProp) const
{
	const FMenuStageData& Now = GetStage();
	const bool bCourse = Now.Ship == MenuShipIds::Sail;
	const float Where = (Cell + 0.2f + 0.6f * Chance(Cell, 4)) * Now.CellCm;
	const float Side = bCourse ? GetCourseSide(Menu, Where) : 0.f;
	const float Slope = bCourse ? GetCourseSlope(Menu, Where) : 0.f;
	const FVector2D Across = FVector2D(-Slope, 1).GetSafeNormal();  // вправо от курса
	const auto Between = [this, Cell](const FVector2D& Range) { return FMath::Lerp(Range.X, Range.Y, double(Chance(Cell, 6))); };

	OutProp.Cell = Cell;
	OutProp.Yaw = 360.f * Chance(Cell, 7);
	OutProp.bCreature = false;
	float Offset = 0;
	if (Chance(Cell, 2) < Now.PropChance && Now.Props.Num() > 0)
	{
		OutProp.Kind = Now.Props[FMath::Min(int32(Chance(Cell, 3) * Now.Props.Num()), Now.Props.Num() - 1)];
		const float Lot = Chance(Cell, 5);
		// Буй, за которым прячется существо, стоит между судном и камерой и проходит под самой камерой: у дальнего буя
		// голову и глаза было бы не разглядеть.
		OutProp.bCreature = OutProp.Kind.StartsWith(MenuPropIds::Buoy) && (bForceCreature || Chance(Cell, 8) < Now.CreatureChance);
		Offset = OutProp.Kind.StartsWith(MenuPropIds::Trawler) ? -Between(TrawlerSide)
			: (OutProp.bCreature ? Between(CreatureNear)
				: (Lot < PortShare ? -Between(PortSide) : (Lot < PortShare + StarboardNearShare ? Between(StarboardNear) : Between(StarboardFar))));
	}
	else
	{
		return false;
	}
	OutProp.Sea = FVector2D(Where, Side) + Across * Offset;
	return true;
}

void UMenuVoyage::FillSea()
{
	const FMenuStageData& Now = GetStage();
	if (Now.Ship != MenuShipIds::Sail && Now.Ship != MenuShipIds::Drift)
	{
		return;  // круг и стоянка: вещи стоят с самого начала
	}
	// Отрезки пути от «позади» до «впереди»: новые впереди получают свою вещь, ушедшие назад её теряют.
	const int32 From = FMath::FloorToInt32((Along - Menu.BehindCm) / Now.CellCm);
	const int32 To = FMath::FloorToInt32((Along + Menu.AheadCm) / Now.CellCm);
	if (FilledTo < FilledFrom)
	{
		FilledFrom = From;
		FilledTo = From - 1;
	}
	for (int32 Cell = FilledTo + 1; Cell <= To; ++Cell)
	{
		FMenuProp Prop;
		if (MakeProp(Cell, Prop))
		{
			Props.Add(Prop);
		}
	}
	FilledTo = FMath::Max(FilledTo, To);
	FilledFrom = From;
	Props.RemoveAll([From](const FMenuProp& Prop) { return Prop.Cell != FixedCell && Prop.Cell < From; });
}
