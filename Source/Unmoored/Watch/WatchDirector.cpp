#include "Watch/WatchDirector.h"

#include "Ship/ShipState.h"
#include "Unmoored.h"

void UWatchDirector::Setup(UShipState* InShip, const FBalanceData& InBalance, const TArray<FWatchData>& InWatches)
{
	Ship = InShip;
	Balance = InBalance;
	Watches = InWatches;
}

void UWatchDirector::StartWatch(int32 Index)
{
	if (!Ship || !Watches.IsValidIndex(Index))
	{
		return;
	}
	WatchIndex = Index;
	const FWatchData& Watch = Watches[WatchIndex];

	Phase = EWatchPhase::Wake;
	EndReason = EWatchEnd::None;
	TimeLeft = Watch.DurationSeconds * TimeScale;
	FinalLeft = -1;
	WakeTime = 0;
	PathRouteId.Empty();
	Travelled = 0;
	bWasMoving = false;
	RopeOut = 0;
	Hook = EWinchHook::Open;
	CrankLag = 0;
	CrankSpeed = 0;
	UnloadLeft = 0;
	DialLag = 0;
	CoursesDone = 0;
	LiftedRoutes.Empty();
	WorkTime = 0;
	GoneTime = 0;
	BreaksDone.Empty();
	GripsDone.Empty();
	bGripped = false;
	StarterLock = 0;
	bEngineWas = false;
	WhaleGap = Watch.Whale.StartDistance;
	bWhaleCaught = false;

	// Судно начинает вахту у точки без пути (PathLength 0), если она есть, иначе — в открытом море.
	const FRouteData* Start = Watch.Routes.FindByPredicate([](const FRouteData& Route) { return Route.PathLength <= 0; });
	Here = Start ? Start->Id : FString();

	Ship->StartWatch(Watch.ChargeStart, Watch.PoweredAtStart, Watch.SignalsOnAir, WatchIndex);
	// Запасная батарея: в начале ночи заряда больше на BatteryNightCharge — и сверх полного. Генератор этот запас
	// не пополняет: его тратят первым.
	if (Watch.Night && Ship->IsInstalled(FindIds::Battery))
	{
		Ship->AddCharge(Balance.BatteryNightCharge, Balance.ChargeMax + Balance.BatteryNightCharge);
	}
	if (Watch.FogFromStart)
	{
		Ship->SetFog(Watch.FogDriftMultiplier);
	}
}

void UWatchDirector::StartNextWatch()
{
	if (Phase == EWatchPhase::Summary && EndReason == EWatchEnd::Done && !IsLastWatch())
	{
		StartWatch(WatchIndex + 1);
	}
}

void UWatchDirector::SetDifficulty(int32 Difficulty)
{
	const float Scale = Balance.DifficultyTimeScales.IsValidIndex(Difficulty) ? Balance.DifficultyTimeScales[Difficulty] : 1.f;
	TimeLeft *= Scale / TimeScale;
	TimeScale = Scale;
}

void UWatchDirector::RestartWatch()
{
	if (Phase == EWatchPhase::Summary && EndReason == EWatchEnd::Failed)
	{
		Ship->RollbackWatch();
		StartWatch(WatchIndex);
	}
}

void UWatchDirector::ChooseCourse(const FString& RouteId)
{
	if (!CanChooseCourse(RouteId))
	{
		return;
	}
	// Другой курс — путь начинается заново. Тот же курс после тумана продолжает пройденный путь.
	if (RouteId != PathRouteId)
	{
		PathRouteId = RouteId;
		Travelled = 0;
	}
	Here.Empty();  // судно уходит от точки, где стояло
	Ship->SetCourse(RouteId);
}

void UWatchDirector::TurnCourseDial(float Degrees)
{
	// Курсор уходит вперёд ручки не дальше CourseDialLagDegrees: дальше лишние круги пропадают, быстрее ручка не пойдёт.
	if (Phase == EWatchPhase::Work)
	{
		DialLag = FMath::Clamp(DialLag + Degrees, -Balance.CourseDialLagDegrees, Balance.CourseDialLagDegrees);
	}
}

