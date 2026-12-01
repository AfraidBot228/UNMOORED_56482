#include "Bridge/MonsterFigure.h"

#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/CrawlerBody.h"
#include "Bridge/MonsterBody.h"
#include "Bridge/ShipHull.h"
#include "Bridge/StageParticles.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Monster/MonsterSystem.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Узел фигуры — на 40 см выше ступней (UMonsterBody): стоя на палубе или на полу кабины, он на высоте StandZ.
	// Ниже SunkZ его не видно целиком: под водой или под полом.
	const float StandZ = ShipHull::DeckZ + 40.f;
	const float SunkZ = -330.f;

	// Снаружи (оси поста: X — от игрока к окну, Y — вдоль стены, Z — высота узла). Из воды он лезет по борту за фальшбортом
	// (ClimbX), руки ложатся на планширь, когда плечи у его края (это решает тело по плану судна, UMonsterBody), подтягивается,
	// переступает на палубу (DeckX) и идёт вдоль неё к окну (GlassX; стекло — в 195 см, грудь — в двух ладонях от него).
	// Лезет он сбоку от окна, на ClimbAlong вдоль стены — по очереди с одной и с другой стороны: это видно в боковом стекле.
	// Уходит тем же путём: к фальшборту, через него, повисает на руках и отпускает планширь — в воду.
	// Слушает он не посередине окна, а чуть ближе к той стороне, откуда пришёл (StandAlong): посередине
	// стекла на высоте его лица — блик лампы кабины, лицо за ним не было бы видно.
	const float ClimbX = ShipHull::SideCm + 24.f;
	const float DeckX = ShipHull::SideCm - 40.f;
	const float GlassX = 238.f;
	const float ClimbAlong = 95.f;
	const float StandAlong = 0.37f * ClimbAlong;
	struct FKey
	{
		float Seconds;  // от начала подхода или ухода
		FVector Place;  // Y — для стороны Along = +1
	};
	// Подход длится столько, сколько идёт путь; предупреждение вахты длиннее — первые секунды он ещё под водой, короче — всё быстрее.
	const FKey Arrive[] = {
		{ 0.0f, FVector(ClimbX, ClimbAlong, SunkZ) },
		{ 0.9f, FVector(ClimbX, ClimbAlong, -70) },     // плечи у планширя: ладони ложатся на него
		{ 2.5f, FVector(ClimbX, ClimbAlong, StandZ) },  // подтянулся: грудь над планширем
		{ 3.4f, FVector(DeckX, ClimbAlong, StandZ) },   // переступил на палубу
		{ 4.7f, FVector(GlassX, StandAlong, StandZ) },  // подошёл к окну
		{ 5.0f, FVector(GlassX, StandAlong, StandZ) },
	};
	const FKey Leave[] = {
		{ 0.0f, FVector(GlassX, StandAlong, StandZ) },
		{ 0.5f, FVector(GlassX, StandAlong, StandZ) },  // отнял ладонь от стекла
		{ 1.8f, FVector(DeckX, ClimbAlong, StandZ) },   // к фальшборту тем же путём
		{ 2.8f, FVector(ClimbX, ClimbAlong, StandZ) },  // перешагнул за борт
		{ 3.5f, FVector(ClimbX, ClimbAlong, -40) },     // спустился на руках
		{ 4.1f, FVector(ClimbX, ClimbAlong, SunkZ) },   // отпустил планширь — в воду, с ускорением
	};
	// Пока слушает — правая ладонь на стекле (снаружи, на высоте плеча, справа от него: он лицом к игроку, его правая — минус Y),
	// легла за TouchSeconds.
	const FVector TouchPlace(201, -22, 152);
	const float TouchSeconds = 0.8f;
	// Уходя (задача 39), он подходит к поручню (третий ключ ухода — у того места, где перелезет) и закидывает на него правую
	// руку: дугой через поручень (выше его на RailArcCm) за RailThrowSeconds, и через RailLandSeconds после этого ключа ладонь
	// легла на планширь там же, где её потом держит тело (UMonsterBody: HandSpreadCm правее точки напротив узла,
	// PalmAboveRailCm над ним); пока перешагивает, она лежит, а за RailHandOffSeconds до того, как он за бортом, обе руки
	// ведёт тело. Ползун так же кладёт когти (UCrawlerBody::Touch). Это и есть сброс напряжения игрока (IsNear).
	const float RailThrowSeconds = 0.6f;
	const float RailReachShare = 0.4f;    // к этой доле броска рука уже вся в жесте: дальше ладонь идёт по дуге, видно её путь
	const float RailLandSeconds = 0.2f;   // ладонь легла через столько после того, как он встал у поручня
	const float RailArcCm = 55.f;         // вершина дуги — у плеча: рука поднимается над фальшбортом и падает на него
	const float RailHandSpreadCm = 24.f;
	const float RailPalmAboveCm = 7.f;
	const float RailHandOffSeconds = 0.3f;
	// В кабине поручня нет: сброс — когда он ушёл в лужу на эту долю (голова уже под полом).
	const float SinkLetGoShare = 0.55f;

	// Слушать у двери (оси кормового поста: X — от игрока к корме, Y — вдоль кормовой стены): из воды у борта за углом
	// рубки он лезет через леера между концом фальшборта и первой стойкой (Bridge/ShipExterior) — мимо покрышки на углу,
	// переступает на палубу и идёт вдоль стены к двери, лицом к иллюминатору; уходит тем же путём. Борт — в ClimbX от оси
	// судна, как у окон: корпус симметричен. Ладонь — на полотне двери у его правого бока, ниже иллюминатора.
	const float PortholeClimbX = 262.f;
	const float PortholeX = 252.f;
	const float PortholeAlong = 8.f;   // почти напротив иллюминатора, чуть ближе к борту, откуда пришёл
	const FKey PortholeArrive[] = {
		{ 0.0f, FVector(PortholeClimbX, ClimbX, SunkZ) },
		{ 0.9f, FVector(PortholeClimbX, ClimbX, -70) },
		{ 2.3f, FVector(PortholeClimbX, ClimbX, StandZ) },
		{ 3.0f, FVector(PortholeClimbX, DeckX, StandZ) },     // переступил на палубу
		{ 4.8f, FVector(PortholeX, PortholeAlong, StandZ) },  // дошёл до двери
		{ 5.0f, FVector(PortholeX, PortholeAlong, StandZ) },
	};
	const FKey PortholeLeave[] = {
		{ 0.0f, FVector(PortholeX, PortholeAlong, StandZ) },
		{ 0.5f, FVector(PortholeX, PortholeAlong, StandZ) },  // отнял ладонь от двери
		{ 2.4f, FVector(PortholeClimbX, DeckX, StandZ) },
		{ 3.3f, FVector(PortholeClimbX, ClimbX, StandZ) },
		{ 4.0f, FVector(PortholeClimbX, ClimbX, -40) },
		{ 4.6f, FVector(PortholeClimbX, ClimbX, SunkZ) },
	};
	const FVector PortholePalm(190, -22, 128);  // и сдвиг туда, где он стоит, как TouchPlace

	// К двери (оси кормового поста, Y — в сантиметрах): из воды за кормой, руки на кормовой фальшборт, шаг на корму и по ней
	// к двери (тот же путь, что в сцене 3); уходит тем же путём. Дверь открывается наружу, и он рвёт её на себя, стоя за ней:
	// правая рука — на ручке у свободного края (DoorGrip, ABridgeRoom), легла за TouchSeconds; в каждый удар по расписанию
	// он отдёргивается назад на YankCm и за YankSeconds возвращается. Его видно только в иллюминатор.
	const FKey DoorArrive[] = {
		{ 0.0f, FVector(905, -25, SunkZ) },
		{ 1.0f, FVector(905, -25, -100) },
		{ 3.4f, FVector(905, -25, StandZ) },    // подтянулся на руках
		{ 4.6f, FVector(845, -25, StandZ) },    // переступил на корму
		{ 9.6f, FVector(240, 0, StandZ) },      // дошёл до двери
		{ 10.0f, FVector(240, 0, StandZ) },
	};
	const FKey DoorLeave[] = {
		{ 0.0f, FVector(240, 0, StandZ) },
		{ 0.6f, FVector(240, 0, StandZ) },
		{ 5.6f, FVector(845, -25, StandZ) },
		{ 6.8f, FVector(905, -25, StandZ) },    // перешагнул фальшборт
		{ 7.5f, FVector(905, -25, -40) },
		{ 8.0f, FVector(905, -25, SunkZ) },
	};
	const FVector DoorGrip(195, -30, 110);
	const float YankCm = 10.f;
	const float YankSeconds = 0.35f;

	// Рука к лицу (приход с рукой — с кормы, в проходе к двери): шагает от лужи к игроку на HandStandCm за HandStepSeconds,
	// клонится и тянет правую руку; ладонь — между ним (у груди, HandRestCm до неё) и лицом (HandFaceCm перед глазами),
	// смещена туда, куда метит рука (UMonsterSystem::GetAim).
	const float HandStandCm = 105.f;
	const float HandStepSeconds = 1.2f;
	const float HandRestCm = 40.f;
	const float HandFaceCm = 28.f;     // ближе ладонь ушла бы из кадра: камера видит её перед лицом
	const float HandRaiseSeconds = 0.6f;

	// В кабине — из воды на полу: с потолка у поста капает, натекает чёрная лужа, из неё он поднимается согнувшись
	// и в неё же уходит; лужа сохнет после. Стоит у поста — между столом и стеной.
	const float InsideCm = 145.f;
	const float PuddleEndShare = 0.45f;   // лужа натекла к этой доле подхода, и он начинает подниматься
	const float PuddleRiseStart = 0.3f;
	const float SinkSeconds = 1.8f;       // уходя, опускается в лужу за столько
	const float DrySeconds = 2.5f;        // и лужа сохнет за столько после
	const float PuddleCm = 120.f;         // ширина лужи
	const float PuddleZ = 0.4f;
	const FLinearColor PuddleColor(0.004f, 0.006f, 0.007f);
	const float PuddleRoughness = 0.05f;  // мокрая: блестит под лампой
	const float CeilingCm = 215.f;
	const float DripRate = 2.5f;          // густота капель, пока натекает лужа

	// Вода: где он выходит из неё и уходит в неё — всплеск и брызги; вылез — с него ещё капает.
	const float SplashSeconds = 0.6f;
	const float SplashRate = 1.2f;
	const float WetSeconds = 4.f;
	const float WetDripRate = 0.35f;
	const float WetDripZ = 120.f;

	// Пока слушает: наклон к стеклу (или к игроку) — ListenLean сразу и до полного по шуму; голова поворачивается
	// к игроку, когда шум дошёл до 1 / NoiseAttention.
	const float ListenLean = 0.35f;
	const float NoiseAttention = 2.5f;
	// Растворяется он, только когда и макушка ушла под воду или под пол: между этими высотами узла (как фигуры сцен, Bridge/Stage.cpp).
	const float HiddenZ = -310.f;
	const float ShownZ = -280.f;

	// Заглушка на случай, если модели нет в проекте.
	const FLinearColor FigureColor(0.015f, 0.015f, 0.02f);

	float Share(float Value, float From, float To)
	{
		return FMath::SmoothStep(0.f, 1.f, (Value - From) / (To - From));
	}

	TArrayView<const FKey> GetKeys(EMonsterPath Path, bool bLeave)
	{
		switch (Path)
		{
		case EMonsterPath::Door:     return bLeave ? MakeArrayView(DoorLeave) : MakeArrayView(DoorArrive);
		case EMonsterPath::Porthole: return bLeave ? MakeArrayView(PortholeLeave) : MakeArrayView(PortholeArrive);
		default:                     return bLeave ? MakeArrayView(Leave) : MakeArrayView(Arrive);
		}
	}

	// Точка пути в момент Time: между ключами плавно; последний отрезок ухода — с ускорением (он падает).
	FVector Sample(TArrayView<const FKey> Keys, float Time, bool bFall)
	{
		FVector Place = Keys.Last().Place;
		for (int32 Index = 1; Index < Keys.Num(); ++Index)
		{
			if (Time < Keys[Index].Seconds)
			{
				const float Alpha = FMath::Clamp((Time - Keys[Index - 1].Seconds) / (Keys[Index].Seconds - Keys[Index - 1].Seconds), 0.f, 1.f);
				const bool bDrop = bFall && Index == Keys.Num() - 1;
				Place = FMath::Lerp(Keys[Index - 1].Place, Keys[Index].Place, double(bDrop ? Alpha * Alpha : FMath::SmoothStep(0.f, 1.f, Alpha)));
				break;
			}
		}
		return Place;
	}
}

