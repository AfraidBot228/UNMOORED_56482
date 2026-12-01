#include "Bridge/WhaleChase.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/KrakenParts.h"
#include "Bridge/StageParticles.h"
#include "Cutscene/CutsceneSystem.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Ship/ShipState.h"
#include "Watch/WatchDirector.h"

namespace
{
	const FLinearColor Dark(0.015f, 0.015f, 0.02f);

	// Тело — справа за кормой: из правого окна видно, если повернуться к посту «Находки» и чуть назад.
	const float ChaseYaw = 118.f;
	const float NearestCm = 1100.f;     // кракен догнал: тело почти у борта
	const float CmPerGap = 45.f;        // единица расстояния погони — столько сантиметров на виде
	const float SurfaceCm = -420.f;     // над водой — голова и поднятые щупальца, остальное под водой
	const float BobCm = 60.f;           // то поднимается, то уходит глубже
	const float BobSeconds = 7.f;

	// Щупальца у бортов: где основание (направление, расстояние, высота), длина, на сколько поднимается и за сколько.
	// Основание — у самой воды (-150 см): над ним щупальце поднимается примерно на половину длины.
	struct FTentacleRest
	{
		float Yaw;
		float DistanceCm;
		float BaseCm;
		float LengthCm;
		float RiseCm;
		float RiseSeconds;
	};
	const FTentacleRest Rests[] = {
		{ -43.f, 453.f, -230.f, 600.f, 160.f, 6.f },   // у бака слева, за бортом (бак — до |Y| 268 на X 330), в переднем окне: хватает бак
		{ -72.f, 460.f, -230.f, 600.f, 150.f, 7.5f },  // у левого борта — бьёт по корпусу
		{ 140.f, 700.f, -260.f, 750.f, 200.f, 8.5f },  // за кормой справа, у тела
		{ 22.f, 680.f, -300.f, 700.f, 180.f, 9.5f },   // впереди справа, у форштевня
	};
	const int32 HullTentacle = 1;
	const int32 GripTentacle = 0;   // щупальце у бака: из этой точки его дугу над баком видно из переднего окна
	int32 StrikerOf(EKrakenStrike Kind)
	{
		return Kind == EKrakenStrike::Hull ? HullTentacle : GripTentacle;
	}
	const float SwayDegrees = 7.f;  // щупальце покачивается от борта и к борту
	// Щупальце гнёт код (UTentacleBody::Pose): в покое оно дугой клонится к судну, конец загнут крюком.
	const float RestCurlDegrees = 135.f;   // дугой, а не столбом: основание клонится от судна, конец — к нему
	const float RestHookDegrees = 40.f;
	const float RestLeanDegrees = -22.f;
	const float WindupCurlDegrees = 25.f;  // в замахе щупальце выпрямляется
	// Хватка: щупальце впереди поднимается над форштевнем и прижимает концом палубу бака (AShipExterior: верх —
	// ShipHull::BowDeckZ, 95 см; слева от рубки на баке ничего не стоит) перед рубкой, мимо мачты; сжатие давит,
	// ослабление приподнимает конец; каждый рывок отводит щупальце к воде. Вырвалось — щупальце сползает за борт
	// за GripLetGoSeconds.
	const FVector GripTarget(265, -45, 100);
	const float GripSqueezeCurl = 6.f;   // сжато: конец давит в палубу
	const float GripSlackCurl = 14.f;    // ослаблено: конец приподнимается
	const float GripSlipDegrees = 5.f;   // каждый рывок отводит щупальце к воде
	const float GripLetGoSeconds = 2.5f;
	const float GripHookDegrees = 60.f;   // конец загнут крюком: щупальце поднимается над фальшбортом и ложится на палубу

	// Чем ближе кракен, тем выше и злее щупальца у бортов: далеко (расстояние FarGap и больше) они едва выходят из воды
	// (ниже на FarLowerCm) и хлещут вдвое реже; догоняет — поднимаются в полный рост.
	const float FarGap = 30.f;
	const float NearGap = 6.f;
	const float FarLowerCm = 170.f;