void UWatchDirector::AcceptCourse()
{
	if (CanAcceptCourse())
	{
		const FRouteData* Route = GetDialRoute();
		DialBearing = float(GetCourseBearing(*Route));  // ручка встаёт точно на курс, курсор её больше не ведёт
		DialLag = 0;
		ChooseCourse(Route->Id);
	}
}

const FRouteData* UWatchDirector::GetDialRoute() const
{
	const FRouteData* Nearest = nullptr;
	float NearestDegrees = Balance.CourseCatchDegrees;
	for (int32 Index = 0; const FRouteData* Route = GetCourseRoute(Index); ++Index)
	{
		const float Degrees = FMath::Abs(FMath::FindDeltaAngleDegrees(DialBearing, float(GetCourseBearing(*Route))));
		if (KnowsCourse(*Route) && Degrees <= NearestDegrees)
		{
			Nearest = Route;
			NearestDegrees = Degrees;
		}
	}
	return Nearest;
}

bool UWatchDirector::CanAcceptCourse() const
{
	const FRouteData* Route = GetDialRoute();
	return Route && CanChooseCourse(Route->Id);
}

void UWatchDirector::AdvanceDial(float DeltaSeconds)
{
	// Ручка догоняет курсор не быстрее CourseDialDegreesPerSecond. Курсор её не ведёт, а она рядом с известным курсом —
	// садится на него, как на защёлку: так градусы на экране совпадают с пеленгом без охоты за последним градусом.
	const float Step = Balance.CourseDialDegreesPerSecond * DeltaSeconds;
	float Turn = FMath::Clamp(DialLag, -Step, Step);
	DialLag -= Turn;
	if (Turn == 0)
	{
		if (const FRouteData* Route = GetDialRoute())
		{
			Turn = FMath::Clamp(FMath::FindDeltaAngleDegrees(DialBearing, float(GetCourseBearing(*Route))), -Step, Step);
		}
	}
	DialBearing = float(FRotator::ClampAxis(DialBearing + Turn));
}

bool UWatchDirector::CanChooseCourse(const FString& RouteId) const
{
	const FRouteData* Route = FindRoute(RouteId);
	return Phase == EWatchPhase::Work && IsWinchStowed() && Route && Route->PathLength > 0 && KnowsCourse(*Route)
		&& Ship->GetCourse() != RouteId && Here != RouteId;
}

bool UWatchDirector::KnowsCourse(const FRouteData& Route) const
{
	return Route.SignalId.IsEmpty() || Ship->KnowsBearing(Route.SignalId);
}

int32 UWatchDirector::GetCourseBearing(const FRouteData& Route) const
{
	if (Route.SignalId.IsEmpty())
	{
		return Route.Bearing;
	}
	const FReceivedMessage* Message = Ship->GetMessages().FindByPredicate([&Route](const FReceivedMessage& Other) { return Other.SignalId == Route.SignalId; });
	return Message ? Message->Bearing : Route.Bearing;
}

const FRouteData* UWatchDirector::GetCourseRoute(int32 Index) const
{
	if (!Watches.IsValidIndex(WatchIndex) || (Phase == EWatchPhase::Summary && EndReason == EWatchEnd::None))
	{
		return nullptr;  // меню: вахта ещё не начиналась
	}
	for (const FRouteData& Route : GetWatch().Routes)
	{
		if (Route.PathLength > 0 && Index-- == 0)
		{
			return &Route;
		}
	}
	return nullptr;
}

void UWatchDirector::TurnCrank(float Degrees)
{
	// Ручка идёт за курсором сразу; у дна и у блока канату дальше некуда — там она встаёт. Барабан догоняет её
	// в AdvanceWinch, а уйти вперёд барабана она может не дальше CrankLagDegrees: дальше храповик проскальзывает.
	if (!CanTurnCrank() || Balance.CrankMetresPerTurn <= 0)
	{
		return;
	}
	const float DegreesPerMetre = 360.f / Balance.CrankMetresPerTurn;
	const float Wanted = FMath::Clamp(CrankLag + Degrees, -RopeOut * DegreesPerMetre, (Balance.WinchDepth - RopeOut) * DegreesPerMetre);
	const float Held = FMath::Clamp(Wanted, -Balance.CrankLagDegrees, Balance.CrankLagDegrees);
	CrankAngle += Wanted - CrankLag;
	CrankLag = Held;
	const float Slipped = FMath::Abs(Wanted - Held);
	if (Slipped > 0)
	{
		CrankSlip += Slipped;  // храповик трещит: барабан быстрее не пошёл, а ночью это слышно
		Ship->MakeNoise(GetWinchNoise(Balance.CrankSlipNoisePerTurn * Slipped / 360.f));
	}
}

