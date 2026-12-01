#include "Instruments/PowerSwitch.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Power/PowerSystem.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Тумблер стоит в своей точке (ABridgeRoom::GetSwitchRoot): на столе — подложка PadPower (19 × 14 см),
	// у света — коробка на стене справа от двери. Ноль — середина: сверху подпись, под ней тумблер, справа лампа.
	const double SwitchY = -2.5;
	const double LabelX = 6;
	const double SwitchX = -2;
	const double LeverTravel = 2;  // невидимая фигура рычажка: вверх — запитан, вниз — обесточен
	const FVector2D PlateSize(9, 6);
	// Подпись — латунная пластинка по середине подложки; у света, на тесной коробке, — малая.
	const double LabelRoomCm = 13;
	const double LightLabelRoomCm = 9;

	// Сам тумблер — модель Switchers с Sketchfab (README.md, Tools/import_bridge_models.py): коробка и рычажок,
	// ноль модели — ось рычажка. В модели X — вправо, Z — вверх, Y — к игроку; коробка 20 × 25 см и уходит за ось на 6 см.
	// Рычажок в модели смотрит вниз под 45°: поворот на 90° поднимает его вверх под 45°.
	const TCHAR* ToggleBasePath = TEXT("/Game/Fab/Bumstrum_Switchers/ToggleBase.ToggleBase");
	const TCHAR* ToggleLeverPath = TEXT("/Game/Fab/Bumstrum_Switchers/ToggleLever.ToggleLever");
	const double ToggleScale = 0.36;          // на панели коробка 7 × 9 см
	const double ToggleBackCm = 6;            // задом коробка стоит на подложке
	const double PadTop = 0.5;
	const FRotator ModelToPanel = FMatrix(FVector(0, 1, 0), FVector(0, 0, 1), FVector(1, 0, 0), FVector::ZeroVector).Rotator();
	const double LeverOnDegrees = -90;        // рычажок вверх — запитан; 0 — вниз, обесточен
	const double SnapDegreesPerSecond = 1100; // перещёлкивается за 0,08 с

	// Лампа справа от тумблера: зелёная — потребитель работает, красная — обесточен или сломан. При низком заряде мигает: половину периода горит, половину почти гаснет.
	const FVector2D LampCenter(SwitchX, SwitchY + 7);
	const double LampRadius = 1.5;
	const FLinearColor LampOn(0.10f, 0.95f, 0.20f);
	const FLinearColor LampOff(0.95f, 0.08f, 0.05f);
	const float BlinkPeriodSeconds = 0.8f;
	const float BlinkDimShare = 0.1f;
}

APowerSwitch::APowerSwitch()
{
	PrimaryActorTick.bCanEverTick = true;
}

void APowerSwitch::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Power = GetWorld()->GetSubsystem<UPowerSystem>();

	const FLabelData& Labels = GetLabels();
	const FString* Names[ConsumerCount] = { &Labels.SwitchLight, &Labels.SwitchRadio, &Labels.SwitchEngine, &Labels.SwitchWinch };
	const bool bLight = Consumer == EConsumer::Light;
	AddPlate(FVector(LabelX, 0, PadTop), bLight ? EPlate::Small : EPlate::Regular, bLight ? LightLabelRoomCm : LabelRoomCm)->SetText(*Names[int32(Consumer)]);
	AddHitBox(this, RootComponent, TEXT("Cube"), FVector(SwitchX, SwitchY, 0.8), FVector(PlateSize, 0.6));
	Lever = AddHitBox(this, RootComponent, TEXT("Cube"), FVector(SwitchX, SwitchY, 2), FVector(3.5, 2.5, 2));
	PressPart = Lever;
	Lamp = AddLamp(this, RootComponent, LampCenter, LampRadius);
	Angle = Ship->IsPowered(Consumer) ? LeverOnDegrees : 0;

	// Коробка — на подложке, рычажок — на оси, которая поворачивается вокруг Y панели. Модели нет — тумблер без вида:
	// щелчок ловят невидимые фигуры, состояние показывает лампа.
	UStaticMesh* Base = LoadObject<UStaticMesh>(nullptr, ToggleBasePath);
	UStaticMesh* Bat = LoadObject<UStaticMesh>(nullptr, ToggleLeverPath);
	if (!Base || !Bat)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Prop Toggle skipped: model %s was not found"), ToggleBasePath);
		return;
	}
	const FVector Hinge(SwitchX, SwitchY, PadTop + ToggleBackCm * ToggleScale);
	LeverPivot = NewObject<USceneComponent>(this);
	LeverPivot->SetupAttachment(RootComponent);
	LeverPivot->SetRelativeLocationAndRotation(Hinge, FRotator(Angle, 0, 0));
	LeverPivot->RegisterComponent();
	for (const TPair<UStaticMesh*, USceneComponent*>& Part : { TPair<UStaticMesh*, USceneComponent*>(Base, RootComponent), TPair<UStaticMesh*, USceneComponent*>(Bat, LeverPivot) })
	{
		UStaticMeshComponent* Model = NewObject<UStaticMeshComponent>(this);
		Model->SetStaticMesh(Part.Key);
		Model->SetupAttachment(Part.Value);
		Model->SetRelativeLocationAndRotation(Part.Value == RootComponent ? Hinge : FVector::ZeroVector, ModelToPanel);
		Model->SetRelativeScale3D(FVector(ToggleScale));
		Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // щелчок ловят невидимые фигуры
		Model->SetCastShadow(false);
		Model->RegisterComponent();
	}
}

void APowerSwitch::Pressed()
{
	Power->SetPowered(Consumer, !Ship->IsPowered(Consumer));
}

void APowerSwitch::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Щиток может отключить потребителя сам, поэтому тумблер каждый кадр показывает состояние, а не помнит нажатие.
	const bool bOn = Ship->IsPowered(Consumer);
	Lever->SetRelativeLocation(FVector(SwitchX + (bOn ? LeverTravel : -LeverTravel), SwitchY, 2));
	Angle = FMath::FInterpConstantTo(Angle, bOn ? LeverOnDegrees : 0., FApp::GetDeltaTime(), SnapDegreesPerSecond);  // по настоящему времени, как все детали
	if (LeverPivot)
	{
		LeverPivot->SetRelativeRotation(FRotator(Angle, 0, 0));
	}

	// Заряд выставляется в начале вахты, а после неё остаётся каким был. Поэтому предупреждение о заряде
	// показывается только пока вахта идёт: в меню, на экране итога и концовки лампа горит ровно.
	const bool bWatchRuns = GetWorld()->GetSubsystem<UWatchDirector>()->GetPhase() != EWatchPhase::Summary;
	const bool bLowCharge = bWatchRuns && Ship->GetCharge() < GetBalance().LowChargeWarning;
	const bool bBlinkDim = bLowCharge && FMath::Fmod(GetWorld()->GetTimeSeconds(), BlinkPeriodSeconds) >= BlinkPeriodSeconds / 2;
	SetBasicShapeColor(Lamp, (Ship->IsWorking(Consumer) ? LampOn : LampOff) * (bBlinkDim ? BlinkDimShare : 1.f));
}

EPressable APowerSwitch::GetPressable() const
{
	// Щиток выбило по нулю заряда: обесточенный тумблер не включится, пока генератор не накопит заряд.
	return (!Ship->IsPowered(Consumer) && Power->IsBreakerTripped()) ? EPressable::Locked : EPressable::Press;
}
