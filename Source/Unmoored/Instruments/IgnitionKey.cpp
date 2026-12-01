#include "Instruments/IgnitionKey.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Instruments/InstrumentParts.h"
#include "Misc/App.h"
#include "Power/PowerSystem.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "UI/InterfaceStyle.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Подложка PadIgnition на посту «Курс» (центр 15, 66; 26 × 26 см): сверху латунная пластинка с названием, под ней
	// большая плита с замком, справа лампа.
	const double PadTop = 0.5;
	const FVector LabelCenter(25.3, 66, PadTop);
	const double LabelRoomCm = 24;
	const FVector2D KeyCenter(12.5, 63.5);
	const FVector2D PlateSize(19, 19);
	const double PlateHeight = 0.7;
	const double ScrewInset = 1.8;  // винты плиты — на столько от углов

	// Замок: хромированный ободок, чёрная лицевая шайба с отметками «0» и «I», цилиндр.
	const double BezelInner = 4.6;
	const double BezelOuter = 6.2;
	const double FaceHeight = 0.35;
	const double CylinderRadius = 2.5;
	const double CylinderHeight = 1.0;
	const double MarkRadius = 7.6;   // отметки положений — по кругу вокруг ободка
	const FVector2D MarkSize(2.6, 2.6);
	const float MarkFontPixels = 48.f;  // отметки — гравировка с белой заливкой на тёмной плите; точки текстуры (24 на сантиметр)

	// Ключ: латунный воротник и шейка, над ними большая плоская головка с отверстием под кольцо. Ноль — ось замка на
	// цилиндре; Z — к игроку.
	const double CollarRadius = 1.7;
	const double CollarHeight = 0.5;
	const double NeckRadius = 0.7;
	const double NeckTop = 2.0;
	const FVector2D BowSize(4.4, 5.2);  // ширина головки и её высота над шейкой
	const double BowThickness = 0.7;
	const double HoleRadius = 0.65;
	const double HoleFromTop = 1.2;     // середина отверстия — на столько ниже верха головки
	const double PushCm = 0.25;         // ключ, который держат, утоплен в замок

	// Ход ключа по часовой стрелке: 0 — стоп, RunDegrees — «I», StartDegrees — пуск (за «I», против пружины).
	const double RunDegrees = 75;
	const double StartDegrees = 102;
	const double DragDegreesPerScreen = 300;  // протяжка на четверть ширины экрана поворачивает ключ до упора
	// Повернул мышью дальше этого — куда повернул, туда ключ и дойдёт сам: вправо — пуск, влево — стоп. Меньше — это
	// щелчок, и он перещёлкивает ключ. Прежде пуск ждал половины хода (1/8 ширины экрана), и короткий поворот вправо
	// молча возвращал ключ в «0» — шаг обучения с ключом не проходился (задача 14).
	const double TurnStartDegrees = 8;

	// Ключ ходит пружиной по настоящему времени: доворачивает к положению с лёгкой отдачей, у упоров отскакивает.
	const double SpringHz = 3.2;
	const double SpringDamping = 0.55;      // доля критического затухания: меньше единицы — с отдачей
	const double StopBounce = 0.35;         // у упора скорость отражается с этой долей
	const double StepSeconds = 1.0 / 240;   // пружину считают мелкими шагами: так она устойчива при любой частоте кадров
	const float CrankSeconds = 0.7f;        // столько ключ держат в пуске, пока крутит стартер (StarterSeconds в CabinSynth.cpp)
	const double CrankShakeDegrees = 1.2;   // ключ дрожит, пока крутит стартер
	const double CrankShakeHz = 17;

	// Искры из замка, когда ключ встаёт в пуск: короткие, мелкие, светятся сами (яркий цвет M_Shape), гаснут на лету.
	const int32 SparkCount = 14;
	const FLinearColor SparkHot(1.f, 0.9f, 0.55f);
	const FLinearColor SparkCool(0.6f, 0.22f, 0.04f);  // к концу жизни искра краснеет и тускнеет: ярче 0,7 M_Shape светится, темнее — нет
	const FVector2D SparkLifeSeconds(0.14, 0.3);
	const FVector2D SparkSizeCm(0.22, 0.38);
	const FVector2D SparkOutCmPerSecond(35, 85);       // от замка в стороны, по панели
	const FVector2D SparkUpCmPerSecond(20, 60);        // к игроку
	const double SparkGravityCmPerSecond2 = 980;

	// Лампа справа от плиты: как у тумблеров питания.
	const FVector2D LampCenter(12.5, 76.3);
	const double LampRadius = 1.5;
	const FLinearColor LampOn(0.10f, 0.95f, 0.20f);
	const FLinearColor LampOff(0.95f, 0.08f, 0.05f);
	const FLinearColor LampGrip(0.95f, 0.55f, 0.05f);  // кракен держит судно, хватка ослаблена: заводи
	const float LampLockedShare = 0.25f;                 // завёл не вовремя: лампа тусклая, пока ключ не отвечает
	const float BlinkPeriodSeconds = 0.8f;
	const float BlinkDimShare = 0.1f;
}

