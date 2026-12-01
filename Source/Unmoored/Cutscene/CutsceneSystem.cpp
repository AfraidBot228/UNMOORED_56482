#include "Cutscene/CutsceneSystem.h"

#include "Ship/ShipState.h"
#include "Unmoored.h"

namespace
{
	// Доля пройденного шага: от 0 до 1 с плавным началом и концом. Шаг без длительности сделан сразу.
	float StepShare(const FSceneStep& Step, float Time)
	{
		return Step.Seconds > 0 ? FMath::SmoothStep(0.f, 1.f, (Time - Step.At) / Step.Seconds) : 1.f;
	}

	// Сколько идёт сцена: до конца её последнего шага.
	float GetSceneSeconds(const FSceneData& Scene)
	{
		float Seconds = 0;
		for (const FSceneStep& Step : Scene.Steps)
		{
			Seconds = FMath::Max(Seconds, Step.At + Step.Seconds);
		}
		return Seconds;
	}

	// Направление, в котором окно считается тем же: окна стоят через 90 градусов.
	const float WindowYawTolerance = 20.f;

	// Существо на палубе: его фигура (имя — для тела: AStage строит существо по началу имени) и где у него грудь и голова —
	// выше узла фигуры (модель 193 см, узел — на 40 см над ступнями); полуширина тела.
	const TCHAR* SightingFigure = TEXT("creature_sighting");
	const float ChestAboveNodeCm = 95.f;
	const float HeadAboveNodeCm = 140.f;
	const float BodyHalfCm = 25.f;
	// Откуда из рубки видно палубу (Bridge/BridgeWindow.cpp, Bridge/BridgeRoom.cpp, ShipHull): окна в стенах «Эфира», «Курса»
	// и «Находок» — от −150 до 150 см вдоль стены и от 100 до 189 см над полом; в кормовой стене — только иллюминатор двери:
	// круг радиусом 13,5 см, середина — на 162 см над полом, на полотне в 185,5 см от середины кабины.
	const float CabinHalfCm = 200.f;  // стены рубки: |X| и |Y| (ShipHull::CabinCm)
	const float WindowHalfCm = 150.f;
	const float WindowLowCm = 100.f;
	const float WindowHighCm = 189.f;
	const float PortholeX = -185.5f;
	const float PortholeZ = 162.f;
	const float PortholeRadiusCm = 13.5f;
	// Взгляд «повернулся» быстрее этого — это прыжок к посту (FaceStation: начало вахты, автопилот), а не поворот головы.
	const float JumpDegreesPerSecond = 720.f;

	// Видна ли точка снаружи из глаз в кабине: там, где луч выходит из кабины, — окно или иллюминатор, а не глухая стена.
	bool IsThroughOpening(const FVector& Eye, const FVector& Point)
	{
		const FVector Ray = Point - Eye;
		const float ToEnd = Ray.X > 0 ? (CabinHalfCm - Eye.X) / Ray.X : (Ray.X < 0 ? (-CabinHalfCm - Eye.X) / Ray.X : BIG_NUMBER);
		const float ToSide = Ray.Y > 0 ? (CabinHalfCm - Eye.Y) / Ray.Y : (Ray.Y < 0 ? (-CabinHalfCm - Eye.Y) / Ray.Y : BIG_NUMBER);
		const float Exit = FMath::Min(ToEnd, ToSide);
		if (Exit >= 1)
		{
			return true;  // точка в самой кабине
		}
		const FVector At = Eye + Ray * Exit;
		if (ToEnd <= ToSide && Ray.X < 0)
		{
			// Корма: сквозь полотно двери — только в круге иллюминатора.
			const FVector Hole = Eye + Ray * ((PortholeX - Eye.X) / Ray.X);
			return Eye.X > PortholeX && FVector2D(Hole.Y, Hole.Z - PortholeZ).Size() < PortholeRadiusCm;
		}
		const float Along = ToEnd <= ToSide ? At.Y : At.X;
		return FMath::Abs(Along) < WindowHalfCm && At.Z > WindowLowCm && At.Z < WindowHighCm;
	}

	// Где точка в кадре: на сколько градусов от его середины по ширине (вправо — плюс) и по высоте (вверх — плюс).
	FVector2D GetViewOffset(const FVector& Eye, const FRotator& View, const FVector& Point)
	{
		const FVector Ray = Point - Eye;
		return FVector2D(FMath::FindDeltaAngleDegrees(View.Yaw, FMath::RadiansToDegrees(FMath::Atan2(Ray.Y, Ray.X))),
			FMath::RadiansToDegrees(FMath::Atan2(Ray.Z, Ray.Size2D())) - View.Pitch);
	}

