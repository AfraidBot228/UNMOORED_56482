#include "Monster/MonsterSystem.h"

#include "Ship/ShipState.h"

namespace
{
	// Курсор двигали за последние столько секунд — мышь движется: сдвиги приходят рывками, не в каждом кадре.
	// Стоящая мышь не шумит никогда (решение пользователя 26.11): круг тишины не уплывает от курсора.
	const float MovingSeconds = 0.25f;

	// Рука: курсор, ушедший от места на столько точек, отводит голову на всю HeadLeanCm; вверх голова идёт меньше, чем вниз и вбок.
	const float HeadLeanPoints = 220.f;
	const float HeadUpShare = 0.3f;
	const float HeadSpeedSmoothing = 10.f;  // скорость головы сглажена: мышь двигает курсор рывками по кадрам
}

void UMonsterSystem::Setup(UShipState* InShip, const FBalanceData& InBalance, const TArray<FWatchData>& InWatches)
{
	Ship = InShip;
	Balance = InBalance;
	Watches = InWatches;
}

void UMonsterSystem::SetCursor(const FVector2f& Point)
{
	SinceMoved = Point != Cursor ? 0.f : SinceMoved;
	Cursor = Point;
}

void UMonsterSystem::SetGaze(bool bLooking)
{
	bGaze = bLooking;
}

void UMonsterSystem::SetHoldingBreath(bool bHold)
{
	if (!bHold)
	{
		bBreathBlocked = false;  // отпустил после шумного вдоха — можно задерживать снова
	}
	bHoldingBreath = bHold;
}

void UMonsterSystem::OnClick()
{
	const float Felt = (Ship && Ship->IsInstalled(FindIds::Felt)) ? Balance.FeltClickMultiplier : 1.f;
	AddNoise(Balance.ClickNoise * Felt);
}

ECheckResult JudgeCheck(float Needle, float ZoneFrom, float GoodDegrees, float GreatDegrees)
{
	const float Into = Needle - ZoneFrom;  // сколько стрелка прошла по белой зоне
	if (Into < 0 || Into >= GoodDegrees)
	{
		return ECheckResult::Miss;
	}
	return Into < GreatDegrees ? ECheckResult::Great : ECheckResult::Good;
}

bool UMonsterSystem::PressCheck()
{
	if (!IsCheckOpen())
	{
		return false;
	}
	// Пока звучит звон, кольца ещё нет: щелчок пропадает — и не шумит, и не нажимает прибор.
	if (GetNeedle() >= 0)
	{
		const FMonsterData& Monster = *GetMonster();
		FinishCheck(JudgeCheck(GetNeedle(), CheckZone, Monster.DoorGoodDegrees, Monster.DoorGreatDegrees));
	}
	return true;
}

const FMonsterData* UMonsterSystem::GetMonster() const
{
	return (Ship && Watches.IsValidIndex(Ship->GetWatchIndex())) ? &Watches[Ship->GetWatchIndex()].Monster : nullptr;
}

EMonsterVisit UMonsterSystem::GetVisitKind() const
{
	return GetVisitKind(Visit);
}

EMonsterVisit UMonsterSystem::GetVisitKind(int32 Index) const
{
	const FMonsterData* Monster = GetMonster();
	if (!Monster)
	{
		return EMonsterVisit::Calm;
	}
	return Index == Monster->DoorVisit ? EMonsterVisit::Door : (Index == Monster->HandVisit ? EMonsterVisit::Hand : EMonsterVisit::Calm);
}

float UMonsterSystem::GetWarnSeconds(int32 Index) const
{
	const FMonsterData* Monster = GetMonster();
	if (!Monster)
	{
		return 0;
	}
	const float Extra = Ship->IsInstalled(FindIds::PocketWatch) ? Balance.PocketWatchExtraWarnSeconds : 0.f;
	return (GetVisitKind(Index) == EMonsterVisit::Door ? Balance.DoorWarnSeconds : Monster->WarnSeconds) + Extra;
}