void UWatchDirector::PullWinchLever()
{
	if (!CanPullWinchLever())
	{
		return;
	}
	Ship->MakeNoise(GetWinchNoise(Balance.WinchLeverNoise));
	if (Hook == EWinchHook::Open)
	{
		Hook = CanLift() ? EWinchHook::Find : EWinchHook::Empty;  // на дне: захват берёт находку, если она здесь лежит
		return;
	}
	if (Hook == EWinchHook::Find && RopeOut <= 0)
	{
		const FRouteData* Point = FindRoute(Here);
		Ship->AddFind({ Point->FindText, Point->FindId });
		LiftedRoutes.Add(Here);
		UnloadLeft = Balance.WinchUnloadSeconds;  // находка на борту, а стрела ещё несёт её к воронке
	}
	Hook = EWinchHook::Open;  // наверху находка уходит на борт; на дне захват просто раскрывается
}

void UWatchDirector::Rest()
{
	if (CanRest())
	{
		Finish(EWatchEnd::Done);
	}
}

void UWatchDirector::Advance(float DeltaSeconds)
{
	UnloadLeft = FMath::Max(UnloadLeft - DeltaSeconds, 0.f);  // стрела доносит находку до воронки и под итогом вахты
	if (!Ship || Phase == EWatchPhase::Summary)
	{
		return;
	}
	const FWatchData& Watch = Watches[WatchIndex];

	// 1. Монстр нашёл игрока — ночь проиграна. Время вышло: квота выполнена — вахта окончена, нет — провал.
	//    Пока идёт приём (волны совпали, сигнал расшифровывается), часы стоят: поиск волны время тратит, приём — нет.
	//    Ночь (не погоня) с выполненной квотой часов больше не ждёт: начался её финал — таймер до рассвета (шаг 7).
	if (Ship->IsCaught())
	{
		Finish(EWatchEnd::Failed);
		return;
	}
	if (Watch.Night && !Watch.Whale.Enabled && Phase == EWatchPhase::Work && !IsNightFinal() && IsQuotaDone())
	{
		FinalLeft = Balance.NightFinalSeconds;
#if !UE_BUILD_SHIPPING
		UE_LOG(LogUnmoored, Display, TEXT("Final: %s, dawn in %.0f s, %d visits ahead"), *Watch.Title, FinalLeft, Ship->GetMonsterVisitsLeft());  // кадры проверки ловят эту строку
#endif
	}
	//    Вахта-учение без часов (DurationSeconds 0) кончается, только когда квота выполнена.
	if (!Ship->IsReceiving() && !IsNightFinal())
	{
		TimeLeft = FMath::Max(TimeLeft - DeltaSeconds, 0.f);
	}
	if (IsTimed() && TimeLeft <= 0 && !IsNightFinal())
	{
		Finish(IsQuotaDone() ? EWatchEnd::Done : EWatchEnd::Failed);
		return;
	}

	// 2. Побудка печатается сама и ещё немного держится на ленте.
	if (Phase == EWatchPhase::Wake)
	{
		WakeTime += DeltaSeconds;
		if (WakeTime >= GetWakeSeconds() + Balance.WakeHoldSeconds)
		{
			// Объявление дослушано — и то, что должно сломаться за эту вахту, ломается.
			Phase = EWatchPhase::Work;
			for (const EConsumer Consumer : Watch.Broken)
			{
				Ship->Break(Consumer);
			}
		}
		return;
	}

	// 3. Поломки посреди вахты — по расписанию с конца побудки.
	WorkTime += DeltaSeconds;
	for (int32 Index = 0; Index < Watch.Breaks.Num(); ++Index)
	{
		if (!BreaksDone.Contains(Index) && WorkTime >= Watch.Breaks[Index].AtSeconds)
		{
			BreaksDone.Add(Index);
			Ship->Break(Watch.Breaks[Index].Consumer);
		}
	}
	//    Кракен хватает судно по расписанию Grips — двигатель глохнет.
	for (int32 Index = 0; Index < Watch.Grips.Num(); ++Index)
	{
		if (!GripsDone.Contains(Index) && WorkTime >= Watch.Grips[Index] && !Balance.GripSqueezeSeconds.IsEmpty())
		{
			GripsDone.Add(Index);
			bGripped = true;
			GripCycle = 0;
			GripTime = 0;
			GripPulls = 0;
			++GripSqueezes;
			bWasMoving = false;  // заглох не по воле игрока: записка этого не замечает
			Ship->SetPowered(EConsumer::Engine, false);
		}
	}
	AdvanceGrip(DeltaSeconds);

	// 4. Кит: судно на ходу уходит от него, стоит — он нагоняет. Догнал — ночь проиграна.
	if (Watch.Whale.Enabled)
	{
		WhaleGap += ((IsMoving() ? GetSpeed() : 0.f) - Watch.Whale.Speed) * DeltaSeconds;
		if (WhaleGap <= 0)
		{
			WhaleGap = 0;
			bWhaleCaught = true;
			Finish(EWatchEnd::Failed);
			return;
		}
	}

	// 5. Путь по курсу. Судно шло, а двигатель заглушили ключом — ход сброшен посреди пути, это замечает записка.
	// Щиток, выбитый по нулю заряда, глушит его не по воле игрока: тогда заряд на нуле.
	if (bWasMoving && !Ship->IsPowered(EConsumer::Engine) && Ship->GetCharge() > 0)
	{
		Ship->RecordAction(EPlayerAction::StopMidway);
	}
	bWasMoving = IsMoving();
	Ship->SetUnderway(bWasMoving);  // по этим часам события вахты проносят мимо вещи в море
	const FRouteData* Route = FindRoute(PathRouteId);
	if (Route && !HasArrived())
	{
		if (IsMoving())
		{
			Travelled += GetSpeed() * DeltaSeconds;
		}
		// Туман посреди пути приходит один раз за вахту: дрейф сигналов растёт, пеленги и курс потеряны, ход стоит.
		if (Watch.HasFog && !Ship->IsFog() && Travelled >= Route->PathLength * Watch.FogAtPathShare)
		{
			Ship->SetFog(Watch.FogDriftMultiplier);
			Ship->LoseBearings();
		}
		else if (Travelled >= Route->PathLength)
		{
			Travelled = Route->PathLength;
			Here = Route->Id;
			++CoursesDone;
		}
	}

	// 6. Лебёдка: ручка догоняет курсор, канат идёт за ней. Ручка курса — так же.
	AdvanceWinch(DeltaSeconds);
	AdvanceDial(DeltaSeconds);

	// 7. Ночь кончается своим финалом: таймер до рассвета дошёл до нуля, а монстра рядом нет — приход, начатый раньше,
	// доигрывается. Пока монстр ждёт, когда закроют открытую дверь (задача 34), таймер стоит: этот приход ещё впереди.
	// Погоня кончается, как только квота выполнена. Ночь без часов — учение: после его последнего прихода рассвет ждёт
	// задачу не дольше RehearsalDawnSeconds, иначе у того, кто так и не принял сигнал, она не кончилась бы никогда.
	// Финал видят монстр (раскладывает по нему оставшиеся приходы) и система сцен. День игрок заканчивает сам кнопкой «Отбой».
	Ship->SetQuotaDone(IsQuotaDone());
	if (IsNightFinal() && !Ship->IsMonsterDue())
	{
		FinalLeft = FMath::Max(FinalLeft - DeltaSeconds, 0.f);
	}
	Ship->SetNightFinalLeft(FinalLeft);
	GoneTime = Ship->IsMonsterGone() ? GoneTime + DeltaSeconds : 0.f;
	const bool bDawn = !IsTimed() && !IsNightFinal() && Ship->IsMonsterGone() && GoneTime >= Balance.RehearsalDawnSeconds;
	const bool bFinalOver = IsNightFinal() && FinalLeft <= 0 && !Ship->IsMonsterNear();
	if (Watch.Night && ((IsQuotaDone() && Watch.Whale.Enabled) || bFinalOver || bDawn))
	{
		Finish(EWatchEnd::Done);
	}
}

