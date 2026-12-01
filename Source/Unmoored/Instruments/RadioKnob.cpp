#include "Instruments/RadioKnob.h"

#include "Bridge/PanelText.h"
#include "Data/GameData.h"
#include "Engine/World.h"
#include "Instruments/InstrumentParts.h"

namespace
{
	// Середины ручек — на подложке PadRadioRow, каждая под своим экраном (Instruments/RadioScreens); между ними монитор приёма.
	const FVector KnobCenters[RadioKnobCount] = { FVector(10.5, -42, 0.5), FVector(10.5, 0, 0.5) };

	// Подпись — малая латунная пластинка под ручкой, в просвете между крайними делениями.
	const FVector LabelOffset(-7.15, 0, 0);
	const double LabelRoomCm = 11;

	// От края до края шкалы ручка делает три четверти оборота.
	const float FullTurnDegrees = 270.f;

	// Бакелитовая ручка: широкая юбка с меткой и рифлёный хват, верх чуть выпуклый. Точки контура — радиус и высота, см.
	const TArray<FPartPoint> KnobProfile = {
		{ 0, 0 }, { 5.9, 0 }, { 5.9, 0.45 }, { 5.5, 0.9 }, { 4.3, 0.9 },
		{ 4.15, 0.9, true }, { 3.85, 3.3 }, { 3.55, 3.7 }, { 2.6, 3.95 }, { 0, 4.05 } };
	const int32 KnobSides = 40;     // рёбер рифления
	const double KnurlDepth = 0.22;

	// Деления шкалы вокруг ручки — на той же дуге, что проходит метка: края, середина и восемь между ними.
	const int32 TickCount = 11;
	const double TickInner = 6.4;
	const double TickShort = 0.9;
	const double TickLong = 1.5;
}

ARadioKnob::ARadioKnob()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARadioKnob::BeginPlay()
{
	Super::BeginPlay();
	Radio = GetWorld()->GetSubsystem<URadioSystem>();

	Pivot = NewObject<USceneComponent>(this);
	Pivot->SetupAttachment(RootComponent);
	const FVector Center = KnobCenters[int32(Knob)];
	Pivot->SetRelativeLocation(Center);
	Pivot->RegisterComponent();

	// Щелчок ловит невидимый прежний цилиндр ручки.
	AddHitBox(this, Pivot, TEXT("Cylinder"), FVector(0, 0, 1.5), FVector(12, 12, 3));

	FPartShape Shape;
	Shape.Profile = KnobProfile;
	Shape.Sides = KnobSides;
	Shape.KnurlDepth = KnurlDepth;
	AddPart(this, Pivot, FVector::ZeroVector, Shape, Finishes::Bakelite);

	// Метка: линия на юбке и линия на верху ручки.
	FPartMesh Mark;
	Mark.Add(PartShapes::Plate(FVector2D(1.2, 0.3), 0.08, 0.1, 0.03), FTransform(FVector(4.9, 0, 0.9)));
	Mark.Add(PartShapes::Plate(FVector2D(1.8, 0.28), 0.1, 0.1, 0.03), FTransform(FVector(1.7, 0, 3.92)));
	AddPartMesh(this, Pivot, FVector::ZeroVector, Mark, Finishes::Ivory);

	// Деления неподвижны: на панели вокруг ручки.
	FPartMesh Ticks;
	for (int32 Index = 0; Index < TickCount; ++Index)
	{
		const double Length = (Index % 5 == 0) ? TickLong : TickShort;
		const FRotator Turn(0, (double(Index) / (TickCount - 1) - 0.5) * FullTurnDegrees, 0);
		Ticks.Add(PartShapes::Plate(FVector2D(Length, 0.25), 0.1, 0.1, 0.03), FTransform(Turn, Turn.RotateVector(FVector(TickInner + Length / 2, 0, 0))));
	}
	AddPartMesh(this, RootComponent, Center, Ticks, Finishes::Ivory);
	const FLabelData& Labels = GetLabels();
	AddPlate(Center + LabelOffset, EPlate::Small, LabelRoomCm)->SetText(Knob == ERadioKnob::Wave ? Labels.RadioWave : Labels.RadioAmplitude);
}

void ARadioKnob::Dragged(const FVector2D& Delta)
{
	// Чувствительность ручки — число баланса: сколько делений шкалы даёт протяжка во всю ширину экрана.
	Radio->TurnKnob(Knob, Delta.X * GetBalance().KnobTurnPerScreenWidth);
}

void ARadioKnob::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Метка смотрит вверх по панели, когда ручка стоит посередине шкалы.
	const FBalanceData& Balance = GetBalance();
	const float ScaleShare = (Radio->GetKnobPosition(Knob) - Balance.ScaleMin) / (Balance.ScaleMax - Balance.ScaleMin);
	Pivot->SetRelativeRotation(FRotator(0, (ScaleShare - 0.5f) * FullTurnDegrees, 0));
}

EPressable ARadioKnob::GetPressable() const
{
	return EPressable::Drag;  // ручку не нажимают, а тянут
}
