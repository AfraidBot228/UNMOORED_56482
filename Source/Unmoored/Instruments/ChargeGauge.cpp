#include "Instruments/ChargeGauge.h"

#include "Bridge/BridgeShapes.h"
#include "Data/GameData.h"
#include "Engine/World.h"
#include "Instruments/InstrumentParts.h"
#include "Power/PowerSystem.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Подложка PadCharge: X от 1 до 49, Y от -79 до -69. Колба лежит вдоль панели, её ось — над подложкой.
	const double TubeY = -74;
	const double TubeZ = 3.6;
	const double TubeBottom = 6.6;   // видимое стекло — между гайками держателей
	const double TubeTop = 42.4;
	const double GlassRadius = 1.7;
	const double LiquidRadius = 1.45;
	const int32 TubeSides = 24;

	// Держатели — латунные коробки на концах трубки, на каждом гайка и кран с бакелитовой ручкой справа: слева колба
	// у угла стола стоит вплотную к соседнему столу, и кран упирался бы в его прибор (монитор «Эфира», ключ «Курса»).
	const FVector2D HolderSize(5, 6.6);
	const double HolderHeight = 5.6;
	const double HolderBottomX = 2.9;
	const double HolderTopX = 46.1;
	const double PadTop = 0.5;
	const double NutRadius = 2.3;
	const double NutLength = 1.2;
	const double ValveLength = 2.2;

	// Защитные прутки по бокам трубки и шкала справа от неё: риска на каждые 10 %, длинные — на 0, 50 и 100 %.
	const double RodY = 2.5;
	const double RodZ = 4.6;
	const double RodRadius = 0.28;
	const double ScaleY = -69.3;
	const double TickShort = 1.2;
	const double TickLong = 2.0;
	const int32 TickCount = 11;

	// Колба наклонена вдоль панели: ось детали (Z) поворачиваем вдоль X панели — вверх или вниз.
	const FRotator AlongUp(-90, 0, 0);
	const FRotator AlongDown(90, 0, 0);
	const FRotator TowardRight(0, 0, -90);  // ось детали — к +Y, вправо

	// Жидкость светится сама (M_Shape: ярче 0,7 — свечение). Низкий заряд — красная, свет дышит раз в BreathSeconds.
	const FLinearColor LiquidFull(0.20f, 0.95f, 0.70f);
	const FLinearColor LiquidLow(0.95f, 0.24f, 0.06f);
	const float BreathSeconds = 2.2f;
	const float BreathFloor = 0.6f;
	const float MeniscusWhite = 0.35f;  // поверхность жидкости светлее столба: так виден мениск
	const FFinish GlassFinish{ FLinearColor(0.025f, 0.03f, 0.032f), 0.08f };
	const FLinearColor LowMark(0.60f, 0.05f, 0.03f);

	// Лампы расхода (задача 43): три в ряд спереди на нижнем держателе, слева направо синяя, жёлтая, красная. Сколько
	// горит, решает CountDrainLamps по расходу сверх выработки (DrainLamps в balance.json). Погасшая линза — тёмное стекло
	// своего цвета: видно, какая где. Лампа загорается и гаснет за LampFadeSeconds — без вспышки (12+).
	const double LampRadius = 0.85;
	const double LampPitch = 2.05;
	// Цвета насыщенные и чуть тусклее полного свечения M_Shape: ярче — ночной цвет кадра пересвечивает их в белое
	// (жёлтая выходила кремовой, красная — лососёвой).
	const FLinearColor LampColors[] = { FLinearColor(0.03f, 0.25f, 0.9f), FLinearColor(0.8f, 0.5f, 0.0f), FLinearColor(0.9f, 0.04f, 0.02f) };
	const float LampDark = 0.1f;
	const float LampFadeSeconds = 0.3f;
	const float DrainSmoothing = 2.f;   // расход сглажен за полсекунды: лампы не дрожат от рывков ручки лебёдки
	const float LampOffShare = 0.8f;    // горящая лампа гаснет, только когда расход ушёл ниже этой доли её порога
}