	// Существо на месте Place для игрока: видно ли его хоть краем (в кадре и в окне), увидели ли (середина тела в средней доле
	// кадра) или вот-вот увидят: оно за краем кадра не дальше LeadDegrees, а взгляд поворачивается к нему. Смотрим на грудь
	// и голову: в иллюминатор из середины кабины видна только голова.
	struct FSightLook
	{
		bool bVisible = false;
		bool bSeen = false;
		bool bSoon = false;
		float Beyond = 0;  // на сколько градусов за краем кадра
	};

	FSightLook LookAtPlace(const FSightingPlaceData& Place, const FVector& Eye, const FRotator& View, float HalfWidth, float HalfHeight, float YawRate,
		const FSightingData& Data)
	{
		const FVector Node = FRotator(0, Place.Yaw, 0).Vector() * Place.Distance + FVector(0, 0, Place.Height);
		FSightLook Look;
		for (const float Above : { ChestAboveNodeCm, HeadAboveNodeCm })
		{
			const FVector Point = Node + FVector(0, 0, Above);
			if (!IsThroughOpening(Eye, Point))
			{
				continue;
			}
			const FVector2D Off = GetViewOffset(Eye, View, Point);
			const float Body = FMath::RadiansToDegrees(FMath::Atan2(BodyHalfCm, float((Point - Eye).Size2D())));
			const float Beyond = FMath::Abs(Off.X) - Body - HalfWidth;
			const bool bLevel = FMath::Abs(Off.Y) < HalfHeight;
			Look.bVisible |= bLevel && Beyond < 0;
			Look.bSeen |= bLevel && FMath::Abs(Off.X) < Data.SeenShare * HalfWidth;
			if (bLevel && Beyond > 0 && Beyond < Data.LeadDegrees && YawRate * FMath::Sign(Off.X) >= Data.TurnDegreesPerSecond)
			{
				Look.bSoon = true;
				Look.Beyond = Beyond;
			}
		}
		Look.bSoon &= !Look.bVisible;
		return Look;
	}
}

void UCutsceneSystem::Setup(UShipState* InShip, const TArray<FSceneData>& InScenes, const TArray<FWatchData>& InWatches, const FBalanceData& InBalance)
{
	Ship = InShip;
	Scenes = InScenes;
	Watches = InWatches;
	Daylight = GetWatchDaylight();
	Balance = InBalance;
	DoorAfterSeconds = InBalance.DoorAjarAfterSeconds;
	DoorNight = ChooseDoorNight(0);

	// Шаги каждой сцены — по времени: так состояние считается одним проходом. Фигуры — все, что встречаются в сценах:
	// кабина создаёт их заранее и прячет, чтобы посреди игры ничего не появлялось с задержкой.
	for (FSceneData& Each : Scenes)
	{
		Each.Steps.StableSort([](const FSceneStep& A, const FSceneStep& B) { return A.At < B.At; });
		for (const FSceneStep& Step : Each.Steps)
		{
			if ((Step.Do == ESceneAction::Figure || Step.Do == ESceneAction::Hide)
				&& !Figures.ContainsByPredicate([&Step](const FStageFigure& Figure) { return Figure.Name == Step.Target; }))
			{
				Figures.Add({ Step.Target });
			}
		}
	}
	Figures.Add({ SightingFigure });  // последняя: существо на палубе днём, сцены её не трогают
	CrumbleEnds.Init(-1, Figures.Num());
}

bool UCutsceneSystem::Play(const FString& SceneId, float InViewYaw, float InViewPitch)
{
	const FSceneData* Found = Scenes.FindByPredicate([&SceneId](const FSceneData& Each) { return Each.Id == SceneId; });
	if (!Found)
	{
		return false;
	}
	Scene = Found;
	SceneTime = 0;
	SceneLength = GetSceneSeconds(*Scene);
	StartYaw = InViewYaw;
	StartPitch = InViewPitch;
	LeftoverSeconds = -1;  // фигуры прежней сцены, что ещё рассыпались, прячет новая (Evaluate)
	// Между вахтами сцены идут одна за другой и передают свет друг другу; во время вахты свет — её.
	StartDaylight = (Ship && Ship->IsWatchActive()) ? GetWatchDaylight() : Daylight;
	++Plays;
#if !UE_BUILD_SHIPPING
	UE_LOG(LogUnmoored, Display, TEXT("Scene: %s"), *SceneId);  // по логу видно, какие события вахты сыграли
#endif
	Evaluate();
	return true;
}