EMonsterPath AMonsterFigure::ChoosePath(EMonsterVisit Kind, bool bInside, float Yaw)
{
	if (Kind == EMonsterVisit::Door)
	{
		return EMonsterPath::Door;
	}
	// В кабине путь не нужен (там только время подхода — как у окна).
	return !bInside && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, 180.f)) < 1.f ? EMonsterPath::Porthole : EMonsterPath::Window;
}

float AMonsterFigure::GetPathSeconds(EMonsterPath Path, bool bLeave)
{
	return GetKeys(Path, bLeave).Last().Seconds;
}

FVector AMonsterFigure::GetPathPlace(EMonsterPath Path, float Yaw, float Along, bool bLeave, float Time)
{
	FVector Local = Sample(GetKeys(Path, bLeave), Time, bLeave);
	Local.Y *= Path == EMonsterPath::Door ? 1.f : Along;
	return FRotator(0, Yaw, 0).RotateVector(Local);
}

float AMonsterFigure::GetRailSeconds(EMonsterPath Path)
{
	return GetKeys(Path, true)[2].Seconds + RailLandSeconds;
}

bool AMonsterFigure::GetRailPalm(EMonsterPath Path, float Yaw, float Along, FVector& OutPalm)
{
	// Поручень — напротив места, где он уже за бортом (четвёртый ключ ухода); правая рука — правее, если стоять лицом к воде.
	FVector Rail;
	FVector Outward;
	if (!ShipHull::NearestRail(GetPathPlace(Path, Yaw, Along, true, GetKeys(Path, true)[3].Seconds), Rail, Outward))
	{
		return false;
	}
	OutPalm = Rail + FVector(-Outward.Y, Outward.X, 0) * RailHandSpreadCm + FVector(0, 0, RailPalmAboveCm);
	return true;
}