	// Удар читается заранее: за StrikeWindupSeconds до поломки по расписанию (UWatchDirector::GetNextBreakIn) щупальце,
	// которое ударит, поднимается из воды выше обычного и отклоняется назад — замах; тело в это время начинает удар.
	// Поломка — щупальце за StrikeHitSeconds бьёт по борту, держится до StrikeHoldSeconds и сползает в воду
	// к StrikeEndSeconds.
	const float StrikeWindupSeconds = 1.8f;
	const float WindupBackDegrees = -26.f;
	const float WindupRiseCm = 110.f;
	const float BowBaseCm = -150.f;  // щупальце у бака: кончик — на высоте окна
	const float HullBaseCm = -170.f;
	const float BowLeanDegrees = 20.f;  // щупальце у бака сильнее не клонится: кончик прошёл бы сквозь стену рубки
	const float HullHitDegrees = 40.f;
	const float StrikeHitSeconds = 0.3f;
	const float StrikeHoldSeconds = 3.f;   // прижатое к стеклу щупальце видно, пока игрок поворачивается к поломке
	const float StrikeEndSeconds = 5.f;
	const float RecoverSeconds = 4.f;      // после удара щупальце снова медленно поднимается из воды на своё место

	// Ниоткуда они не появляются: погоня началась — тело и щупальца поднимаются из глубины, щупальца по очереди.
	const float DeepCm = -1000.f;           // так глубоко их не видно (растворены, как фигуры сцен)
	const float EmergeSeconds = 8.f;
	const float TentacleEmergeDelay = 1.5f;
	const float KrakenHiddenCm = -900.f;   // растворение тела по высоте — как у кракена в Bridge/Stage.cpp
	const float KrakenShownCm = -350.f;

	// Ночь пройдена: щупальца отпускают судно и за LetGoSeconds сползают в воду; сцена после ночи (рассвет финала)
	// открывается видом на тело: оно напоследок поднимается на RearCm, отстаёт и с SinkDelaySeconds за SinkSeconds уходит
	// в глубину — не дальше SinkFromCm, чтобы его было видно в мгле.
	const float FallBehindCmPerSecond = 60.f;
	const float LetGoSeconds = 6.f;
	const float SinkSeconds = 7.f;
	const float SinkDelaySeconds = 3.5f;  // сначала он поднимается из воды — его видно, — потом тонет
	const float RearCm = 90.f;
	const float RearSeconds = 2.5f;
	const float SinkFromCm = 1700.f;

	// Жизнь: тело медленно водит головой из стороны в сторону; щупальце иногда хлещет — резкий рывок к рубке и обратно,
	// не доставая до неё. Промежутки и щупальце — случайные.
	const float LookAroundDegrees = 10.f;
	const float LookAroundSeconds = 11.f;
	const float LashDegrees = 14.f;
	const float LashUpSeconds = 0.25f;
	const float LashDownSeconds = 1.2f;
	const float LashGapMin = 5.f;
	const float LashGapMax = 12.f;

	// Удар: брызги там, где щупальце бьёт по воде у борта; удар по корпусу — пыль и капли с потолка кабины.
	const float WaterCm = -150.f;
	const int32 SplashCount = 60;
	const int32 DustCount = 70;
	const int32 DripCount = 12;
	const FVector CeilingSpot(0, 0, 215);

	// Звук удара — там, куда пришлось щупальце: у стены рубки (она в 2 м от игрока), на высоте окна.
	const float StrikeSoundCm = 210.f;
	const float StrikeSoundZ = 140.f;
}