void UCutsceneSystem::Advance(float DeltaSeconds)
{
	// Часы событий вахты идут и пока играет сцена: ход считается, пока судно идёт, туман, пока он стоит. Новая вахта
	// (или та же заново) начинает их с нуля, и все её события снова впереди.
	const bool bWatch = Ship && Ship->IsWatchActive() && Watches.IsValidIndex(Ship->GetWatchIndex());
	if (bWatch)
	{
		if (Ship->GetWatchStarts() != SeenStarts)
		{
			SeenStarts = Ship->GetWatchStarts();
			FMemory::Memzero(Clocks);
			PlayedEvents.Reset();
			DoorAjar = bDoorNoticed ? EDoorAjar::Over : EDoorAjar::Waiting;
			DoorQuietSeconds = 0;
			// Существо на палубе: будет ли оно в эту вахту и с какого момента ждёт взгляда.
			const FWatchData& Watch = Watches[Ship->GetWatchIndex()];
			const bool bToday = bForced || FMath::FRand() < Watch.SightingChance;
			SightingAt = !bToday ? -1.f : (bForced ? 0.f : FMath::FRandRange(Balance.Sighting.FromSeconds, Balance.Sighting.ToSeconds));
			Sighting = bToday ? ESighting::Waiting : ESighting::Over;
			SightingTime = 0;
			Figures.Last().bVisible = false;
			Figures.Last().Crumble = 0;
		}
		Clocks[int32(EEventClock::Watch)] += DeltaSeconds;
		Clocks[int32(EEventClock::Underway)] += Ship->IsUnderway() ? DeltaSeconds : 0.f;
		Clocks[int32(EEventClock::Fog)] += Ship->IsFog() ? DeltaSeconds : 0.f;
	}
	AdvanceDoor(DeltaSeconds);
	AdvanceSighting(DeltaSeconds);
	AdvanceLeftover(DeltaSeconds);

	if (Scene)
	{
		SceneTime += DeltaSeconds;
		if (SceneTime >= SceneLength)
		{
			const bool bBlocking = Scene->Blocking;
			Stop();
			if (bBlocking)
			{
				OnFinished.Broadcast();
			}
			return;
		}
		Evaluate();
		return;
	}
	Daylight = GetWatchDaylight();

	// События внутри вахты: каждое один раз за вахту (и заново, если вахта начата заново). Пока монстр идёт, слушает
	// или уходит, новое не начинается: его приход сам по себе событие. Пока открыта дверь — тоже: за ней ничего не происходит.
	// И пока на палубе существо: два события сразу не идут.
	// Финал ночи (задача 38): события по часам вахты, чей час ещё не пришёл, его не ждут — идут одно за другим, пока монстра
	// нет рядом и до рассвета хватает времени. Последний приход впереди, а ночь ждёт «дверь открыта», — время её окна.
	if (!bWatch || Ship->IsMonsterNear() || IsDoorAjar() || IsSightingOn()
		|| (Ship->IsNightFinal() && Ship->IsDoorAwaited() && Ship->GetMonsterVisitsLeft() <= 1))
	{
		return;
	}
	const TArray<FWatchEventData>& Events = Watches[Ship->GetWatchIndex()].Events;
	for (int32 Index = 0; Index < Events.Num(); ++Index)
	{
		const FWatchEventData& Event = Events[Index];
		bool bDue = !PlayedEvents.Contains(Index) && Clocks[int32(Event.Clock)] >= Event.AtSeconds;
		if (!bDue && !PlayedEvents.Contains(Index) && Ship->IsNightFinal() && Event.Clock == EEventClock::Watch)
		{
			const FSceneData* Found = Scenes.FindByPredicate([&Event](const FSceneData& Each) { return Each.Id == Event.Scene; });
			bDue = Found && GetSceneSeconds(*Found) <= Ship->GetNightFinalLeft();
		}
		if (bDue)
		{
			PlayedEvents.Add(Index);
			Play(Event.Scene);
			return;
		}
	}
}