AIgnitionKey::AIgnitionKey()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AIgnitionKey::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Power = GetWorld()->GetSubsystem<UPowerSystem>();

	AddPlate(LabelCenter, EPlate::Regular, LabelRoomCm)->SetText(GetLabels().SwitchEngine);
	AddHitBox(this, RootComponent, TEXT("Cube"), FVector(KeyCenter, 0.8), FVector(PlateSize, 0.6));
	PressPart = AddHitBox(this, RootComponent, TEXT("Cube"), FVector(KeyCenter, 5), FVector(8, 8, 8));

	// Плита с четырьмя латунными винтами, на ней ободок, лицевая шайба и цилиндр замка.
	AddPart(this, RootComponent, FVector(KeyCenter, PadTop), PartShapes::Plate(PlateSize, PlateHeight, 1.5, 0.35), Finishes::Paint);
	const double PlateTop = PadTop + PlateHeight;
	FPartMesh Screws;
	for (const double X : { -1.0, 1.0 })
	{
		for (const double Y : { -1.0, 1.0 })
		{
			Screws.Add(PartShapes::Disc(0.55, 0.2, 0.08, 0.1, 16), FTransform(FVector(X * (PlateSize.X / 2 - ScrewInset), Y * (PlateSize.Y / 2 - ScrewInset), 0)));
		}
	}
	AddPartMesh(this, RootComponent, FVector(KeyCenter, PlateTop), Screws, Finishes::Brass);
	AddPart(this, RootComponent, FVector(KeyCenter, PlateTop), PartShapes::Ring(BezelInner, BezelOuter, 0.55, 0.2), Finishes::Chrome);
	AddPart(this, RootComponent, FVector(KeyCenter, PlateTop), PartShapes::Disc(BezelInner, FaceHeight, 0.05), Finishes::Black);
	AddPart(this, RootComponent, FVector(KeyCenter, PlateTop + FaceHeight), PartShapes::Disc(CylinderRadius, CylinderHeight, 0.2), Finishes::Chrome);

	// Отметки положений: «0» — ключ вверх, «I» — повёрнут по часовой стрелке. Символы, переводить нечего.
	const TPair<double, const TCHAR*> Marks[] = { { 0., TEXT("0") }, { RunDegrees, TEXT("I") } };
	for (const TPair<double, const TCHAR*>& Mark : Marks)
	{
		const double Radians = FMath::DegreesToRadians(Mark.Key);
		const FVector2D Place = KeyCenter + MarkRadius * FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
		UPanelText::Add(this, RootComponent, FVector(Place, PlateTop + 0.05), MarkSize, GetFont(EFont::CapsBold, MarkFontPixels), Chart::Bone)->SetText(Mark.Value);
	}

	// Ключ на оси: воротник и шейка — тела вращения, головка — плоская накладка, поставленная ребром (крен 90° кладёт её
	// толщину вдоль Y панели, высоту — к игроку). Отверстие под кольцо — чёрные кружки на обеих сторонах головки.
	Pivot = NewObject<USceneComponent>(this);
	Pivot->SetupAttachment(RootComponent);
	Pivot->SetRelativeLocation(FVector(KeyCenter, PlateTop + FaceHeight + CylinderHeight));
	Pivot->RegisterComponent();
	FPartMesh Key;
	Key.Add(PartShapes::Disc(CollarRadius, CollarHeight, 0.15));
	Key.Add(PartShapes::Disc(NeckRadius, NeckTop, 0.08), FTransform(FVector(0, 0, CollarHeight - 0.1)));
	const double BowCenterZ = NeckTop + BowSize.Y / 2;
	Key.Add(PartShapes::Plate(BowSize, BowThickness, 1.8, 0.2), FTransform(FRotator(0, 0, 90), FVector(0, BowThickness / 2, BowCenterZ)));
	AddPartMesh(this, Pivot, FVector::ZeroVector, Key, Finishes::Brass);
	FPartMesh Hole;
	for (const double Side : { -1.0, 1.0 })
	{
		Hole.Add(PartShapes::Disc(HoleRadius, 0.04, 0.), FTransform(FRotator(0, 0, -90 * Side), FVector(0, Side * BowThickness / 2, NeckTop + BowSize.Y - HoleFromTop)));
	}
	AddPartMesh(this, Pivot, FVector::ZeroVector, Hole, Finishes::Black);

	Lamp = AddLamp(this, RootComponent, LampCenter, LampRadius);
	bWasRunning = Ship->IsWorking(EConsumer::Engine);
	Angle = Ship->IsPowered(EConsumer::Engine) ? RunDegrees : 0;
	GripFailsSeen = GetWorld()->GetSubsystem<UWatchDirector>()->GetGripFails();

	for (int32 Index = 0; Index < SparkCount; ++Index)
	{
		UStaticMeshComponent* Shape = AddShape(TEXT("Cube"), FVector(KeyCenter, PlateTop), FVector(0.3), SparkHot);
		Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Shape->SetCastShadow(false);
		Shape->SetVisibility(false);
		SparkShapes.Add(Shape);
	}
	Sparks.SetNum(SparkCount);
}