namespace
{
	FTentaclePose Blend(const FTentaclePose& A, const FTentaclePose& B, float Share)
	{
		FTentaclePose Out;
		Out.Base = FMath::Lerp(A.Base, B.Base, Share);
		Out.Yaw = A.Yaw + FMath::FindDeltaAngleDegrees(A.Yaw, B.Yaw) * Share;
		Out.Lean = FMath::Lerp(A.Lean, B.Lean, Share);
		Out.Curl = FMath::Lerp(A.Curl, B.Curl, Share);
		Out.Hook = FMath::Lerp(A.Hook, B.Hook, Share);
		Out.Calm = FMath::Lerp(A.Calm, B.Calm, Share);
		return Out;
	}

	// Поза щупальца с основанием Base, при которой его конец приходится в Target: изгиб — такой, чтобы конец был
	// на нужном расстоянии от основания (делением пополам по UTentacleBody::GetTipOffset), потом узел наклоняется
	// и поворачивается, пока конец не смотрит на цель. Модели нет — щупальце просто клонится к цели.
	FTentaclePose AimTip(const UTentacleBody* Body, const FVector& Base, const FVector& Target, float Hook)
	{
		const FVector To = Target - Base;
		FTentaclePose Pose;
		Pose.Base = Base.Z;
		Pose.Yaw = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X));
		Pose.Lean = 30.f;
		Pose.Curl = 90.f;
		Pose.Hook = Hook;
		Pose.Calm = 1;  // прижато: волна не бежит
		if (!Body)
		{
			return Pose;
		}
		float Low = 0.f;
		float High = 330.f;
		for (int32 Step = 0; Step < 24; ++Step)
		{
			const float Mid = (Low + High) / 2;
			(Body->GetTipOffset(Mid, Hook).Size() > To.Size() ? Low : High) = Mid;
		}
		Pose.Curl = (Low + High) / 2;
		// Наклон (тангаж p узла: X вверх к Z) — чтобы конец поднялся на высоту цели: x·sin p + z·cos p = |Tip|·To.Z/|To|.
		const FVector Tip = Body->GetTipOffset(Pose.Curl, Hook);
		const float Radius = FMath::Max(float(FVector2D(Tip.X, Tip.Z).Size()), 1.f);
		const float Height = float(Tip.Size() * To.Z / FMath::Max(To.Size(), 1.0));
		// Решений два; берётся то, где основание ближе к отвесу: щупальце поднимается из воды и ложится на цель через бак.
		const float Arc = FMath::Asin(FMath::Clamp(Height / Radius, -1.f, 1.f));
		const float Turn = FMath::Atan2(float(Tip.Z), float(Tip.X));
		const float Pitch = FMath::Cos(Arc - Turn) >= FMath::Cos(PI - Arc - Turn) ? Arc - Turn : PI - Arc - Turn;
		const FVector Pitched = FRotator(FMath::RadiansToDegrees(Pitch), 0, 0).RotateVector(Tip);
		// Поворот — чтобы конец смотрел на цель по сторонам света.
		Pose.Lean = -FMath::RadiansToDegrees(Pitch);
		Pose.Yaw = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X) - FMath::Atan2(Pitched.Y, Pitched.X));
		return Pose;
	}
}

AWhaleChase::AWhaleChase()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Center"));
	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
}

FVector AWhaleChase::GetBodyPoint() const
{
	return Body->GetComponentLocation();
}

FVector AWhaleChase::GetStrikePoint() const
{
	const FTentacleRest& Hit = Rests[StrikerOf(StrikeKind)];
	return GetActorTransform().TransformPosition(FRotator(0, Hit.Yaw, 0).Vector() * StrikeSoundCm + FVector(0, 0, StrikeSoundZ));
}