void UCutsceneSystem::Evaluate()
{
	// Всё, что сцена не задала, — как вне сцены.
	bViewDriven = false;
	ViewYaw = StartYaw;
	ViewPitch = StartPitch;
	LampShare = 1;
	Speaker.Empty();
	Text.Empty();
	Voice.Empty();
	Clip.Empty();
	TapeText.Empty();
	BoltShare = 0;
	DoorShare = 0;
	DawnShare = 0;
	Daylight = StartDaylight;
	DuskShare = 0;
	FadeShare = 0;
	bFadeBlack = false;
	Shake = 0;
	Sway = 0;
	bFlicker = false;
	Emitters.Reset();
	Zoom = 1;
	Sounds.Reset();
	bFree = false;
	bChoice = false;
	LidsShare = 1;
	BlurShare = 0;
	EyeCm = FVector::ZeroVector;
	StepPhase = 0;
	for (int32 Index = 0; Index < GetSceneFigureCount(); ++Index)
	{
		Figures[Index].bVisible = false;
		Figures[Index].Crumble = 0;
		CrumbleEnds[Index] = -1;
	}

	// Шаги, которые уже начались, — по порядку: каждый следующий начинается оттуда, где кончил предыдущий того же рода.
	for (const FSceneStep& Step : Scene->Steps)
	{
		if (Step.At > SceneTime)
		{
			break;
		}
		const float Share = StepShare(Step, SceneTime);
		switch (Step.Do)
		{
		case ESceneAction::Look:
			bViewDriven = Scene->Blocking && !bFree;
			ViewYaw += FMath::FindDeltaAngleDegrees(ViewYaw, Step.Yaw) * Share;
			ViewPitch = FMath::Lerp(ViewPitch, Step.Pitch, Share);
			break;

		case ESceneAction::Figure:
		case ESceneAction::Hide:
			if (FStageFigure* Figure = Figures.FindByPredicate([&Step](const FStageFigure& Each) { return Each.Name == Step.Target; }))
			{
				// Шаг после того, как фигура рассыпалась, показывает её заново целой; шаг посреди рассыпания только двигает её.
				float& CrumbleEnd = CrumbleEnds[Figure - Figures.GetData()];
				if (CrumbleEnd >= 0 && Step.At >= CrumbleEnd)
				{
					CrumbleEnd = -1;
					Figure->Crumble = 0;
				}
				// Масштаб и наклон, как лампа, меняются от прежних: фигура, видная до шага, за шаг растёт или наклоняется.
				const float Scale = Step.Value > 0 ? Step.Value : 1.f;
				const bool bFromBefore = Figure->bVisible && Step.Do == ESceneAction::Figure;
				Figure->Scale = bFromBefore ? FMath::Lerp(Figure->Scale, Scale, Share) : Scale;
				Figure->Pitch = bFromBefore ? FMath::Lerp(Figure->Pitch, Step.Pitch, Share) : Step.Pitch;
				Figure->bVisible = Step.Do == ESceneAction::Figure;
				// Из точки в точку — по прямой в осях кабины, а не дугой по направлению и расстоянию: шаг вдоль борта
				// не выгибается за фальшборт.
				const FVector Now = FMath::Lerp(FRotator(0, Step.Yaw, 0).Vector() * Step.Distance, FRotator(0, Step.ToYaw, 0).Vector() * Step.ToDistance, double(Share));
				Figure->Distance = Now.Size2D();
				Figure->Yaw = Figure->Distance > 1 ? float(Now.Rotation().Yaw) : Step.Yaw;
				Figure->Height = FMath::Lerp(Step.Height, Step.ToHeight, Share);
			}
			break;

		case ESceneAction::Lamp:
			LampShare = FMath::Lerp(LampShare, Step.Value, Share);
			break;

		case ESceneAction::Text:
			if (SceneTime < Step.At + Step.Seconds)
			{
				Speaker = Step.Target;
				Text = Step.Text;
				Voice = Step.Voice;
				Clip = Step.Clip;
			}
			break;

		case ESceneAction::Tape:
			if (SceneTime < Step.At + Step.Seconds)
			{
				TapeText = Step.Text;
			}
			break;

		case ESceneAction::Bolt:
			BoltShare = FMath::Lerp(BoltShare, Step.Value, Share);
			break;

		case ESceneAction::Door:
			DoorShare = FMath::Lerp(DoorShare, Step.Value, Share);
			break;

		case ESceneAction::Dawn:
			DawnShare = FMath::Lerp(DawnShare, Step.Value, Share);
			break;

		case ESceneAction::Daylight:
			Daylight = FMath::Lerp(Daylight, Step.Value, Share);
			break;

		case ESceneAction::Dusk:
			DuskShare = FMath::Lerp(DuskShare, Step.Value, Share);
			break;

		case ESceneAction::Fade:
			FadeShare = FMath::Lerp(FadeShare, Step.Value, Share);
			bFadeBlack = Step.Target == TEXT("black");
			break;

		case ESceneAction::Shake:
			// Удар: сразу в полную силу, потом затихает к концу шага. Несколько ударов подряд — сильнейший.
			if (SceneTime < Step.At + Step.Seconds)
			{
				Shake = FMath::Max(Shake, Step.Value * FMath::Square(1.f - (SceneTime - Step.At) / Step.Seconds));
			}
			break;

		case ESceneAction::Sway:
			Sway = FMath::Lerp(Sway, Step.Value, Share);
			break;

		case ESceneAction::Flicker:
			bFlicker |= SceneTime < Step.At + Step.Seconds;
			break;

		case ESceneAction::Particles:
			if (SceneTime < Step.At + Step.Seconds)
			{
				Emitters.Add({ Step.Target, Step.Yaw, Step.Distance, Step.Height, Step.Value > 0 ? Step.Value : 1.f });
			}
			break;

		case ESceneAction::Zoom:
			Zoom = FMath::Lerp(Zoom, Step.Value, Share);
			break;

		case ESceneAction::Sound:
			Sounds.Add({ Step.Target, Step.Yaw, Step.Distance, Step.Height, Step.Value > 0 ? Step.Value : 1.f });
			break;

		case ESceneAction::Free:
			bFree = true;
			bViewDriven = false;
			break;

		case ESceneAction::Choice:
			bChoice = true;
			break;

		case ESceneAction::Window:
			if (!IsWindowBroken(Step.Yaw))
			{
				BrokenWindowYaws.Add(Step.Yaw);  // до конца игры: мир с этим окном создаётся заново только выходом в главное меню
			}
			break;

		case ESceneAction::Lids:
			LidsShare = FMath::Lerp(LidsShare, Step.Value, Share);
			break;

		case ESceneAction::Blur:
			BlurShare = FMath::Lerp(BlurShare, Step.Value, Share);
			break;

		case ESceneAction::Walk:
			// Глаза идут от того места, где их оставил прежний шаг; пройденная доля пути — те же доли шагов. Шаги считаются
			// с начала сцены: следующий шаг переносит вес на другую ногу, даже если между ними герой постоял.
			EyeCm = FMath::Lerp(EyeCm, FRotator(0, Step.Yaw, 0).Vector() * Step.Distance + FVector(0, 0, Step.Height), Share);
			StepPhase += Share * Step.Value;
			break;

		case ESceneAction::Crumble:
			if (FStageFigure* Figure = Figures.FindByPredicate([&Step](const FStageFigure& Each) { return Each.Name == Step.Target; }); Figure && Figure->bVisible)
			{
				// Рассыпается ровно, без разгона: иначе видимая часть тела (над подоконником) пропадала бы за полшага.
				Figure->Crumble = Step.Seconds > 0 ? FMath::Clamp((SceneTime - Step.At) / Step.Seconds, 0.f, 1.f) : 1.f;
				CrumbleEnds[Figure - Figures.GetData()] = Step.At + Step.Seconds;
			}
			break;
		}
	}
	// Рассыпалась — её нет, пока шаг Figure не покажет её заново.
	for (int32 Index = 0; Index < GetSceneFigureCount(); ++Index)
	{
		Figures[Index].bVisible &= CrumbleEnds[Index] < 0 || SceneTime < CrumbleEnds[Index];
	}
}