void UWatchDirector::Finish(EWatchEnd Reason)
{
	// Строка судового журнала — только за выполненную вахту: проваленная начнётся заново. Туман выполненной вахты
	// расходится, пока на мониторе итог: сцены между вахтами (сумерки, существо на лунной дорожке) идут без него.
	if (Reason == EWatchEnd::Done)
	{
		Ship->AddWatchLog({ GetWatch().Title, FString::Join(GetLiftedTexts(), TEXT(", ")) });
		Ship->ClearFog();
	}
	CrankLag = 0;
	CrankSpeed = 0;
	DialLag = 0;
	Ship->SetUnderway(false);  // вахта кончилась на ходу: судно встало, двигатель тянет как на холостом
	EndReason = Reason;
	Phase = EWatchPhase::Summary;
	Ship->EndWatch();
	OnWatchFinished.Broadcast();
}

int32 UWatchDirector::GetDone(ETask Task) const
{
	switch (Task)
	{
	case ETask::Signal:
		return Ship->GetMessages().FilterByPredicate([](const FReceivedMessage& Message) { return !Message.Text.IsEmpty(); }).Num();
	case ETask::Course:
		return CoursesDone;
	case ETask::Lift:
		return LiftedRoutes.Num();
	default:
		return Ship->GetRepairsDone();
	}
}