float AMonsterFigure::GetLetGoSeconds() const
{
	return bInside ? SinkSeconds * SinkLetGoShare : GetRailSeconds(ChoosePath(Kind, bInside, Yaw));
}

bool AMonsterFigure::IsNear() const
{
	return (Phase == EPhase::Arrive || Phase == EPhase::Stay || Phase == EPhase::Leave) && !bLetGo;
}

AMonsterFigure::AMonsterFigure()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Center"));
	Figure = CreateDefaultSubobject<USceneComponent>(TEXT("Figure"));
	Figure->SetupAttachment(RootComponent);
	Body = CreateDefaultSubobject<UMonsterBody>(TEXT("Body"));
	Body->SetupAttachment(Figure);
	FinalBody = CreateDefaultSubobject<UCrawlerBody>(TEXT("FinalBody"));
	FinalBody->SetupAttachment(Figure);
}

UMonsterBody* AMonsterFigure::GetBody() const
{
	return bFinal ? FinalBody : Body;
}

int32 AMonsterFigure::GetSteps() const
{
	return FinalBody->GetSteps();
}

FVector AMonsterFigure::GetLastStep() const
{
	return FinalBody->GetLastStep();
}

bool AMonsterFigure::IsLastStepHind() const
{
	return FinalBody->IsLastStepHind();
}