int32 CountDrainLamps(float Drain, int32 Lit, const TArray<float>& From)
{
	int32 Count = 0;
	for (int32 Index = 0; Index < From.Num(); ++Index)
	{
		if (Drain >= From[Index] * (Index < Lit ? LampOffShare : 1.f))
		{
			Count = Index + 1;
		}
	}
	return Count;
}

AChargeGauge::AChargeGauge()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AChargeGauge::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();
	Power = GetWorld()->GetSubsystem<UPowerSystem>();

	// Держатели, гайки и краны.
	FPartMesh Holders;
	for (const double X : { HolderBottomX, HolderTopX })
	{
		Holders.Add(PartShapes::Plate(HolderSize, HolderHeight, 0.8, 0.4), FTransform(FVector(X, TubeY, PadTop)));
		Holders.Add(PartShapes::Disc(0.6, ValveLength, 0.1), FTransform(TowardRight, FVector(X, TubeY + HolderSize.Y / 2, TubeZ)));
	}
	Holders.Add(PartShapes::Disc(NutRadius, NutLength, 0.3, 0, 6), FTransform(AlongUp, FVector(HolderBottomX + HolderSize.X / 2, TubeY, TubeZ)));
	Holders.Add(PartShapes::Disc(NutRadius, NutLength, 0.3, 0, 6), FTransform(AlongDown, FVector(HolderTopX - HolderSize.X / 2, TubeY, TubeZ)));
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Holders, Finishes::Brass);
	FPartMesh Knobs;
	for (const double X : { HolderBottomX, HolderTopX })
	{
		Knobs.Add(PartShapes::Ball(0.9), FTransform(TowardRight, FVector(X, TubeY + HolderSize.Y / 2 + ValveLength, TubeZ)));
	}
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Knobs, Finishes::Bakelite);

	// Прутки.
	FPartMesh Rods;
	for (const double Side : { -1.0, 1.0 })
	{
		Rods.Add(PartShapes::Disc(RodRadius, TubeTop - TubeBottom, 0, 0, 12), FTransform(AlongUp, FVector(TubeBottom, TubeY + Side * RodY, RodZ)));
	}
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Rods, Finishes::Chrome);

	// Шкала и красная риска порога низкого заряда.
	FPartMesh Ticks;
	for (int32 Tick = 0; Tick < TickCount; ++Tick)
	{
		const double Length = Tick % 5 == 0 ? TickLong : TickShort;
		const double X = TubeBottom + (TubeTop - TubeBottom) * Tick / (TickCount - 1);
		Ticks.Add(PartShapes::Plate(FVector2D(0.25, Length), 0.15, 0.05, 0.02), FTransform(FVector(X, ScaleY - Length / 2, PadTop)));
	}
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Ticks, Finishes::Ivory);
	const double LowX = TubeBottom + (TubeTop - TubeBottom) * FMath::Clamp(GetBalance().LowChargeWarning / GetBalance().ChargeMax, 0.f, 1.f);
	FPartMesh Mark;
	Mark.Add(PartShapes::Plate(FVector2D(0.45, TickLong + 0.6), 0.2, 0.08, 0.03), FTransform(FVector(LowX, ScaleY - TickLong / 2, PadTop)));
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Mark, FFinish{ LowMark, 0.5f });

	// Жидкость, стекло над ней и мениск: их длину и место каждый кадр задаёт Tick.
	FPartMesh Column;
	Column.Add(PartShapes::Disc(LiquidRadius, 1, 0, 0, TubeSides));
	Liquid = AddPartMesh(this, RootComponent, FVector(TubeBottom, TubeY, TubeZ), Column, FFinish{ LiquidFull, 0.2f });
	Liquid->SetRelativeRotation(AlongUp);
	FPartMesh Tube;
	Tube.Add(PartShapes::Disc(GlassRadius, 1, 0, 0, TubeSides));
	Glass = AddPartMesh(this, RootComponent, FVector(TubeBottom, TubeY, TubeZ), Tube, GlassFinish);
	Glass->SetRelativeRotation(AlongUp);
	FPartShape Dish;  // поверхность жидкости вогнута: у стекла она поднимается
	Dish.Profile = { { LiquidRadius, 0 }, { LiquidRadius, 0.35 }, { 0.8, 0.12 }, { 0, 0.04 } };
	Dish.Sides = TubeSides;
	FPartMesh Surface;
	Surface.Add(Dish);
	Meniscus = AddPartMesh(this, RootComponent, FVector(TubeBottom, TubeY, TubeZ), Surface, FFinish{ LiquidFull, 0.1f });
	Meniscus->SetRelativeRotation(AlongUp);
	FPartMesh Line;
	Line.Add(PartShapes::Ring(GlassRadius - 0.05, GlassRadius + 0.08, 0.3, 0));
	MeniscusLine = AddPartMesh(this, RootComponent, FVector(TubeBottom, TubeY, TubeZ), Line, FFinish{ LiquidFull, 0.1f });
	MeniscusLine->SetRelativeRotation(AlongUp);

	// Лампы расхода — на лицевой грани нижнего держателя.
	for (int32 Index = 0; Index < int32(UE_ARRAY_COUNT(LampColors)); ++Index)
	{
		DrainLamps.Add(AddLamp(this, RootComponent, FVector2D(HolderBottomX, TubeY + (Index - 1) * LampPitch), LampRadius, HolderHeight));
		LampGlow.Add(0);
	}
}