void AWhaleChase::BeginPlay()
{
	Super::BeginPlay();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Kraken = NewObject<UKrakenBody>(this, TEXT("Kraken"));
	Kraken->SetupAttachment(Body);
	Kraken->RegisterComponent();
	if (!Kraken->Setup())
	{
		Kraken->DestroyComponent();
		Kraken = nullptr;
		AddBasicShape(this, Body, TEXT("Hull"), TEXT("Sphere"), FVector(0, 0, 0), FVector(1400, 500, 450), Dark);
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Rests); ++Index)
	{
		USceneComponent* Pivot = NewObject<USceneComponent>(this, *FString::Printf(TEXT("Tentacle%d"), Index));
		Pivot->SetupAttachment(RootComponent);
		Pivot->RegisterComponent();
		UTentacleBody* Tentacle = NewObject<UTentacleBody>(this, *FString::Printf(TEXT("TentacleBody%d"), Index));
		Tentacle->SetupAttachment(Pivot);
		Tentacle->RegisterComponent();
		const float Phase = FMath::Frac(Index * 0.618f);
		Bodies.Add(Tentacle);
		if (!Tentacle->Setup(Phase, Rests[Index].LengthCm, 0.6f + 0.25f * Phase))  // медленно: огромное щупальце в воде не дёргается
		{
			Bodies.Last() = nullptr;
			Tentacle->DestroyComponent();
			AddBasicShape(this, Pivot, *FString::Printf(TEXT("TentacleStub%d"), Index), TEXT("Cylinder"),
				FVector(0, 0, Rests[Index].LengthCm / 2), FVector(50, 50, Rests[Index].LengthCm), Dark);
		}
		Tentacles.Add(Pivot);
	}
	Particles = NewObject<UStageParticles>(this, TEXT("Particles"));
	Particles->SetupAttachment(RootComponent);
	Particles->RegisterComponent();
	Particles->Setup();
	Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	Random.Initialize(23);
	RootComponent->SetVisibility(false, true);
	SetActorEnableCollision(false);  // только для вида: щелчки проходят сквозь кракена к приборам
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("WhaleGap="), DebugGap);  // ключ для кадров, Debug/DebugKeys.h
#endif
}