const FString& UCutsceneSystem::GetMusic() const
{
	static const FString AsInWatch;
	return Scene ? Scene->Music : AsInWatch;
}

const FString& UCutsceneSystem::GetSceneId() const
{
	static const FString NoScene;
	return Scene ? Scene->Id : NoScene;
}

float UCutsceneSystem::GetWatchDaylight() const
{
	const int32 Index = Ship ? Ship->GetWatchIndex() : 0;
	return (Watches.IsValidIndex(Index) && Watches[Index].Night) ? 0.f : 1.f;
}

void UCutsceneSystem::Stop()
{
	Scene = nullptr;
	SceneTime = 0;
	bViewDriven = false;
	LampShare = 1;
	Speaker.Empty();
	Text.Empty();
	Voice.Empty();
	Clip.Empty();
	TapeText.Empty();
	BoltShare = 0;
	DoorShare = 0;
	DawnShare = 0;
	DuskShare = 0;
	FadeShare = 0;
	bFadeBlack = false;
	Shake = 0;
	Sway = 0;
	bFlicker = false;
	Emitters.Reset();
	Zoom = 1;
	Sounds.Reset();
	bFree = false;
	bChoice = false;
	LidsShare = 1;
	BlurShare = 0;
	EyeCm = FVector::ZeroVector;
	StepPhase = 0;
	// Видимые фигуры не пропадают на глазах: рассыпаются (у существа это видно — AStage), а потом прячутся все разом.
	bool bAnyShown = false;
	for (int32 Index = 0; Index < GetSceneFigureCount(); ++Index)
	{
		bAnyShown |= Figures[Index].bVisible;
		CrumbleEnds[Index] = -1;
	}
	LeftoverSeconds = bAnyShown && Balance.CrumbleSeconds > 0 ? 0.f : -1.f;
	for (int32 Index = 0; LeftoverSeconds < 0 && Index < GetSceneFigureCount(); ++Index)
	{
		Figures[Index].bVisible = false;
	}
}