float UMonsterSystem::GetListenSeconds(int32 Index) const
{
	const FMonsterData* Monster = GetMonster();
	if (!Monster)
	{
		return 0;
	}
	return GetVisitKind(Index) == EMonsterVisit::Door ? GetDoorListenSeconds(Balance, *Monster) : Monster->ListenSeconds;
}

float UMonsterSystem::GetDoorListenSeconds(const FBalanceData& InBalance, const FMonsterData& Monster)
{
	// Кольцо последнего рывка идёт, пока стрелка не пройдёт круг; потом он слушает ещё немного и уходит.
	return GetCheckTime(Monster, Monster.DoorStrikes.Num() - 1) + InBalance.DoorCheckLeadSeconds + Monster.DoorCheckSeconds + InBalance.DoorTailSeconds;
}

float UMonsterSystem::GetStartAt() const
{
	return bVisited ? GapNow : GetMonster()->FirstVisitSeconds;
}

bool UMonsterSystem::IsFinalOver() const
{
	return Ship->IsNightFinal() && Ship->GetNightFinalLeft() <= 0;
}

float UMonsterSystem::PlanFinalGap() const
{
	// Оставшиеся приходы (услышанный приход учения повторится: Visit ещё не вырос) делят поровну время до рассвета за
	// вычетом их самих и тишины в конце. Ночь, которую ждёт «дверь открыта», оставляет перед последним приходом паузу на неё,
	// остальные паузы короче. Короче NightFinalMinGapSeconds паузы нет: не уложились — последний приход не успеет до рассвета.
	const FMonsterData* Monster = GetMonster();
	const int32 Left = Monster->Visits - Visit;
	if (Left <= 0)
	{
		return 0;
	}
	float Free = Ship->GetNightFinalLeft() - Balance.NightFinalQuietSeconds;
	for (int32 Index = Visit; Index < Monster->Visits; ++Index)
	{
		Free -= GetWarnSeconds(Index) + GetListenSeconds(Index) + Balance.MonsterLeaveSeconds;
	}
	float Gap = Free / Left;
	if (Ship->IsDoorAwaited() && Left > 1 && Gap < Balance.NightFinalDoorGapSeconds)
	{
		Gap = (Free - Balance.NightFinalDoorGapSeconds) / (Left - 1);
	}
	return FMath::Max(Gap, Balance.NightFinalMinGapSeconds);
}

float UMonsterSystem::GetDread() const
{
	const FMonsterData* Monster = GetMonster();
	if (!Monster || State != EMonsterState::Away || Visit >= Monster->Visits || !Ship->IsWatchActive() || Balance.DreadSeconds <= 0 || IsFinalOver())
	{
		return 0;
	}
	const float Left = GetStartAt() - Timer;
	return FMath::Clamp(1.f - Left / Balance.DreadSeconds, 0.f, 1.f);
}

void UMonsterSystem::AddNoise(float Amount)
{
	// Шум считается, только пока он слушает. Снаружи он слышит хуже (Hearing).
	if (State != EMonsterState::Listen || !GetMonster())
	{
		return;
	}
	Noise = FMath::Min(Noise + Amount * GetMonster()->Hearing, 1.f);
	if (Noise >= 1.f && GetMonster()->Rehearsal)
	{
		// Учение: услышал — уходит, не тронув; этот приход повторится (Visit не растёт).
		bHeard = true;
		StartState(EMonsterState::Leave);
	}
	else if (Noise >= 1.f)
	{
		Ship->SetCaught(GetVisitKind() == EMonsterVisit::Door ? ECatch::Door : ECatch::Heard);  // у двери — услышал и выбил её
	}
}

void UMonsterSystem::StartState(EMonsterState NewState)
{
	State = NewState;
	Timer = 0;
	BoltGoal = NewState == EMonsterState::Leave ? 0.f : BoltGoal;  // он ушёл — засов задвигают до упора
	if (NewState == EMonsterState::Listen)
	{
		CalmAnchor = Cursor;  // пока он подходил, круг шёл за курсором; слушает — круг встал вокруг него
		Strikes = Misses = Greats = Checks = Loose = 0;
		CheckResult = ECheckResult::None;
		SinceStrike = 1000;
		HeadAnchor = Cursor;
		Head = Aim = FVector2f::ZeroVector;
		HeadSpeed = 0;
	}
}