int32 UWatchDirector::GetNeeded(ETask Task) const
{
	const FQuotaData& Quota = GetWatch().Quota;
	switch (Task)
	{
	case ETask::Signal: return Quota.Signals;
	case ETask::Course: return Quota.Courses;
	case ETask::Lift:   return Quota.Lifts;
	default:            return Quota.Repairs;
	}
}

bool UWatchDirector::IsMonsterFinal(bool bAfter) const
{
	const int32 Night = bAfter && !IsNight() ? WatchIndex + 1 : WatchIndex;
	return Watches.IsValidIndex(Night) && Watches[Night].Monster.Final;
}

bool UWatchDirector::IsQuotaDone() const
{
	for (int32 Task = 0; Task < TaskCount; ++Task)
	{
		if (GetDone(ETask(Task)) < GetNeeded(ETask(Task)))
		{
			return false;
		}
	}
	return true;
}

ENextStep UWatchDirector::GetNextStep() const
{
	if (Phase == EWatchPhase::Summary)
	{
		return ENextStep::None;
	}
	if (Phase == EWatchPhase::Wake)
	{
		return ENextStep::Listen;
	}
	const auto Needs = [this](ETask Task) { return GetDone(Task) < GetNeeded(Task); };
	if (!IsWinchStowed())
	{
		// Канат за бортом. К находке он идёт вниз и на дне ждёт захвата; с грузом или там, где ничего нет, — вверх,
		// и наверху закрытый захват ждёт рычага.
		const bool bDown = Hook == EWinchHook::Open && CanLift();
		const bool bNeedsLever = bDown ? RopeOut >= Balance.WinchDepth : (Hook != EWinchHook::Open && RopeOut <= 0);
		return bNeedsLever ? ENextStep::Grab : ENextStep::Lifting;
	}
	if (bGripped)
	{
		return ENextStep::BreakFree;
	}
	if (IsMoving())
	{
		return ENextStep::Moving;
	}
	if (CanLift() && Needs(ETask::Lift) && !Ship->IsBroken(EConsumer::Winch))
	{
		return ENextStep::Lift;
	}
	bool bAnyBroken = false;
	for (int32 Index = 0; Index < ConsumerCount; ++Index)
	{
		bAnyBroken |= Ship->IsBroken(EConsumer(Index));
	}
	if (bAnyBroken && Needs(ETask::Repair))
	{
		return ENextStep::Repair;
	}
	if (Needs(ETask::Signal))
	{
		return ENextStep::Signal;
	}
	if (Needs(ETask::Course) || Needs(ETask::Lift))
	{
		// Курс выбран, а судно стоит: двигатель не заведён или сломан.
		return (!Ship->GetCourse().IsEmpty() && !HasArrived()) ? ENextStep::Ignition : ENextStep::Course;
	}
	if (IsQuotaDone())
	{
		return IsNight() ? ENextStep::Dawn : ENextStep::Rest;
	}
	return ENextStep::None;
}