void UCutsceneSystem::AdvanceLeftover(float DeltaSeconds)
{
	if (LeftoverSeconds < 0 || Scene)
	{
		return;
	}
	LeftoverSeconds += DeltaSeconds;
	const float Share = FMath::Min(LeftoverSeconds / Balance.CrumbleSeconds, 1.f);
	for (int32 Index = 0; Index < GetSceneFigureCount(); ++Index)
	{
		FStageFigure& Figure = Figures[Index];
		Figure.Crumble = Figure.bVisible ? FMath::Max(Figure.Crumble, Share) : 0.f;
		Figure.bVisible &= Share < 1;
	}
	LeftoverSeconds = Share < 1 ? LeftoverSeconds : -1.f;
}

bool UCutsceneSystem::GetView(float& OutYaw, float& OutPitch) const
{
	OutYaw = ViewYaw;
	OutPitch = ViewPitch;
	return Scene && bViewDriven;
}

bool UCutsceneSystem::IsWindowBroken(float Yaw) const
{
	return BrokenWindowYaws.ContainsByPredicate([Yaw](float Broken) { return FMath::Abs(FMath::FindDeltaAngleDegrees(Broken, Yaw)) < WindowYawTolerance; });
}

int32 UCutsceneSystem::ChooseDoorNight(int32 FromWatch) const
{
	// Ночь — случайная, с долей по своему весу OpenDoor.
	float Total = 0;
	for (int32 Index = FMath::Max(FromWatch, 0); Index < Watches.Num(); ++Index)
	{
		Total += FMath::Max(Watches[Index].OpenDoor, 0.f);
	}
	float Pick = FMath::FRand() * Total;
	for (int32 Index = FMath::Max(FromWatch, 0); Index < Watches.Num(); ++Index)
	{
		const float Weight = FMath::Max(Watches[Index].OpenDoor, 0.f);
		if (Weight > 0 && Pick <= Weight)  // FRand бывает и ровно 1: тогда Pick — весь вес, это последняя ночь
		{
			return Index;
		}
		Pick -= Weight;
	}
	return -1;
}

void UCutsceneSystem::SetDoorView(bool bHidden, bool bInFrame, bool bSeen)
{
	bDoorHidden = bHidden;
	bDoorInFrame = bInFrame;
	bDoorSeen = bSeen;
}

