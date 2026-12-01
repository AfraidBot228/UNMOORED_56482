#include "Instruments/UpgradeInstruments.h"

#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeShapes.h"
#include "GameFramework/PlayerController.h"
#include "Bridge/PanelText.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Instruments/InstrumentParts.h"
#include "Instruments/InventoryBox.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "Upgrades/UpgradeSystem.h"

namespace
{
	const FLinearColor Available(0.95f, 0.60f, 0.10f);
	const FLinearColor Active(0.10f, 0.90f, 0.20f);
	const double PadTop = 0.5;

	// Подложка PadWiper на посту «Курс» (центр 11.5, -39.5; 19 × 19 см): пластинка с названием и кнопка.
	const FVector WiperLabelCenter(17.6, -39.5, PadTop);
	const double WiperLabelRoomCm = 17;
	const FVector WiperButtonCenter(9.5, -39.5, 1.6);

	// Гнездо — на лицевой стороне щитка FuseBox (24 × 40 см, ноль — её середина): сверху пластинка, под ней ряд ламп
	// деталей, ниже — устье: латунный фланец с винтами, чёрная глубина, донце. Подход — глаз в SocketEyeCm перед устьем.
	const FVector SocketTitleCenter(15, 0, 0);
	const double SocketTitleRoomCm = 20;
	const double SocketLampX = 8;
	const double SocketLampStepY = 3.6;
	const double SocketLampRadius = 0.7;
	const FVector2D MouthAt(-5, 0);
	const double FlangeInner = 4.2;
	const double FlangeOuter = 6.4;
	const double FlangeHeight = 1.4;
	const double ScrewRadius = 0.45;
	const double GlowRadius = 3.4;
	const FVector SocketHitSize(40, 24, 3);
	const double SocketEyeCm = 46;
	const FLinearColor GlowDark(0.015f, 0.012f, 0.01f);
	const FLinearColor GlowLit(0.8f, 0.4f, 0.07f);     // тёплый янтарь вполсилы свечения M_Shape: тлеет, а не вспыхивает (12+)
	const FLinearColor SocketLampDark(0.05f, 0.03f, 0.02f);
	const float GlowFadeSeconds = 1.2f;
	const float SocketReturnSeconds = 1.f;              // деталь вошла: камера ещё столько у гнезда, видна лампа
}

AWiperButton::AWiperButton()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AWiperButton::BeginPlay()
{
	Super::BeginPlay();
	Upgrades = GetWorld()->GetSubsystem<UUpgradeSystem>();

	const TArray<FUpgradeData>& List = GetGameInstance()->GetSubsystem<UGameData>()->GetUpgrades();
	const FUpgradeData* Data = List.FindByPredicate([](const FUpgradeData& Upgrade) { return Upgrade.Id == UpgradeIds::Wiper; });
	AddPlate(WiperLabelCenter, EPlate::Regular, WiperLabelRoomCm)->SetText(Data ? Data->Name : FString());
	const FPushButton Push = AddPushButton(this, RootComponent, FVector2D(WiperButtonCenter.X, WiperButtonCenter.Y), FVector2D(9.5, 9.5), 7.5);
	PressPart = Push.Hit;
	Button = Push.Cap;
}

void AWiperButton::Pressed()
{
	Upgrades->UseWiper();
}

void AWiperButton::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SetBasicShapeColor(Button, Upgrades->CanUseWiper() ? Available : Active);
}

EPressable AWiperButton::GetPressable() const
{
	return Upgrades->CanUseWiper() ? EPressable::Press : EPressable::Locked;  // пока идут щётки, кнопка не отвечает
}