TArray<FString> UWatchDirector::GetLiftedTexts() const
{
	TArray<FString> Texts;
	for (const FString& RouteId : LiftedRoutes)
	{
		Texts.Add(FindRoute(RouteId)->FindText);
	}
	return Texts;
}

FString UWatchDirector::GetWakeText() const
{
	const FString& Text = GetWatch().WakeText;
	const float Seconds = GetWakeSeconds();
	return Seconds > 0 ? Text.Left(FMath::FloorToInt32(Text.Len() * WakeTime / Seconds)) : Text;
}

float UWatchDirector::GetWakeSeconds() const
{
	// Есть запись радио на языке игры — лента печатает в её темпе, нет — с обычной скоростью.
	return GetWakeTypeSeconds(GetWatch(), Balance);
}

float UWatchDirector::GetNextStrikeIn(EKrakenStrike* OutKind) const
{
	float Next = -1;
	const auto Consider = [this, &Next, OutKind](float AtSeconds, bool bDone, EKrakenStrike Kind)
	{
		const float In = AtSeconds - WorkTime;
		if (Phase == EWatchPhase::Work && !bDone && (Next < 0 || In < Next))
		{
			Next = In;
			if (OutKind)
			{
				*OutKind = Kind;
			}
		}
	};
	const FWatchData& Watch = GetWatch();
	for (int32 Index = 0; Index < Watch.Breaks.Num(); ++Index)
	{
		Consider(Watch.Breaks[Index].AtSeconds, BreaksDone.Contains(Index), EKrakenStrike::Hull);
	}
	for (int32 Index = 0; Index < Watch.Grips.Num(); ++Index)
	{
		Consider(Watch.Grips[Index], GripsDone.Contains(Index), EKrakenStrike::Grip);
	}
	return Next;
}

bool UWatchDirector::IsGripSlack() const
{
	return bGripped && GripTime >= Balance.GripSqueezeSeconds[GripCycle % Balance.GripSqueezeSeconds.Num()];
}

void UWatchDirector::AdvanceGrip(float DeltaSeconds)
{
	StarterLock = FMath::Max(StarterLock - DeltaSeconds, 0.f);
	const bool bEngine = Ship->IsPowered(EConsumer::Engine);
	const bool bStarted = bEngine && !bEngineWas;
	bEngineWas = bEngine;
	if (!bGripped)
	{
		return;
	}
	// Хватка: сжатие, за ним ослабление; новое сжатие глушит двигатель, заведённый в рывке.
	GripTime += DeltaSeconds;
	const float Squeeze = Balance.GripSqueezeSeconds[GripCycle % Balance.GripSqueezeSeconds.Num()];
	if (GripTime >= Squeeze + Balance.GripSlackSeconds)
	{
		GripTime -= Squeeze + Balance.GripSlackSeconds;
		++GripCycle;
		++GripSqueezes;
		Ship->SetPowered(EConsumer::Engine, false);
	}
	// Двигатель завели: хватка ослаблена — рывок, сжата — не схватил, и ключ не отвечает GripLockSeconds.
	if (bStarted && IsGripSlack() && StarterLock <= 0)
	{
		bGripped = ++GripPulls < Balance.GripPulls;
	}
	else if (bStarted)
	{
		++GripFails;
		StarterLock = Balance.GripLockSeconds;
		Ship->SetPowered(EConsumer::Engine, false);
	}
	bEngineWas = Ship->IsPowered(EConsumer::Engine);
}

float UWatchDirector::GetSpeed() const
{
	return Balance.EngineSpeed;
}

bool UWatchDirector::IsMoving() const
{
	return Phase == EWatchPhase::Work && !Ship->GetCourse().IsEmpty() && !HasArrived() && Ship->IsWorking(EConsumer::Engine) && IsWinchStowed() && !bGripped;
}

float UWatchDirector::GetPathShare() const
{
	const FRouteData* Route = FindRoute(PathRouteId);
	return Route ? Travelled / Route->PathLength : 0;
}

bool UWatchDirector::IsCourseLost() const
{
	return Phase == EWatchPhase::Work && Ship->IsFog() && Ship->GetCourse().IsEmpty() && !PathRouteId.IsEmpty() && !HasArrived();
}