void UCutsceneSystem::AdvanceDoor(float DeltaSeconds)
{
	// Ночь двери — своя или более поздняя с OpenDoor (не заметили в своей — событие переходит на следующую), пока дверь
	// за рейс ещё не заметили. Окно — в финале ночи (задача 38: таймер до рассвета после квоты), под его конец: монстру
	// остался последний приход или ни одного, он ушёл и тревога перед последним не идёт; ночь идёт, а после последнего
	// прихода — и пока её итог ждёт «Дальше»; сцена не забрала взгляд (между вахтами, гибель). Окно кончилось или монстру
	// пора прийти — открытая дверь закроется, уйдя из кадра.
	const int32 Watch = Ship ? Ship->GetWatchIndex() : -1;
	const bool bAwaited = Ship && !bDoorNoticed && DoorNight >= 0 && Watch >= DoorNight && Watches.IsValidIndex(Watch) && Watches[Watch].OpenDoor > 0;
	const bool bNight = bAwaited && Ship->IsNightFinal() && Ship->GetMonsterVisitsLeft() <= 1 && !Ship->IsMonsterNear()
		&& (Ship->IsWatchActive() || Ship->IsMonsterGone()) && !IsBlocking();
	DoorQuietSeconds = bNight ? DoorQuietSeconds + DeltaSeconds : 0.f;
	bDoorWindow = bNight && !Scene && !Ship->IsMonsterDue() && DoorQuietSeconds >= DoorAfterSeconds;
#if !UE_BUILD_SHIPPING
	const EDoorAjar Was = DoorAjar;
#endif
	if (DoorAjar == EDoorAjar::Waiting && bDoorWindow && bDoorHidden && !bDoorInFrame)
	{
		DoorAjar = EDoorAjar::Open;  // этого не видно: ни движения, ни звука
	}
	else if (DoorAjar == EDoorAjar::Open && bNight && bDoorSeen)
	{
		DoorAjar = EDoorAjar::Seen;
		bDoorNoticed = true;
		++DoorStartles;
	}
	else if (DoorAjar == EDoorAjar::Open && !bDoorInFrame && (!bNight || Ship->IsMonsterDue()))
	{
		DoorAjar = EDoorAjar::Waiting;  // её так и не увидели: закрыта, засов задвинут, событие ждёт следующего окна
	}
	else if (DoorAjar == EDoorAjar::Seen && !bDoorInFrame)
	{
		DoorAjar = EDoorAjar::Over;  // проём ушёл из кадра — дверь закрыта, засов задвинут: будто показалось
	}
	if (Ship)
	{
		Ship->SetDoorAjar(IsDoorAjar());  // открыта — приход монстра ждёт
		Ship->SetDoorAwaited(bAwaited);   // её ночь — в финале ночи монстр оставляет паузу на неё
	}
#if !UE_BUILD_SHIPPING
	if (DoorAjar != Was)
	{
		const TCHAR* Names[] = { TEXT("shut unseen"), TEXT("ajar"), TEXT("seen"), TEXT("shut") };
		UE_LOG(LogUnmoored, Display, TEXT("Door: %s"), Names[int32(DoorAjar)]);  // кадры проверки ловят эти строки
	}
#endif
}

void UCutsceneSystem::SetSightingView(const FVector& Eye, const FRotator& View, float FovDegrees, float Aspect)
{
	bSightView = FovDegrees > 0 && Aspect > 0;
	SightEye = Eye;
	SightView = View;
	SightHalfWidth = FovDegrees / 2;
	SightHalfHeight = bSightView ? FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(SightHalfWidth)) / Aspect)) : 0.f;
}

void UCutsceneSystem::ForceSighting(int32 Place)
{
	bForced = true;
	ForcedPlace = Place;
	SightingAt = 0;
	Sighting = ESighting::Waiting;
	SightingTime = 0;
}

bool UCutsceneSystem::CanSight() const
{
	// Своё время и ничего другого на виду: побудка кончилась, сцены нет, монстр не рядом, дверь не открыта, ничего не сломано
	// (идёт ремонт), стекло не залито и мини-игра по расписанию (её часы — с конца побудки) не близко.
	const int32 Watch = Ship ? Ship->GetWatchIndex() : -1;
	if (!Ship || !Ship->IsWatchActive() || !Watches.IsValidIndex(Watch) || Scene || SightingAt < 0)
	{
		return false;
	}
	const FWatchData& Data = Watches[Watch];
	const float Clock = Clocks[int32(EEventClock::Watch)];
	const float Wake = GetWakeTypeSeconds(Data, Balance) + Balance.WakeHoldSeconds;
	if (bForced)
	{
		return Clock >= Wake;  // кадры проверки: сразу после побудки, что бы ни было сломано
	}
	if (Clock < FMath::Max(SightingAt, Wake) || Ship->IsMonsterNear() || IsDoorAjar())
	{
		return false;
	}
	for (int32 Consumer = 0; Consumer < ConsumerCount; ++Consumer)
	{
		if (Ship->IsBroken(EConsumer(Consumer)))
		{
			return false;
		}
	}
	return !Data.Grips.ContainsByPredicate([this, Clock, Wake](float At) { return FMath::Abs(Clock - (Wake + At)) < Balance.Sighting.ClearSeconds; });
}