void UMonsterSystem::Advance(float DeltaSeconds)
{
	if (!Ship)
	{
		return;  // Setup не звали: данные игры не загрузились, слушать некому
	}
	const FMonsterData* Monster = GetMonster();
	if (!Monster || !Ship->IsWatchActive())
	{
		State = EMonsterState::Away;
		Ship->SetMonsterNear(false);
		Ship->SetMonsterDue(false);
		bRestless = false;
		return;
	}
	// Новая вахта (или та же заново) — расписание с начала.
	if (Ship->GetWatchStarts() != SeenStarts)
	{
		SeenStarts = Ship->GetWatchStarts();
		StartState(EMonsterState::Away);
		Visit = FirstVisit;
		Noise = 0;
		Air = 1;
		bHeard = false;
		bVisited = false;
		bFinalPlanned = false;
		Repeats = 0;
		Bolt = BoltGoal = 0;
	}

	// 1. Дыхание. Задержал — воздух тает; кончился — шумный вдох, и пока кнопку не отпустят, снова не задержать.
	const float AirSeconds = Balance.AirSeconds * (Ship->IsInstalled(FindIds::Scarf) ? Balance.ScarfAirMultiplier : 1.f);
	if (IsHoldingBreath())
	{
		Air -= DeltaSeconds / AirSeconds;
		if (Air <= 0)
		{
			Air = 0;
			bBreathBlocked = true;
			AddNoise(Balance.GaspNoise);
		}
	}
	else
	{
		Air = FMath::Min(Air + DeltaSeconds / Balance.AirRecoverSeconds, 1.f);
	}

	// 2. Засов садится в гнездо не быстрее BoltSharePerSecond (Great, он ушёл); промах выбивает его сразу.
	Bolt = FMath::FInterpConstantTo(Bolt, BoltGoal, DeltaSeconds, Balance.BoltSharePerSecond);

	// 3. Расписание прихода. Начался финал ночи — пауза, что идёт, заново считается от этого мига под оставшиеся приходы;
	//    уже начатая тревога и приход, который идёт, доигрываются.
	if (Ship->IsNightFinal() && !bFinalPlanned)
	{
		bFinalPlanned = true;
		if (State == EMonsterState::Away && Visit < Monster->Visits && Timer < GetStartAt() - Balance.DreadSeconds)
		{
			GapNow = Timer + PlanFinalGap();
			bVisited = true;
		}
	}
	Timer += DeltaSeconds;
	SinceStrike += DeltaSeconds;
	SinceResult += DeltaSeconds;
	SinceMoved += DeltaSeconds;
	bool bDue = false;
	switch (State)
	{
	case EMonsterState::Away:
	{
		// Пока дверь открыта (задача 34), приход не начинается — и тревога перед ним тоже: часы стоят у её начала, а система
		// сцен закроет дверь, как только той не будет в кадре (UShipState::IsMonsterDue). Таймер финала вышел — до рассвета
		// он больше не придёт.
		const float StartAt = GetStartAt();
		const float DreadAt = StartAt - FMath::Max(Balance.DreadSeconds, 0.f);
		const bool bAhead = Visit < Monster->Visits && !IsFinalOver();
		bDue = bAhead && Timer >= DreadAt && Ship->IsDoorAjar();
		if (bDue)
		{
			Timer = DreadAt;
		}
		else if (bAhead && Timer >= StartAt)
		{
			StartState(EMonsterState::Approach);
		}
		break;
	}
	case EMonsterState::Approach:
		if (Timer >= GetWarnSeconds())
		{
			StartState(EMonsterState::Listen);
		}
		break;
	case EMonsterState::Listen:
		// У двери — скилл-чеки по расписанию DoorStrikes; стрелка прошла круг без нажатия — промах.
		if (GetVisitKind() == EMonsterVisit::Door)
		{
			if (IsCheckOpen() && GetNeedle() >= 360.f)
			{
				FinishCheck(ECheckResult::Miss);
			}
			if (Checks < Monster->DoorStrikes.Num() && Timer >= GetCheckTime(*Monster, Checks))
			{
				StartCheck();
			}
		}
		if (Timer >= GetListenSeconds())
		{
			StartState(EMonsterState::Leave);
		}
		break;
	case EMonsterState::Leave:
		if (Timer >= Balance.MonsterLeaveSeconds)
		{
			// Учение повторяет услышанный приход не больше RehearsalRepeats раз за ночь: ночь обязана кончиться.
			// В финале ночи пауза — под оставшиеся приходы и время до рассвета.
			const bool bRepeat = bHeard && Repeats < Balance.RehearsalRepeats;
			StartState(EMonsterState::Away);
			Repeats += bRepeat ? 1 : 0;
			Visit += bRepeat ? 0 : 1;
			bHeard = false;
			bVisited = true;
			GapNow = Ship->IsNightFinal() ? PlanFinalGap() : Monster->GapSeconds;
		}
		break;
	}

	// Все приходы позади (или вышел таймер финала) — до рассвета он не вернётся. Пока он идёт к судну (тревога нарастает)
	// и рядом, события вахты ждут (UCutsceneSystem).
	if (State == EMonsterState::Away && (Visit >= Monster->Visits || IsFinalOver()))
	{
		Ship->SetMonsterGone();
	}
	Ship->SetMonsterNear(State != EMonsterState::Away || GetDread() > 0);
	Ship->SetMonsterVisitsLeft(Ship->IsMonsterGone() ? 0 : FMath::Max(Monster->Visits - Visit, 0));
	Ship->SetMonsterDue(bDue);

	// 4. Шум. Системы оставили его в состоянии (искра); остальное — то, что игрок делает и что запитано.
	const float Pending = Ship->TakeNoise();
	FVector2f Center;
	float Radius = 0;
	bRestless = State == EMonsterState::Listen && SinceMoved < MovingSeconds && GetCalm(Center, Radius) && FVector2f::Distance(Cursor, Center) > Radius;
	if (State != EMonsterState::Listen)
	{
		Noise = FMath::Max(Noise - Balance.NoiseDecayPerSecond * DeltaSeconds, 0.f);
		return;
	}
	if (GetVisitKind() == EMonsterVisit::Door)
	{
		AddNoise(Pending);  // он за дверью и колотит в неё: слышит только щелчки и лязг засова
		return;
	}
	if (GetVisitKind() == EMonsterVisit::Hand)
	{
		AdvanceHand(DeltaSeconds);
		if (State != EMonsterState::Listen || Ship->IsCaught())
		{
			return;
		}
	}
	const float Oilcan = Ship->IsInstalled(FindIds::Oilcan) ? Balance.OilcanNoiseMultiplier : 1.f;
	float PerSecond = 0;
	PerSecond += bRestless ? (GetVisitKind() == EMonsterVisit::Hand ? Balance.HeadNoisePerSecond : Balance.MouseNoisePerSecond) : 0.f;
	PerSecond += IsHoldingBreath() ? 0.f : Balance.BreathNoisePerSecond;
	PerSecond += IsGazing() ? Balance.GazeNoisePerSecond : 0.f;
	PerSecond += Ship->IsWorking(EConsumer::Engine) ? Balance.EngineNoisePerSecond * Oilcan : 0.f;
	PerSecond += Ship->IsWorking(EConsumer::Winch) ? Balance.WinchNoisePerSecond * Oilcan : 0.f;
	PerSecond += Ship->IsWorking(EConsumer::Radio) ? Balance.RadioNoisePerSecond : 0.f;
	AddNoise(Pending + PerSecond * DeltaSeconds);
}

