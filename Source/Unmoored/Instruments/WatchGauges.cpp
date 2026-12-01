#include "Instruments/WatchGauges.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Data/GameData.h"
#include "Engine/World.h"
#include "Instruments/InstrumentParts.h"
#include "Monster/MonsterSystem.h"
#include "ProceduralMeshComponent.h"
#include "Watch/WatchDirector.h"
#include "UI/InterfaceStyle.h"

namespace
{
	// Шкала шума на верхнем держателе колбы заряда (ChargeGauge.cpp: держатель до X 48,6 и высотой до Z 6,1).
	// Стрелка ходит от -120° до +120° по часовой стрелке; последняя четверть шкалы — красная.
	const FVector DialCenter(49, -74, 6.1);
	const double CaseRadius = 4.6;
	const double CaseHeight = 1.2;
	const double FaceRadius = 3.9;
	const double FaceHeight = 0.15;
	const double DialTop = CaseHeight + FaceHeight;
	const double SweepDegrees = 240;
	const int32 TickCount = 9;
	const double TickRadius = 3.0;
	const double NeedleLength = 3.2;
	const float NeedleSpeed = 6.f;      // стрелка догоняет шум за доли секунды, без рывков
	const FVector NoiseLabelCenter(-1.6, 0, DialTop + 0.05);
	const FVector2D NoiseLabelSize(1.1, 4.5);
	const float NoiseFontPixels = 20.f;  // тушью по циферблату, капителью; точки текстуры (24 на сантиметр)
	const int32 NoiseTracking = 120;

	const FLinearColor FaceLit(0.95f, 0.70f, 0.30f);  // ночью циферблат светится сам (M_Shape)
	const FLinearColor FaceDark(0.10f, 0.09f, 0.07f);
	const FLinearColor DangerRed(0.60f, 0.05f, 0.03f);
	const FLinearColor Ink(0.015f, 0.012f, 0.010f);
}

ANoiseGauge::ANoiseGauge()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ANoiseGauge::BeginPlay()
{
	Super::BeginPlay();
	Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();

	// Латунный корпус, циферблат, риски (последняя четверть — красные), подпись и стрелка с колпачком на оси.
	AddPart(this, RootComponent, DialCenter, PartShapes::Disc(CaseRadius, CaseHeight, 0.3, 0.05), Finishes::Brass);
	Face = AddPart(this, RootComponent, DialCenter + FVector(0, 0, CaseHeight), PartShapes::Disc(FaceRadius, FaceHeight, 0.05), FFinish{ FaceDark, 0.5f });
	FPartMesh Ticks;
	FPartMesh Danger;
	for (int32 Tick = 0; Tick < TickCount; ++Tick)
	{
		const double Share = double(Tick) / (TickCount - 1);
		const double Angle = -SweepDegrees / 2 + SweepDegrees * Share;
		const FRotator Turn(0, Angle, 0);
		(Share >= 0.75 ? Danger : Ticks).Add(PartShapes::Plate(FVector2D(0.7, 0.22), 0.08, 0.05, 0.02), FTransform(Turn, Turn.RotateVector(FVector(TickRadius, 0, DialTop))));
	}
	AddPartMesh(this, RootComponent, DialCenter, Ticks, FFinish{ Ink, 0.6f });
	AddPartMesh(this, RootComponent, DialCenter, Danger, FFinish{ DangerRed, 0.6f });
	AddText(DialCenter + NoiseLabelCenter, NoiseLabelSize, GetFont(EFont::CapsBold, NoiseFontPixels, NoiseTracking), Ink)->SetText(GetLabels().Noise);

	Needle = NewObject<USceneComponent>(this);
	Needle->SetupAttachment(RootComponent);
	Needle->SetRelativeLocation(DialCenter + FVector(0, 0, DialTop + 0.05));
	Needle->RegisterComponent();
	AddPart(this, Needle, FVector(NeedleLength / 2 - 0.4, 0, 0), PartShapes::Plate(FVector2D(NeedleLength, 0.28), 0.1, 0.12, 0.03), FFinish{ Ink, 0.4f });
	AddPart(this, Needle, FVector::ZeroVector, PartShapes::Disc(0.5, 0.3, 0.1, 0.1, 16), Finishes::Chrome);
}

void ANoiseGauge::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Днём монстра нет: циферблат тёмный, стрелка на нуле. Ночью циферблат подсвечен и стрелка идёт за шумом.
	const bool bNight = Director->GetPhase() != EWatchPhase::Summary && Director->IsNight();
	NeedleShare = FMath::FInterpTo(NeedleShare, bNight ? float(Monster->GetNoise()) : 0.f, DeltaSeconds, NeedleSpeed);
	Needle->SetRelativeRotation(FRotator(0, -SweepDegrees / 2 + SweepDegrees * NeedleShare, 0));
	SetBasicShapeColor(Face, bNight ? FaceLit : FaceDark);
}