void UCutsceneSystem::AdvanceSighting(float DeltaSeconds)
{
	// Взгляд: куда и как быстро поворачивается (контроллер говорит, куда он смотрит, каждый кадр).
	SightYawRate = DeltaSeconds > 0 ? FMath::FindDeltaAngleDegrees(SightLastYaw, SightView.Yaw) / DeltaSeconds : 0.f;
	SightYawRate = FMath::Abs(SightYawRate) < JumpDegreesPerSecond ? SightYawRate : 0.f;
	SightLastYaw = SightView.Yaw;
	if (Figures.IsEmpty() || Sighting == ESighting::Over)
	{
		return;
	}
	FStageFigure& Figure = Figures.Last();
	const FSightingData& Data = Balance.Sighting;
	const auto Look = [this, &Data](int32 Place)
	{
		return bSightView && Data.Places.IsValidIndex(Place)
			? LookAtPlace(Data.Places[Place], SightEye, SightView, SightHalfWidth, SightHalfHeight, SightYawRate, Data) : FSightLook();
	};
	const auto Become = [this](ESighting Next)
	{
		Sighting = Next;
		SightingTime = 0;
#if !UE_BUILD_SHIPPING
		const TCHAR* Names[] = { TEXT("waiting"), TEXT("standing"), TEXT("seen"), TEXT("crumbling"), TEXT("over") };
		UE_LOG(LogUnmoored, Display, TEXT("Sighting: %s at place %d"), Names[int32(Next)], SightingPlace);  // кадры проверки ловят эти строки
#endif
	};
	SightingTime += DeltaSeconds;
	const FSightLook Now = Look(SightingPlace);
	switch (Sighting)
	{
	case ESighting::Waiting:
	{
		// Место, куда игрок вот-вот посмотрит: из тех, что за краем кадра и к которым поворачивается взгляд, — ближайшее.
		int32 Pick = ForcedPlace;
		float Nearest = BIG_NUMBER;
		for (int32 Place = 0; ForcedPlace == INDEX_NONE && Place < Data.Places.Num(); ++Place)
		{
			const FSightLook Each = Look(Place);
			Pick = Each.bSoon && Each.Beyond < Nearest ? Place : Pick;
			Nearest = Pick == Place ? Each.Beyond : Nearest;
		}
		if (!Data.Places.IsValidIndex(Pick) || !CanSight())
		{
			break;
		}
		const FSightingPlaceData& Place = Data.Places[Pick];
		SightingPlace = Pick;
		Figure.bVisible = true;
		Figure.Yaw = Place.Yaw;
		Figure.Distance = Place.Distance;
		Figure.Height = Place.Height;
		Figure.Scale = 1;
		Figure.Pitch = 0;
		Figure.Crumble = 0;
		Become(ESighting::Standing);
		break;
	}
	case ESighting::Standing:
		if (Now.bSeen)
		{
			Become(ESighting::Seen);
		}
		else if (Scene || !Ship || !Ship->IsWatchActive())
		{
			// Началась сцена или вахта кончилась: на виду — рассыпается, а нет — его тут и не было.
			Figure.bVisible = Now.bVisible;
			Become(Now.bVisible ? ESighting::Crumbling : ESighting::Over);
		}
		else if (SightingTime >= Data.WaitSeconds && !Now.bVisible)
		{
			Figure.bVisible = false;  // так и не посмотрели: уходит, пока его не видно, и ждёт снова
			Become(ESighting::Waiting);
		}
		break;

	case ESighting::Seen:
		if (SightingTime >= Data.BeatSeconds)
		{
			Become(ESighting::Crumbling);
		}
		break;

	case ESighting::Crumbling:
		Figure.Crumble = Balance.CrumbleSeconds > 0 ? FMath::Min(SightingTime / Balance.CrumbleSeconds, 1.f) : 1.f;
		if (Figure.Crumble >= 1)
		{
			Figure.bVisible = false;
			Figure.Crumble = 0;
			Become(ESighting::Over);
		}
		break;

	default:
		break;
	}
}