void UMonsterSystem::AdvanceHand(float DeltaSeconds)
{
	// Голова — за курсором от места, где он был, когда рука пошла; не дальше HeadLeanCm от середины, вверх — меньше.
	const FVector2f Offset = (Cursor - HeadAnchor) * (Balance.HeadLeanCm / HeadLeanPoints);
	FVector2f Goal(Offset.X, FMath::Min(-Offset.Y, Balance.HeadLeanCm * HeadUpShare));
	Goal = Goal.GetClampedToMaxSize(Balance.HeadLeanCm);
	const float Instant = DeltaSeconds > 0 ? FVector2f::Distance(Goal, Head) / DeltaSeconds : 0.f;
	HeadSpeed = FMath::FInterpTo(HeadSpeed, Instant, DeltaSeconds, HeadSpeedSmoothing);
	Head = Goal;
	bRestless = HeadSpeed > Balance.HeadQuietCmPerSecond;

	// Рука ведёт за головой медленнее, чем голова может уйти, — пока не дотянулась; дотянулась — шарит там, где застала.
	if (Timer < Balance.HandReachSeconds)
	{
		const FVector2f ToHead = Head - Aim;
		Aim += ToHead.GetClampedToMaxSize(Balance.HandAimCmPerSecond * DeltaSeconds);
	}
	else if (Timer < Balance.HandReachSeconds + Balance.HandGraspSeconds && FVector2f::Distance(Head, Aim) < Balance.HandTouchCm)
	{
		Ship->SetCaught(ECatch::Hand);
	}
}

