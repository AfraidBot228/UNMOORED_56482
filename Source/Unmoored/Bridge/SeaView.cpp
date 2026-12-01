#include "Bridge/SeaView.h"

#include "Bridge/BridgePawn.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// Координаты поста: X — за окно. Стекло стоит на X = 190. Свет неба на судно за окном: яркость и цвет — по фазе.
	const FVector GlowLocation(205, 0, 180);
	const float GlowRadiusCm = 1000.f;
	const float GlowConeDegrees = 75.f;
	const float GlowInnerConeDegrees = 60.f;

	// Отсвет моря: слабый холодный свет сразу за стеклом. Яркость и цвет — в look.json.
	const FVector WindowGlowLocation(206, 0, 160);
	const float WindowGlowRadiusCm = 300.f;
}

ASeaView::ASeaView()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Sea"));
	PrimaryActorTick.bCanEverTick = true;

	SeaGlow = CreateDefaultSubobject<USpotLightComponent>(TEXT("SeaGlow"));
	SeaGlow->SetupAttachment(RootComponent);
	SeaGlow->SetRelativeLocation(GlowLocation);
	SeaGlow->SetMobility(EComponentMobility::Movable);
	SeaGlow->IntensityUnits = ELightUnits::Candelas;
	SeaGlow->AttenuationRadius = GlowRadiusCm;
	SeaGlow->OuterConeAngle = GlowConeDegrees;
	SeaGlow->InnerConeAngle = GlowInnerConeDegrees;
	SeaGlow->SetCastShadows(false);

	WindowGlow = CreateDefaultSubobject<UPointLightComponent>(TEXT("WindowGlow"));
	WindowGlow->SetupAttachment(RootComponent);
	WindowGlow->SetRelativeLocation(WindowGlowLocation);
	WindowGlow->SetMobility(EComponentMobility::Movable);
	WindowGlow->IntensityUnits = ELightUnits::Candelas;
	WindowGlow->AttenuationRadius = WindowGlowRadiusCm;
	WindowGlow->SetCastShadows(false);
}

void ASeaView::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Отсвет из окна и свет неба на судно за ним меняются вместе с цветом кадра: днём — серый, ночью — тёмная бирюза
	// впятеро слабее, в рассвет финала — тёплый. Ночью бак освещают в основном огни судна (AShipExterior).
	if (const ABridgePawn* Eyes = Cast<ABridgePawn>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const FGradeData& Grade = Eyes->GetGrade();
		const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
		WindowGlow->SetLightColor(Grade.WindowColor);
		WindowGlow->SetIntensity(Look.WindowCandelas * Grade.WindowShare);
		SeaGlow->SetLightColor(Grade.WindowColor);
		SeaGlow->SetIntensity(Look.SeaGlowCandelas * Grade.WindowShare);
	}
}