void AIgnitionKey::Pressed()
{
	bDragging = true;
	PressAngle = Angle;
	DragAngle = Angle;
	DragTurn = 0;
}

void AIgnitionKey::Dragged(const FVector2D& Delta)
{
	// Вправо — по часовой стрелке, к пуску; ключ упирается в оба крайних положения.
	DragTurn += Delta.X * DragDegreesPerScreen;
	DragAngle = FMath::Clamp(PressAngle + DragTurn, 0., RunDegrees);
}

void AIgnitionKey::Released()
{
	bDragging = false;
	const bool bOn = Ship->IsPowered(EConsumer::Engine);
	const bool bWant = FMath::Abs(DragTurn) < TurnStartDegrees ? !bOn : DragTurn > 0;
	if (bWant != bOn)
	{
		Power->SetPowered(EConsumer::Engine, bWant);  // выбитый щиток не даст завести: ключ вернётся в «0»
	}
}

void AIgnitionKey::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();

	// Двигатель завёлся (заведён ключом и цел) — ключ уходит в пуск и держится там, пока крутит стартер; искры — когда
	// он туда встанет. Стартер провернул вхолостую (кракен сжимал хватку) — ключ так же ходил в пуск, но без искр.
	const bool bRunning = Ship->IsWorking(EConsumer::Engine);
	if (bRunning && !bWasRunning)
	{
		CrankLeft = CrankSeconds;
		bSparkPending = true;
	}
	bWasRunning = bRunning;
	if (Director->GetGripFails() > GripFailsSeen)
	{
		CrankLeft = CrankSeconds;
	}
	GripFailsSeen = Director->GetGripFails();

	const float RealSeconds = FApp::GetDeltaTime();  // ключ ходит в настоящем времени: -Speed и -AutoStop его не трогают
	TurnKey(RealSeconds);
	MoveSparks(RealSeconds);

	// Лампа: как у тумблеров питания — при низком заряде мигает, только пока идёт вахта.
	// Кракен держит судно — лампа ведёт рывок: янтарная, пока хватка ослаблена, красная, пока сжата.
	const bool bOn = Ship->IsPowered(EConsumer::Engine);
	const bool bWatchRuns = Director->GetPhase() != EWatchPhase::Summary;
	const bool bLowCharge = bWatchRuns && Ship->GetCharge() < GetBalance().LowChargeWarning;
	const bool bBlinkDim = bLowCharge && FMath::Fmod(GetWorld()->GetTimeSeconds(), BlinkPeriodSeconds) >= BlinkPeriodSeconds / 2;
	const FLinearColor Color = bOn ? LampOn : (Director->IsGripSlack() && !Director->IsStarterLocked() ? LampGrip : LampOff);
	SetBasicShapeColor(Lamp, Color * (bBlinkDim ? BlinkDimShare : 1.f) * (Director->IsStarterLocked() ? LampLockedShare : 1.f));
}