bool UWatchDirector::CanLift() const
{
	const FRouteData* Point = FindRoute(Here);
	return Phase == EWatchPhase::Work && Point && !Point->FindText.IsEmpty() && !LiftedRoutes.Contains(Here);
}

bool UWatchDirector::CanTurnCrank() const
{
	return Phase == EWatchPhase::Work && Ship->IsWorking(EConsumer::Winch) && !IsMoving() && UnloadLeft <= 0;
}

bool UWatchDirector::CanPullWinchLever() const
{
	return Phase == EWatchPhase::Work && Ship->IsWorking(EConsumer::Winch)
		&& (RopeOut >= Balance.WinchDepth || (RopeOut <= 0 && Hook != EWinchHook::Open));
}

float UWatchDirector::GetRopeShare() const
{
	return Balance.WinchDepth > 0 ? RopeOut / Balance.WinchDepth : 0;
}

float UWatchDirector::GetUnloadShare() const
{
	return UnloadLeft > 0 && Balance.WinchUnloadSeconds > 0 ? 1.f - UnloadLeft / Balance.WinchUnloadSeconds : 0.f;
}

FString UWatchDirector::GetHookedKey() const
{
	const FRouteData* Point = FindRoute(Here);
	return !Point ? FString() : (Point->FindId.IsEmpty() ? Point->Id : Point->FindId);
}

float UWatchDirector::GetCrankSpeedShare() const
{
	return Balance.CrankDegreesPerSecond > 0 ? FMath::Abs(CrankSpeed) / Balance.CrankDegreesPerSecond : 0;
}

float UWatchDirector::GetWinchNoise(float Loudness) const
{
	return Loudness * (Ship->IsInstalled(FindIds::Oilcan) ? Balance.OilcanNoiseMultiplier : 1.f);
}

void UWatchDirector::AdvanceWinch(float DeltaSeconds)
{
	CrankSpeed = 0;
	if (!CanTurnCrank())
	{
		CrankLag = 0;  // обесточена, сломана или судно идёт: ручка стоит, ввод пропадает
		return;
	}
	// Барабан догоняет ручку не быстрее CrankDegreesPerSecond. Дальше дна и блока ручка его не ведёт (TurnCrank).
	const float MetresPerDegree = Balance.CrankMetresPerTurn / 360.f;
	const float Turned = FMath::Clamp(CrankLag, -Balance.CrankDegreesPerSecond * DeltaSeconds, Balance.CrankDegreesPerSecond * DeltaSeconds);
	CrankLag -= Turned;
	RopeOut = FMath::Clamp(RopeOut + Turned * MetresPerDegree, 0.f, Balance.WinchDepth);
	const float Edge = Turned > 0 ? Balance.WinchDepth : 0.f;
	if (Turned != 0 && FMath::Abs(Edge - RopeOut) < KINDA_SMALL_NUMBER)
	{
		RopeOut = Edge;  // дошёл до края ровно: рычагу нужен канат точно на дне или наверху
		CrankLag = 0;
	}
	const bool bStops = Turned > 0 && RopeOut >= Balance.WinchDepth;
	CrankSpeed = Turned / DeltaSeconds;

	// Барабан крутится: лебёдка тратит заряд, ручка скрипит, барабан гремит — ночью это слышит монстр.
	const float FullSpeedSeconds = FMath::Abs(Turned) / Balance.CrankDegreesPerSecond;
	Ship->SpendCharge(EConsumer::Winch, Balance.WinchChargePerSecond * FullSpeedSeconds);
	Ship->MakeNoise(GetWinchNoise(Balance.CrankNoisePerSecond * FullSpeedSeconds));

	// Канат дошёл до дна там, где ничего нет, — это замечает записка.
	if (Turned > 0 && bStops && !CanLift())
	{
		Ship->RecordAction(EPlayerAction::EmptyLift);
	}
}

const FRouteData* UWatchDirector::FindRoute(const FString& RouteId) const
{
	if (RouteId.IsEmpty() || !Watches.IsValidIndex(WatchIndex))
	{
		return nullptr;
	}
	return Watches[WatchIndex].Routes.FindByPredicate([&RouteId](const FRouteData& Route) { return Route.Id == RouteId; });
}