float UMonsterSystem::GetCheckTime(const FMonsterData& Monster, int32 Index)
{
	float Seconds = 0;
	for (int32 Each = 0; Each <= Index && Each < Monster.DoorStrikes.Num(); ++Each)
	{
		Seconds += Monster.DoorStrikes[Each];
	}
	return Seconds;
}

float UMonsterSystem::GetNeedle() const
{
	const FMonsterData* Monster = GetMonster();
	if (!Monster || Checks == 0)
	{
		return -1;
	}
	const float Ring = Timer - GetCheckTime(*Monster, Checks - 1) - Balance.DoorCheckLeadSeconds;
	return Ring < 0 ? -1.f : 360.f * Ring / Monster->DoorCheckSeconds;
}

void UMonsterSystem::StartCheck()
{
	// Звон: он взялся за ручку. Белая зона — случайно, целиком между DoorZoneFromDegrees и DoorZoneToDegrees.
	++Checks;
	CheckResult = ECheckResult::None;
	CheckZone = FMath::FRandRange(Balance.DoorZoneFromDegrees, Balance.DoorZoneToDegrees - GetMonster()->DoorGoodDegrees);
}

void UMonsterSystem::FinishCheck(ECheckResult Result)
{
	// Он рванул дверь: удар, дверь вздрагивает. Great — засов садится до упора, Good — стоит, промах — лязг, засов выбит
	// на деление; вышел весь — дверь открыта.
	CheckResult = Result;
	CheckNeedle = FMath::Min(GetNeedle(), 360.f);
	SinceResult = 0;
	++Strikes;
	SinceStrike = 0;
	const int32 Fails = GetMonster()->DoorFails;
	if (Result == ECheckResult::Great)
	{
		++Greats;
		Loose = 0;
		BoltGoal = 0;
	}
	else if (Result == ECheckResult::Miss)
	{
		++Misses;
		Loose = FMath::Min(Loose + 1, Fails);
		Bolt = BoltGoal = float(Loose) / Fails;
		AddNoise(Balance.DoorMissNoise);
	}
	if (Loose >= Fails)
	{
		Ship->SetCaught(ECatch::Door);
	}
}

bool UMonsterSystem::GetLoudDevice(EConsumer& OutConsumer) const
{
	if (!Ship || GetVisitKind() == EMonsterVisit::Door)
	{
		return false;  // ломясь в дверь, он слышит только щелчки и засов
	}
	// Те же три, что копят шум в Advance.
	for (const EConsumer Consumer : { EConsumer::Engine, EConsumer::Winch, EConsumer::Radio })
	{
		if (Ship->IsWorking(Consumer))
		{
			OutConsumer = Consumer;
			return true;
		}
	}
	return false;
}

bool UMonsterSystem::IsInside() const
{
	const FMonsterData* Monster = GetMonster();
	return Monster && Monster->Inside && GetVisitKind() != EMonsterVisit::Door;
}