void AWhaleChase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Погоня идёт — кракен виден. Ночь пройдена — он отстаёт и в сцене после неё уходит в глубину; исчезать на глазах
	// ему нельзя, поэтому прячется он, только уйдя под воду.
	const bool bChaseNight = Director->IsWhaleChase();
	const bool bWork = Director->GetPhase() == EWatchPhase::Work && bChaseNight;
	const bool bAfter = ChaseSeconds > 0 && bChaseNight && !bWork;
	const bool bFinale = bAfter && Cutscene->IsPlaying();  // сцена после пройденной ночи
	const float SceneTime = bFinale ? Cutscene->GetSceneTime() : 0.f;
	const float Sink = bFinale ? FMath::SmoothStep(SinkDelaySeconds, SinkDelaySeconds + SinkSeconds, SceneTime) : 0.f;
	const bool bShown = bWork || (bAfter && Sink < 1);
	if (RootComponent->GetVisibleFlag() != bShown)
	{
		RootComponent->SetVisibility(bShown, true);  // только по перемене: с детьми каждый кадр — дорого (CLAUDE.md)
	}
	if (!bShown)
	{
		for (int32 Index = 0; Index < ConsumerCount; ++Index)
		{
			WasBroken[Index] = false;  // поломки прошлой вахты — не удары этой погони
		}
		StrikeTime = -1;
		ChaseSeconds = 0;
		AfterSeconds = 0;
		bWasGripped = false;
		GripLetGo = 0;
		return;
	}
	if (bWork && Ship->GetWatchStarts() != SeenStarts)
	{
		// Погоня началась или начата заново: всё снова поднимается из глубины.
		SeenStarts = Ship->GetWatchStarts();
		ChaseSeconds = 0;
		AfterSeconds = 0;
		StrikeTime = -1;
		bWindup = false;
	}
	if (ChaseSeconds == 0)
	{
		LastLash.Init(-100.f, Tentacles.Num());
		NextLash = Random.FRandRange(LashGapMin, LashGapMax);
	}
	ChaseSeconds += DeltaSeconds;
	AfterSeconds = bAfter ? AfterSeconds + DeltaSeconds : 0.f;

	// Замах: до удара по расписанию осталось меньше StrikeWindupSeconds. Поломка (Breaks) — щупальце у левого борта
	// бьёт по корпусу; хватка (Grips) — щупальце у бака хватает бак.
	EKrakenStrike NextKind = EKrakenStrike::Hull;
	const float StrikeIn = bWork ? Director->GetNextStrikeIn(&NextKind) : -1.f;
	const float Windup = StrikeIn >= 0 && StrikeIn < StrikeWindupSeconds ? 1.f - StrikeIn / StrikeWindupSeconds : 0.f;
	if (Windup > 0 && !bWindup)
	{
		bWindup = true;
		if (Kraken)
		{
			Kraken->Strike();  // тело начинает удар заранее: щупальце у борта — его продолжение
		}
	}

	// Удар: новая поломка, судно схвачено.
	const auto Hit = [this](EKrakenStrike Kind)
	{
		StrikeKind = Kind;
		++StrikeCount;
		StrikeTime = 0;
		if (Kraken && !bWindup)
		{
			Kraken->Strike();  // поломка не по расписанию (ключ -Break): без замаха
		}
		bStrikeWound = bWindup;
		bWindup = false;
		// Брызги у борта, откуда бьёт щупальце; удар по корпусу ещё стряхивает пыль и капли с потолка кабины.
		const FTentacleRest& From = Rests[StrikerOf(Kind)];
		Particles->Burst(TEXT("spray"), FRotator(0, From.Yaw, 0).Vector() * (From.DistanceCm - 150.f) + FVector(0, 0, WaterCm), SplashCount);
		Particles->Burst(TEXT("dust"), CeilingSpot, DustCount);
		Particles->Burst(TEXT("drips"), CeilingSpot, DripCount);
	};
	for (int32 Index = 0; Index < ConsumerCount; ++Index)
	{
		const bool bBroken = Ship->IsBroken(EConsumer(Index));
		if (bWork && bBroken && !WasBroken[Index])
		{
			Hit(EKrakenStrike::Hull);
		}
		WasBroken[Index] = bBroken;
	}
	const bool bGripped = bWork && Director->IsGripped();
	if (bGripped && !bWasGripped)
	{
		Hit(EKrakenStrike::Grip);
		GripSlip = 0;
	}
	GripLetGo = bGripped ? 0.f : (bWasGripped ? DeltaSeconds : (GripLetGo > 0 ? GripLetGo + DeltaSeconds : 0.f));
	bWasGripped = bGripped;
	GripSlip = FMath::FInterpTo(GripSlip, bGripped ? float(Director->GetGripPulls()) : GripSlip, DeltaSeconds, 4.f);  // рывок — хватка съезжает
	StrikeTime = StrikeTime >= 0 ? StrikeTime + DeltaSeconds : StrikeTime;

	// Тело: головой к судну, идёт следом, медленно водя головой; в начале погони поднимается из глубины. Ночь пройдена —
	// отстаёт от того места, где было, в сцене после ночи уходит в глубину.
	const float Time = GetWorld()->GetTimeSeconds();
	const float Gap = DebugGap >= 0 ? DebugGap : Director->GetWhaleGap();
	if (bWork)
	{
		LastDistance = NearestCm + CmPerGap * FMath::Max(Gap, 0.f);
	}
	// Итог на мониторе — тело стоит, где было. Сцена после ночи открывается видом на него: если оно дальше SinkFromCm,
	// его не было бы видно в мгле, поэтому сцена берёт его ближе — пока взгляд ещё поворачивается от поста «Эфир»
	// к правому окну, переставить незаметно; дальше оно отстаёт и тонет.
	const float Distance = bFinale ? FMath::Min(LastDistance, SinkFromCm) + FallBehindCmPerSecond * SceneTime : LastDistance;
	const float Bob = BobCm * FMath::Sin(2.f * PI * Time / BobSeconds);
	const float Emerge = FMath::SmoothStep(0.f, EmergeSeconds, ChaseSeconds);
	const float LastRise = bFinale ? FMath::SmoothStep(0.f, RearSeconds, SceneTime) : 0.f;  // поднимается напоследок
	const float BodyZ = FMath::Lerp(FMath::Lerp(DeepCm, SurfaceCm + Bob, Emerge) + RearCm * LastRise, DeepCm, Sink);
	const float Heading = ChaseYaw + 180 + LookAroundDegrees * FMath::Sin(2.f * PI * Time / LookAroundSeconds);
	Body->SetRelativeLocationAndRotation(FRotator(0, ChaseYaw, 0).Vector() * Distance + FVector(0, 0, BodyZ), FRotator(0, Heading, 0));
	if (Kraken)
	{
		Kraken->SetFade(FMath::SmoothStep(KrakenHiddenCm, KrakenShownCm, BodyZ));
	}

	// Чем ближе кракен, тем выше щупальца и тем чаще хлещут: одно, случайное, не то, что сейчас бьёт.
	const float Closeness = 1.f - FMath::SmoothStep(NearGap, FarGap, Gap);
	NextLash -= DeltaSeconds * (1.f + Closeness) * (bWork ? 1.f : 0.f);
	if (NextLash <= 0 && Tentacles.Num() > 0)
	{
		LastLash[Random.RandHelper(Tentacles.Num())] = ChaseSeconds;
		NextLash = Random.FRandRange(LashGapMin, LashGapMax);
	}

	const float LetGo = FMath::SmoothStep(0.f, LetGoSeconds, AfterSeconds);
	for (int32 Index = 0; Index < Tentacles.Num(); ++Index)
	{
		const FTentacleRest& Rest = Rests[Index];
		const float Phase = 2.f * PI * (Time / Rest.RiseSeconds + Index * 0.618f);
		const FVector Root = FRotator(0, Rest.Yaw, 0).Vector() * Rest.DistanceCm;

		// Покой: поднимается и опускается, покачивается к борту и от борта, дугой клонится к судну.
		FTentaclePose Pose;
		Pose.Base = Rest.BaseCm + Rest.RiseCm * (0.5f + 0.5f * FMath::Sin(Phase)) - FarLowerCm * (1.f - Closeness);
		Pose.Yaw = Rest.Yaw + 180;  // ось X узла смотрит на рубку
		Pose.Lean = RestLeanDegrees + SwayDegrees * FMath::Sin(Phase * 1.7f);  // плюс — к рубке
		Pose.Curl = RestCurlDegrees;
		Pose.Hook = RestHookDegrees;
		// Рывок: быстро к рубке, медленно назад.
		const float SinceLash = ChaseSeconds - LastLash[Index];
		Pose.Lean += SinceLash < LashUpSeconds ? LashDegrees * FMath::Sin(0.5f * PI * SinceLash / LashUpSeconds)
			: LashDegrees * (1.f - FMath::SmoothStep(LashUpSeconds, LashUpSeconds + LashDownSeconds, SinceLash));
		Pose.Lean = Index == GripTentacle ? FMath::Min(Pose.Lean, BowLeanDegrees) : Pose.Lean;  // у бака сильнее — прошло бы сквозь стену

		const int32 Striker = StrikerOf(StrikeKind);
		const bool bStrikerIndex = StrikeTime >= 0 && Index == Striker;
		const bool bStriker = bStrikerIndex && StrikeTime < StrikeEndSeconds && StrikeKind != EKrakenStrike::Grip;
		const bool bWinding = Windup > 0 && Index == StrikerOf(NextKind);
		const bool bHolding = Index == GripTentacle && (bGripped || (GripLetGo > 0 && GripLetGo < GripLetGoSeconds));
		// Из глубины: в начале погони — по очереди, после удара — то, что било; отпустившее бак — после того, как сползло.
		const float AfterHit = StrikeKind == EKrakenStrike::Grip ? GripLetGo - GripLetGoSeconds + StrikeEndSeconds : StrikeTime;
		const float Recover = bStrikerIndex && !bStriker && !bHolding ? FMath::SmoothStep(StrikeEndSeconds, StrikeEndSeconds + RecoverSeconds, AfterHit) : 1.f;
		const float Rise = FMath::SmoothStep(Index * TentacleEmergeDelay, Index * TentacleEmergeDelay + EmergeSeconds, ChaseSeconds) * Recover;
		Pose.Base = FMath::Lerp(DeepCm, Pose.Base, Rise);

		// Замах: поднимается выше обычного (из глубины тоже — его видно заранее), выпрямляется и отклоняется назад.
		FTentaclePose Rear = Pose;
		Rear.Base = Rest.BaseCm + Rest.RiseCm + WindupRiseCm;
		Rear.Lean = WindupBackDegrees;
		Rear.Curl = WindupCurlDegrees;
		if (bWinding)
		{
			Pose = Blend(Pose, Rear, FMath::SmoothStep(0.f, 1.f, Windup));
		}
		if (bStriker)
		{
			// Удар из замаха (без замаха — оттуда, где щупальце было): наклон к борту. Прижато StrikeHoldSeconds,
			// потом сползает в воду и снова поднимается на своём месте.
			const FTentaclePose From = bStrikeWound ? Rear : Pose;
			FTentaclePose Struck = From;
			Struck.Lean = HullHitDegrees;
			Struck.Base = HullBaseCm;
			Struck.Curl = RestCurlDegrees;
			FTentaclePose Down = Struck;
			Down.Base = DeepCm;
			Down.Lean = WindupBackDegrees * 0.5f;
			Down.Calm = 0;
			const float Slide = FMath::SmoothStep(StrikeHoldSeconds, StrikeEndSeconds, StrikeTime);
			Pose = StrikeTime < StrikeHitSeconds ? Blend(From, Struck, FMath::Pow(StrikeTime / StrikeHitSeconds, 2.f)) : Blend(Struck, Down, Slide);
		}
		if (bHolding)
		{
			// Хватка: конец на палубе бака; сжатие давит, ослабление приподнимает его; рывки сдвигают хватку к левому
			// фальшборту; вырвалось — щупальце сползает за борт.
			// Поза целится один раз, в начале хватки; сжатие и ослабление, рывки — поверх неё изгибом и наклоном.
			if (StrikeTime <= DeltaSeconds)
			{
				GripAim = AimTip(Bodies[Index], Root + FVector(0, 0, BowBaseCm), GripTarget, GripHookDegrees);
				GripPose = GripAim;
			}
			FTentaclePose Grip = GripAim;
			Grip.Curl += Director->IsGripSlack() ? -GripSlackCurl : GripSqueezeCurl;
			Grip.Lean -= GripSlipDegrees * GripSlip;
			GripPose = GripLetGo <= 0 ? Blend(GripPose, Grip, FMath::Min(DeltaSeconds * 6.f, 1.f)) : GripPose;
			FTentaclePose Off = GripPose;
			Off.Base = DeepCm;
			Off.Lean = WindupBackDegrees;
			Off.Calm = 0;
			const float Grab = StrikeTime < StrikeHitSeconds ? FMath::Pow(StrikeTime / StrikeHitSeconds, 2.f) : 1.f;
			Pose = Blend(Blend(bStrikeWound ? Rear : Pose, GripPose, Grab), Off, FMath::SmoothStep(0.f, GripLetGoSeconds, GripLetGo));
		}
		// Ночь пройдена — отпускают судно и сползают в воду.
		Pose.Base = FMath::Lerp(Pose.Base, DeepCm, LetGo);
		Tentacles[Index]->SetRelativeLocationAndRotation(Root + FVector(0, 0, Pose.Base), FRotator(-Pose.Lean, Pose.Yaw, 0));
		if (Bodies.IsValidIndex(Index) && Bodies[Index])
		{
			Bodies[Index]->Pose(Pose.Curl, Pose.Hook, Pose.Calm);
			Bodies[Index]->Writhe(DeltaSeconds);
		}
	}
}