void AIgnitionKey::TurnKey(float RealSeconds)
{
	// Щиток может заглушить двигатель сам, поэтому ключ каждый кадр идёт к положению по состоянию, а не помнит поворот.
	CrankLeft = FMath::Max(CrankLeft - RealSeconds, 0.f);
	const double Target = CrankLeft > 0 ? StartDegrees : (Ship->IsPowered(EConsumer::Engine) ? RunDegrees : 0.);
	if (bDragging)
	{
		Angle = DragAngle;  // ключ в руке идёт за мышью
		Spin = 0;
	}
	else
	{
		const double Omega = 2 * PI * SpringHz;
		for (double Left = FMath::Min(double(RealSeconds), 0.1); Left > 0; Left -= StepSeconds)
		{
			const double Step = FMath::Min(Left, StepSeconds);
			Spin += (Omega * Omega * (Target - Angle) - 2 * SpringDamping * Omega * Spin) * Step;
			Angle += Spin * Step;
			if (Angle < 0 || Angle > StartDegrees)
			{
				Angle = FMath::Clamp(Angle, 0., StartDegrees);
				Spin = -Spin * StopBounce;  // упор: ключ отскакивает
			}
		}
	}
	if (bSparkPending && Angle >= StartDegrees - 1)
	{
		bSparkPending = false;
		ThrowSparks();
	}

	// В пуске ключ дрожит вместе со стартером; тот, который держат, утоплен в замок.
	const double Shake = CrankLeft > 0 ? CrankShakeDegrees * FMath::Sin(2 * PI * CrankShakeHz * GetWorld()->GetRealTimeSeconds()) * CrankLeft / CrankSeconds : 0.;
	Pivot->SetRelativeRotation(FRotator(0, Angle + Shake, 0));  // рыскание поворачивает X к Y: для игрока — по часовой стрелке
	const FVector Base(KeyCenter, PadTop + PlateHeight + FaceHeight + CylinderHeight);
	Pivot->SetRelativeLocation(Base - FVector(0, 0, bDragging ? PushCm : 0.));
}

void AIgnitionKey::ThrowSparks()
{
	// Искры летят из щели замка у края цилиндра: в стороны по панели и к игроку.
	const double LockZ = PadTop + PlateHeight + FaceHeight + CylinderHeight * 0.7;
	for (FSpark& Spark : Sparks)
	{
		const double Around = FMath::FRandRange(0., 2 * PI);
		const FVector Out(FMath::Cos(Around), FMath::Sin(Around), 0);
		Spark.Place = FVector(KeyCenter, LockZ) + Out * CylinderRadius;
		Spark.Velocity = Out * FMath::FRandRange(SparkOutCmPerSecond.X, SparkOutCmPerSecond.Y) + FVector(0, 0, FMath::FRandRange(SparkUpCmPerSecond.X, SparkUpCmPerSecond.Y));
		Spark.Age = 0;
		Spark.Life = FMath::FRandRange(SparkLifeSeconds.X, SparkLifeSeconds.Y);
		Spark.Size = FMath::FRandRange(SparkSizeCm.X, SparkSizeCm.Y);
	}
}

void AIgnitionKey::MoveSparks(float RealSeconds)
{
	// Тяжесть тянет вниз по миру: в осях наклонной панели это и вниз по ней, и от игрока.
	const FVector Gravity = RootComponent->GetComponentTransform().InverseTransformVectorNoScale(FVector(0, 0, -SparkGravityCmPerSecond2));
	for (int32 Index = 0; Index < Sparks.Num(); ++Index)
	{
		FSpark& Spark = Sparks[Index];
		UStaticMeshComponent* Shape = SparkShapes[Index];
		const bool bAlive = Spark.Life > 0 && Spark.Age < Spark.Life;
		if (Shape->GetVisibleFlag() != bAlive)
		{
			Shape->SetVisibility(bAlive);  // только по перемене: иначе движок каждый кадр перерисовывал бы её состояние
		}
		if (!bAlive)
		{
			Spark.Life = 0;
			continue;
		}
		Spark.Age += RealSeconds;
		Spark.Velocity += Gravity * RealSeconds;
		Spark.Place += Spark.Velocity * RealSeconds;
		const float Share = FMath::Clamp(Spark.Age / Spark.Life, 0.f, 1.f);
		PlaceBasicShape(Shape, Spark.Place, FVector(Spark.Size * (1 - Share)));
		SetBasicShapeColor(Shape, FMath::Lerp(SparkHot, SparkCool, Share));
	}
}

EPressable AIgnitionKey::GetPressable() const
{
	// Щиток выбило по нулю заряда: двигатель не заведётся, пока генератор не накопит заряд. Заводил, пока кракен
	// сжимал хватку, — ключ не отвечает GripLockSeconds.
	const bool bLocked = GetWorld()->GetSubsystem<UWatchDirector>()->IsStarterLocked();
	return ((!Ship->IsPowered(EConsumer::Engine) && Power->IsBreakerTripped()) || bLocked) ? EPressable::Locked : EPressable::Press;
}