AUpgradeSocket::AUpgradeSocket()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AUpgradeSocket::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Box = Cast<AInventoryBox>(UGameplayStatics::GetActorOfClass(this, AInventoryBox::StaticClass()));

	AddPlate(SocketTitleCenter, EPlate::Regular, SocketTitleRoomCm)->SetText(GetLabels().Socket);
	// Лампы — по деталям upgrades.json, кроме очистителя: он не находка.
	for (const FUpgradeData& Upgrade : GetGameInstance()->GetSubsystem<UGameData>()->GetUpgrades())
	{
		if (Upgrade.Id != UpgradeIds::Wiper)
		{
			Parts.Add(Upgrade.Id);
		}
	}
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		Lamps.Add(AddLamp(this, RootComponent, FVector2D(SocketLampX, (Index - (Parts.Num() - 1) / 2.0) * SocketLampStepY), SocketLampRadius));
	}

	// Устье: латунный фланец на четырёх винтах, в нём чёрная глубина, на дне — донце, которое тлеет, пока деталь входит.
	FPartMesh Flange;
	Flange.Add(PartShapes::Ring(FlangeInner, FlangeOuter, FlangeHeight, 0.4));
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const double Angle = UE_HALF_PI * Index + UE_PI / 4;
		const double Radius = (FlangeInner + FlangeOuter) / 2;
		Flange.Add(PartShapes::Disc(ScrewRadius, 0.35, 0.12, 0.1, 12), FTransform(FVector(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), FlangeHeight)));
	}
	UProceduralMeshComponent* Rim = AddPartMesh(this, RootComponent, FVector(MouthAt, 0), Flange, Finishes::Brass);
	UProceduralMeshComponent* Depth = AddPart(this, RootComponent, FVector(MouthAt, 0.05), PartShapes::Disc(FlangeInner, 0.1, 0), Finishes::Black);
	Glow = AddPart(this, RootComponent, FVector(MouthAt, 0.2), PartShapes::Disc(GlowRadius, 0.1, 0), Finishes::Black);
	SetBasicShapeColor(Glow, GlowDark);

	// Щелчок по щитку подводит камеру к устью; ловит его невидимая коробка на лицевой стороне.
	AddHitBox(this, RootComponent, TEXT("Cube"), FVector(0, 0, SocketHitSize.Z / 2), SocketHitSize);
	Spot = UApproachSpot::Add(this, RootComponent, FVector(MouthAt, 0), FRotator::ZeroRotator, FVector(0, 0, SocketEyeCm));
	Spot->Parts = { Rim, Depth, Glow };
	Spot->Actors.Add(this);
}

void AUpgradeSocket::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Delta = float(FApp::GetDeltaTime());  // как у ящика: по настоящему времени

	for (int32 Index = 0; Index < Lamps.Num(); ++Index)
	{
		SetBasicShapeColor(Lamps[Index], Ship->IsInstalled(Parts[Index]) ? Active : Ship->HasFind(Parts[Index]) ? Available : SocketLampDark);
	}
	if (!Box)
	{
		return;
	}

	// Камера у гнезда, деталь в руке — она входит в устье; вошла — донце гаснет, а камера немного погодя возвращается.
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	ABridgePawn* View = Player ? Cast<ABridgePawn>(Player->GetPawn()) : nullptr;
	const bool bHere = View && View->GetApproach() == Spot;
	if (bHere && Box->IsCarrying())
	{
		Box->Plug(RootComponent->GetComponentTransform().TransformPosition(FVector(MouthAt, 0)), -GetActorUpVector());
	}
	GlowShare = Box->IsPlugging() ? Box->GetPlugShare() : FMath::FInterpConstantTo(GlowShare, 0.f, Delta, 1.f / GlowFadeSeconds);
	SetBasicShapeColor(Glow, FMath::Lerp(GlowDark, GlowLit, GlowShare));
	if (Box->GetPlugsDone() != PlugsSeen)
	{
		PlugsSeen = Box->GetPlugsDone();
		ReturnLeft = SocketReturnSeconds;
	}
	if (ReturnLeft > 0)
	{
		ReturnLeft -= Delta;
		if (ReturnLeft <= 0 && bHere)
		{
			View->Return();
		}
	}
}