FVector AMonsterFigure::GetSoundPoint() const
{
	return GetBody()->GetSocketLocation(TEXT("head"));  // кости нет (модели нет) — место самой фигуры
}

void AMonsterFigure::BeginPlay()
{
	Super::BeginPlay();
	Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();
	bFinalReady = FinalBody->Setup(0);
	if (!Body->Setup(0))
	{
		AddBasicShape(this, Figure, TEXT("Body"), TEXT("Cylinder"), FVector(0, 0, -100), FVector(40, 40, 400), FigureColor);
		AddBasicShape(this, Figure, TEXT("Shoulders"), TEXT("Cube"), FVector(0, 0, 105), FVector(26, 70, 22), FigureColor);
		AddBasicShape(this, Figure, TEXT("Head"), TEXT("Sphere"), FVector(0, 0, 131), FVector(30, 30, 34), FigureColor);
	}
	Figure->SetVisibility(false, true);
	Puddle = AddBasicShape(this, RootComponent, TEXT("Puddle"), TEXT("Cylinder"), FVector::ZeroVector, FVector(PuddleCm, PuddleCm, 0.4f), PuddleColor);
	if (Puddle)
	{
		Puddle->SetCastShadow(false);
		Puddle->SetVisibility(false);
		if (UMaterialInstanceDynamic* Paint = Cast<UMaterialInstanceDynamic>(Puddle->GetMaterial(0)))
		{
			Paint->SetScalarParameterValue(TEXT("Roughness"), PuddleRoughness);
		}
	}
	Particles = NewObject<UStageParticles>(this, TEXT("Particles"));
	Particles->SetupAttachment(RootComponent);
	Particles->RegisterComponent();
	Particles->Setup();
	SetActorEnableCollision(false);  // только для вида: щелчки проходят сквозь фигуру к приборам
}