float UMonsterSystem::GetYaw() const
{
	const FMonsterData* Monster = GetMonster();
	if (GetVisitKind() != EMonsterVisit::Calm)
	{
		return 180.f;  // дверь — в кормовой стене; руку он тянет из прохода к ней: там между ним и игроком нет стола
	}
	return (Monster && Monster->Yaws.Num() > 0) ? Monster->Yaws[Visit % Monster->Yaws.Num()] : 0.f;
}

float UMonsterSystem::GetStateShare() const
{
	switch (State)
	{
	case EMonsterState::Approach: return FMath::Clamp(Timer / GetWarnSeconds(), 0.f, 1.f);
	case EMonsterState::Listen:   return FMath::Clamp(Timer / GetListenSeconds(), 0.f, 1.f);
	case EMonsterState::Leave:    return FMath::Clamp(Timer / Balance.MonsterLeaveSeconds, 0.f, 1.f);
	default:                      return 0;
	}
}

bool UMonsterSystem::SensesGaze() const
{
	const FMonsterData* Monster = GetMonster();
	return Monster && Monster->GazeFromVisit >= 0 && Visit >= Monster->GazeFromVisit;
}

bool UMonsterSystem::GetCalm(FVector2f& OutCenter, float& OutRadius) const
{
	const FMonsterData* Monster = GetMonster();
	if (!Monster || Monster->CalmRadius <= 0 || GetVisitKind() != EMonsterVisit::Calm
		|| (State != EMonsterState::Approach && State != EMonsterState::Listen))
	{
		return false;
	}
	OutCenter = GetCalmCenter();
	OutRadius = GetCalmRadius();
	return true;
}

FVector2f UMonsterSystem::GetCalmCenter() const
{
	return State == EMonsterState::Listen ? CalmAnchor : Cursor;
}

float UMonsterSystem::GetCalmRadius() const
{
	const float Shrink = State == EMonsterState::Listen ? FMath::SmoothStep(0.f, 1.f, Timer / GetListenSeconds()) : 0.f;
	return GetMonster()->CalmRadius * FMath::Lerp(1.f, GetMonster()->CalmShrink, Shrink);
}

bool UMonsterSystem::IsBanging() const
{
	return State == EMonsterState::Listen && GetVisitKind() == EMonsterVisit::Door;
}

bool UMonsterSystem::IsCheckOpen() const
{
	return IsBanging() && Checks > 0 && CheckResult == ECheckResult::None;
}

bool UMonsterSystem::GetCheck(FDoorCheck& Out) const
{
	if (!IsBanging() || Checks == 0)
	{
		return false;
	}
	const FMonsterData& Monster = *GetMonster();
	Out.Since = Timer - GetCheckTime(Monster, Checks - 1);
	Out.Needle = CheckResult == ECheckResult::None ? GetNeedle() : CheckNeedle;
	Out.ZoneFrom = CheckZone;
	Out.GoodDegrees = Monster.DoorGoodDegrees;
	Out.GreatDegrees = Monster.DoorGreatDegrees;
	Out.Result = CheckResult;
	Out.SinceResult = SinceResult;
	return true;
}

float UMonsterSystem::GetStrain() const
{
	if (!IsCheckOpen())
	{
		return 0;
	}
	const FMonsterData& Monster = *GetMonster();
	return FMath::Clamp((Timer - GetCheckTime(Monster, Checks - 1)) / (Balance.DoorCheckLeadSeconds + Monster.DoorCheckSeconds), 0.f, 1.f);
}

bool UMonsterSystem::IsReaching() const
{
	return State == EMonsterState::Listen && GetVisitKind() == EMonsterVisit::Hand;
}

float UMonsterSystem::GetReach() const
{
	if (!IsReaching())
	{
		return 0;
	}
	// Тянется, шарит у лица, потом убирает руку — до конца слушания.
	const float Grasped = Balance.HandReachSeconds + Balance.HandGraspSeconds;
	if (Timer < Grasped)
	{
		return FMath::SmoothStep(0.f, 1.f, Timer / Balance.HandReachSeconds);
	}
	return 1.f - FMath::SmoothStep(0.f, 1.f, (Timer - Grasped) / FMath::Max(GetListenSeconds() - Grasped, 0.1f));
}