void AChargeGauge::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Уровень — доля от полного заряда.
	const float Share = FMath::Clamp(Ship->GetCharge() / GetBalance().ChargeMax, 0.f, 1.f);
	const double Level = TubeBottom + (TubeTop - TubeBottom) * Share;
	Liquid->SetVisibility(Share > 0);
	Liquid->SetRelativeScale3D(FVector(1, 1, FMath::Max(Level - TubeBottom, 0.01)));

	// Стекло над жидкостью начинается там, где она кончается.
	Glass->SetVisibility(Level < TubeTop);
	Glass->SetRelativeLocation(FVector(Level, TubeY, TubeZ));
	Glass->SetRelativeScale3D(FVector(1, 1, FMath::Max(TubeTop - Level, 0.01)));
	Meniscus->SetVisibility(Share > 0);
	Meniscus->SetRelativeLocation(FVector(Level - 0.04, TubeY, TubeZ));
	MeniscusLine->SetVisibility(Share > 0 && Share < 1);
	MeniscusLine->SetRelativeLocation(FVector(Level - 0.15, TubeY, TubeZ));

	// Заряд выставляется в начале вахты, а после неё остаётся каким был: предупреждение — только пока вахта идёт.
	const bool bLow = Director->GetPhase() != EWatchPhase::Summary && Ship->GetCharge() < GetBalance().LowChargeWarning;
	const float Breath = BreathFloor + (1.f - BreathFloor) * (0.5f + 0.5f * FMath::Cos(2.f * PI * GetWorld()->GetTimeSeconds() / BreathSeconds));
	const FLinearColor Color = bLow ? LiquidLow * Breath : LiquidFull;
	SetBasicShapeColor(Liquid, Color);
	SetBasicShapeColor(Meniscus, FMath::Lerp(Color, FLinearColor::White, MeniscusWhite));
	SetBasicShapeColor(MeniscusLine, FMath::Lerp(Color, FLinearColor::White, MeniscusWhite));

	// Лампы расхода: заряд падает — горят по расходу, растёт или полон — тёмные; после вахты заряд не нужен — тоже.
	ShownDrain = FMath::FInterpTo(ShownDrain, Director->GetPhase() != EWatchPhase::Summary ? -Power->GetChargeRate() : 0.f, DeltaSeconds, DrainSmoothing);
	LampsLit = CountDrainLamps(ShownDrain, LampsLit, GetBalance().DrainLamps);
	for (int32 Index = 0; Index < DrainLamps.Num(); ++Index)
	{
		LampGlow[Index] = FMath::FInterpConstantTo(LampGlow[Index], Index < LampsLit ? 1.f : 0.f, DeltaSeconds, 1.f / LampFadeSeconds);
		SetBasicShapeColor(DrainLamps[Index], LampColors[Index] * FMath::Lerp(LampDark, 1.f, LampGlow[Index]));
	}
}