void AMonsterFigure::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Что он делает: подходит, стоит, уходит. Уход идёт своим временем и дольше, чем уход у системы (MonsterLeaveSeconds):
	// фигура только показывает, а не торопить же её прыжок за борт. Вахта кончилась, пока он подходил, — тем же путём назад.
	const EMonsterState State = Monster->GetState();
	const auto Start = [this]()
	{
		Yaw = Monster->GetYaw();
		bInside = Monster->IsInside();
		Kind = Monster->GetVisitKind();
	};
	if (State == EMonsterState::Approach && (Phase == EPhase::Hidden || Phase == EPhase::Leave))
	{
		Phase = EPhase::Arrive;
		Start();
		Along = Along > 0 ? -1.f : 1.f;  // лезет то слева, то справа от окна
		Pool = 0;
		bLetGo = false;
	}
	else if (State == EMonsterState::Listen && Phase != EPhase::Stay)
	{
		if (Phase == EPhase::Hidden)  // начал сразу со «слушает» (ключи кадров): встаёт на место
		{
			Start();
			Pool = 1;
			bLetGo = false;
		}
		Phase = EPhase::Stay;
		Time = 0;
	}
	else if ((State == EMonsterState::Leave || State == EMonsterState::Away) && Phase == EPhase::Stay)
	{
		Phase = EPhase::Leave;
		Time = 0;
	}
	else if (State == EMonsterState::Away && Phase == EPhase::Arrive)
	{
		Phase = EPhase::Retreat;
	}
	// Засов не выдержал: в дверь входит фигура сцены (SceneDoorFail), а эта стоит за закрытой дверью — там её не видно.
	if (Kind == EMonsterVisit::Door && Ship->GetCatch() == ECatch::Door)
	{
		Phase = EPhase::Hidden;
	}

	// Кто приходит: в финальной стадии — ползун. Тело меняется, только пока фигура спрятана.
	if (Phase == EPhase::Hidden)
	{
		bFinal = bFinalReady && Director->IsMonsterFinal();
	}
	UMonsterBody* const Active = GetBody();
	const bool bDoor = Kind == EMonsterVisit::Door;
	const EMonsterPath Path = ChoosePath(Kind, bInside, Yaw);
	const float Warn = FMath::Max(Monster->GetWarnSeconds(), 0.1f);
	const float ArriveSeconds = GetPathSeconds(Path, false);
	const float Pace = FMath::Min(Warn / ArriveSeconds, 1.f);  // короткое предупреждение — подход быстрее
	const float Before = Time;
	switch (Phase)
	{
	case EPhase::Arrive:
		Time = FMath::Max(Monster->GetStateSeconds() - (Warn - ArriveSeconds * Pace), 0.f) / Pace;
		break;
	case EPhase::Retreat:
		Time -= DeltaSeconds / Pace;
		break;
	default:
		Time += DeltaSeconds;
		break;
	}
	// Сброс напряжения игрока (задача 39): уходя, закинул руку на поручень (в кабине — ушёл в лужу). Вахта сменилась при нём
	// («Заново», рассвет) или он повернул назад, не дойдя, — сброс сразу, без оглядывания: прежний приход уже не в счёт.
	if (Phase == EPhase::Leave && !bLetGo && Before < GetLetGoSeconds() && Time >= GetLetGoSeconds())
	{
		bLetGo = true;
		++LetGoCount;
#if !UE_BUILD_SHIPPING
		UE_LOG(LogUnmoored, Display, TEXT("Monster: let go (%s)"), bInside ? TEXT("into the puddle") : TEXT("hand on the rail"));  // кадры проверки ловят эту строку
#endif
	}
	if (Ship->GetWatchStarts() != WatchSeen || Phase == EPhase::Retreat)
	{
		WatchSeen = Ship->GetWatchStarts();
		bLetGo = true;
	}
	const float LeaveSeconds = bInside ? SinkSeconds : GetPathSeconds(Path, true);
	const bool bGone = Phase == EPhase::Hidden || (Phase == EPhase::Retreat && Time <= 0) || (Phase == EPhase::Leave && Time >= LeaveSeconds);
	if (bGone && Phase != EPhase::Hidden)
	{
		Phase = EPhase::Hidden;
		Time = 0;
	}

	// Лужа в кабине: натекает на подходе, стоит, пока он здесь, сохнет после ухода.
	const bool bShown = Phase != EPhase::Hidden;
	if (bInside)
	{
		const float Target = Phase == EPhase::Arrive ? Share(Time / ArriveSeconds, 0.f, PuddleEndShare) : (Phase == EPhase::Stay ? 1.f : 0.f);
		Pool = Target > Pool ? Target : FMath::Max(Pool - DeltaSeconds / DrySeconds * (Phase == EPhase::Leave && Time < SinkSeconds * 0.6f ? 0.f : 1.f), Target);
	}
	else
	{
		Pool = 0;
	}
	const FRotator Facing(0, Yaw, 0);
	const FVector Direction = Facing.Vector();
	if (Puddle)
	{
		if (Puddle->GetVisibleFlag() != (Pool > 0.01f))
		{
			Puddle->SetVisibility(Pool > 0.01f);
		}
		if (Pool > 0.01f)
		{
			PlaceBasicShape(Puddle, Direction * InsideCm + FVector(0, 0, PuddleZ), FVector(PuddleCm * Pool, PuddleCm * Pool, 0.4f));
		}
	}

	// Видимость — только по перемене: вызов с детьми каждый кадр помечает их всех для перерисовки (CLAUDE.md).
	if (Figure->GetVisibleFlag() != bShown)
	{
		Figure->SetVisibility(bShown, true);
		if (bShown)
		{
			(bFinal ? static_cast<UMonsterBody*>(Body) : FinalBody.Get())->SetVisibility(false, true);  // второе тело не видно
		}
	}
	if (!bShown)
	{
		Body->Forget();
		FinalBody->Forget();
		LastZ = SunkZ;
		return;
	}

	// Где он: в кабине — над лужей, поднимается и опускается; снаружи — по ключам пути (к окну, к двери ломиться или
	// слушать у двери). Пока слушает: наклон к стеклу (или к игроку) — ListenLean сразу и до полного по шуму.
	const bool bListening = Phase == EPhase::Stay && State == EMonsterState::Listen;
	float Attention = bListening ? FMath::Min(Monster->GetNoise() * NoiseAttention, 1.f) : 0.f;
	float Lean = bListening ? ListenLean + (1 - ListenLean) * Monster->GetNoise() : 0.f;
	FVector Place;
	if (!bInside)
	{
		Place = GetPathPlace(Path, Yaw, Along, Phase == EPhase::Leave, Phase == EPhase::Stay ? ArriveSeconds : Time);
		// Ладонь: у окна — на стекле, у двери — на полотне под иллюминатором, ломясь — на ручке (рвёт дверь на себя).
		// Легла за TouchSeconds; уходя, он отнимает её, пока стоит (второй ключ ухода).
		const float Hold = Phase == EPhase::Stay ? FMath::Min(Time / TouchSeconds, 1.f)
			: Phase == EPhase::Leave ? 1.f - FMath::Min(Time / GetKeys(Path, true)[1].Seconds, 1.f) : 0.f;
		const FVector Palm = bDoor ? DoorGrip : Path == EMonsterPath::Porthole ? PortholePalm + FVector(0, PortholeAlong * Along, 0)
			: TouchPlace + FVector(0, StandAlong * Along, 0);
		if (Hold > 0)
		{
			Active->Touch(Facing.RotateVector(Palm), FMath::SmoothStep(0.f, 1.f, Hold));
		}
		// Уходя — правая рука дугой на поручень, лежит, пока он перешагивает, потом руки ведёт тело.
		FVector RailPalm;
		if (Phase == EPhase::Leave && GetRailPalm(Path, Yaw, Along, RailPalm))
		{
			const float Throw = FMath::Clamp((Time - GetRailSeconds(Path) + RailThrowSeconds) / RailThrowSeconds, 0.f, 1.f);
			const float Off = FMath::Clamp((Time - GetKeys(Path, true)[3].Seconds + RailHandOffSeconds) / RailHandOffSeconds, 0.f, 1.f);
			const float Weight = FMath::SmoothStep(0.f, RailReachShare, Throw) * (1.f - FMath::SmoothStep(0.f, 1.f, Off));
			if (Weight > 0)
			{
				Active->Touch(RailPalm + FVector(0, 0, RailArcCm * FMath::Sin(PI * Throw)), Weight);
			}
		}
		if (bDoor)
		{
			// В удар — рывок назад, от двери.
			const float Yank = Monster->IsBanging() ? FMath::Sin(PI * FMath::Min(Monster->GetSinceStrike() / YankSeconds, 1.f)) : 0.f;
			Place += Direction * (YankCm * Yank);
			Attention = 0;
			Lean = bListening ? ListenLean : 0.f;
		}
	}
	else
	{
		const bool bHand = Kind == EMonsterVisit::Hand && Phase != EPhase::Arrive;
		const float Up = Phase == EPhase::Leave ? 1.f - Share(Time, 0.f, SinkSeconds)
			: Phase == EPhase::Stay ? 1.f : Share(Time / ArriveSeconds, PuddleRiseStart, 1.f);
		const float Distance = !bHand ? InsideCm : (Phase == EPhase::Stay ? FMath::Lerp(InsideCm, HandStandCm, Share(Time, 0.f, HandStepSeconds)) : HandStandCm);
		Place = Direction * Distance + FVector(0, 0, FMath::Lerp(SunkZ, StandZ, Up));
		if (Phase == EPhase::Arrive && Time / ArriveSeconds < PuddleEndShare)
		{
			Particles->Emit(TEXT("drips"), Direction * InsideCm + FVector(0, 0, CeilingCm), DripRate, DeltaSeconds);
		}
		// Рука к лицу: ладонь идёт от его груди к глазам игрока и смещена туда, куда она метит; голову он держит к игроку.
		const ABridgePawn* Eyes = Cast<ABridgePawn>(UGameplayStatics::GetPlayerPawn(this, 0));
		if (bHand && bListening && Eyes)
		{
			const FVector Eye = Eyes->GetEyeCenter();
			const FVector ToHim = (Place - Eye).GetSafeNormal2D();
			const FVector Right = FVector::CrossProduct(FVector::UpVector, ToHim);
			const FVector2f Aim = Monster->GetAim();
			const float Reach = Monster->GetReach();
			const FVector Palm = Eye + ToHim * FMath::Lerp(float(FVector::Dist2D(Place, Eye)) - HandRestCm, HandFaceCm, Reach) + Right * Aim.X + FVector::UpVector * Aim.Y;
			Active->Touch(Palm, Share(Time, 0.f, HandRaiseSeconds) * FMath::Min(Reach * 4.f, 1.f));
			Attention = 1;
			Lean = ListenLean + (1 - ListenLean) * Reach;
		}
	}

	// Вода: ступни прошли её уровень — всплеск (звук берёт ACabinSound по счётчику) и брызги; вылез — с него капает.
	const float FeetAboveWater = ShipHull::WaterZ + 40.f;
	if (!bInside && (LastZ < FeetAboveWater) != (Place.Z < FeetAboveWater) && LastZ > SunkZ + 1.f)
	{
		++SplashCount;
		SplashLeft = SplashSeconds;
		bOut = Place.Z > LastZ;  // вылезает: брызги и капли с него; падает: столб брызг выше фальшборта
		WetLeft = bOut ? WetSeconds : 0.f;
	}
	LastZ = Place.Z;
	if (SplashLeft > 0)
	{
		SplashLeft -= DeltaSeconds;
		Particles->Emit(bOut ? TEXT("spray") : TEXT("plunge"), FVector(Place.X, Place.Y, ShipHull::WaterZ), SplashRate, DeltaSeconds);
	}
	if (WetLeft > 0)
	{
		WetLeft -= DeltaSeconds;
		Particles->Emit(TEXT("drips"), FVector(Place.X, Place.Y, Place.Z + WetDripZ), WetDripRate, DeltaSeconds);
	}
	Figure->SetRelativeLocationAndRotation(Place, FRotator(0, Yaw + 180, 0));  // лицом к игроку

	// Шум копится, только пока он слушает (UMonsterSystem); подходя и уходя, он не прислушивается.
	Active->Follow(DeltaSeconds, Attention, Lean, FMath::SmoothStep(HiddenZ, ShownZ, float(Place.Z)));
}
