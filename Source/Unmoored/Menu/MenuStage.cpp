#include "Menu/MenuStage.h"

#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeRoom.h"
#include "Bridge/KrakenParts.h"
#include "Bridge/MonsterBody.h"
#include "Bridge/Ocean.h"
#include "Bridge/ShipHull.h"
#include "Bridge/StageParticles.h"
#include "Bridge/StageProps.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Bridge/BridgeShapes.h"
#include "Instruments/InstrumentParts.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Menu/MenuVoyage.h"
#include "ProceduralMeshComponent.h"
#include "Unmoored.h"
#include "UnrealClient.h"

namespace
{
	// Камера: позади судна по воде на BackCm (в ту сторону, откуда светит луна, — судно на лунной дорожке), над водой
	// на AboveCm, с углом обзора Fov. Точка судна Aim (оси кабины) стоит в кадре в ShipAt (доли кадра, 0,5 — середина):
	// судно правее середины, слева — название и кнопки. Камера смотрит на луну, поэтому точка Aim всегда стоит
	// на лунной дорожке. Планов три. Пока судно идёт, камера медленно ходит между общим и средним (три четверти сверху:
	// судно, курс на воде, буи и лунная дорожка), туда и обратно за ReachSeconds. Двигатель заглох
	// (UMenuVoyage::GetDread) — она опускается к воде у правого борта: судно к этому времени развернуло бортом к луне
	// (GetSwing), и ближний план всегда один и тот же.
	struct FMenuShot
	{
		float BackCm;
		float AboveCm;
		float Fov;
		FVector Aim;
		FVector2D ShipAt;
	};
	const FMenuShot Wide{ 3400.f, 1200.f, 58.f, FVector(-80, 0, 120), FVector2D(0.63, 0.60) };
	FMenuShot Medium{ 2700.f, 960.f, 52.f, FVector(-100, 0, 120), FVector2D(0.66, 0.59) };
	const float ReachSeconds = 76.f;
	// Ближний план — с воды у правой раковины, чуть выше поручня: на переднем плане леера и кранцы правого борта, за ними
	// мокрая палуба и буксирные дуги, под дугой у левого борта он встанет и сядет. Сквозь леера он виден весь — силуэтом
	// на лунной дорожке у горизонта (луна невысоко: с высоты за ним оказывалась тёмная вода, и силуэт пропадал).
	// Средний и ближний планы не const: кадры проверки ставят их ключами -MenuMedium и -MenuClose.
	FMenuShot Close{ 1250.f, 300.f, 36.f, FVector(-440, -240, 150), FVector2D(0.66, 0.52) };
	float HeldReach = -1.f;  // кадры проверки (-MenuReach): камера стоит на этой доле пути от общего плана к среднему
	float TourSeconds = 0.f;  // кадры проверки (-MenuTour): камера обходит судно по восьми сторонам, столько секунд у каждой
	const int32 TourSides = 8;
	const float TourDelaySeconds = 3.f;

	// Ход с весом: от 0 до 1 без рывка в начале и в конце (и скорость, и ускорение там нулевые).
	float Ease(float Share)
	{
		const float At = FMath::Clamp(Share, 0.f, 1.f);
		return At * At * At * (At * (6.f * At - 15.f) + 10.f);
	}

	FMenuShot Mix(const FMenuShot& From, const FMenuShot& To, float Share)
	{
		return { FMath::Lerp(From.BackCm, To.BackCm, Share), FMath::Lerp(From.AboveCm, To.AboveCm, Share), FMath::Lerp(From.Fov, To.Fov, Share),
			FMath::Lerp(From.Aim, To.Aim, Share), FMath::Lerp(From.ShipAt, To.ShipAt, double(Share)) };
	}
	const float AspectRatio = 16.f / 9.f;
	// Камера живёт: медленно ходит по дуге вокруг судна, поднимается и опускается, чуть кренится, рука едва дрожит.
	const float OrbitDegrees = 3.f;
	const float OrbitSeconds = 53.f;
	const float HeaveCm = 45.f;
	const float HeaveSeconds = 31.f;
	const float HeaveCloseShare = 0.4f;  // вблизи камера ходит вверх-вниз слабее: иначе монстр сходил бы с лунной дорожки
	const float RollDegrees = 0.5f;
	const float RollSeconds = 17.f;
	const float ShakeDegrees = 0.12f;
	const float ShakeHertz = 0.35f;

	// Запас вещей каждого вида; судно-призрак — одно.
	const int32 PropsPerKind = 5;
	const int32 FreeCell = MAX_int32;

	// Фигуры: узел — на 40 см выше ступней. Существо стоит на самой поверхности воды, как в игре (узел на
	// StandOnWaterCm выше воды). За буем оно прячется от игрока: стоит
	// по ту сторону буя от камеры (на HideCm от его оси — ноги закрывает поплавок) и выглядывает сбоку от башенки
	// (на PeekCm влево от линии взгляда), подняв лицо к камере (она высоко): видно голову, плечи и глаза. Камера
	// обходит буй — оно обходит его следом.
	// Растворяются они, только когда и макушка под водой: между высотами узла HiddenZ и ShownZ (как в сценах).
	const float HideCm = 165.f;
	const float PeekCm = 55.f;
	const float CreatureLookUp = 0.6f;
	const float CreatureRiseSeconds = 4.f;   // у нового буя существо поднимается из-под воды за столько
	const float CreatureSunkCm = 240.f;      // и на столько ниже стоит, пока не поднялось: макушка под водой
	const float CreatureShownAt = 0.1f;      // проявляется на этой доле подъёма — ещё под водой
	const float StandOnWaterCm = 40.f;
	const float HiddenZ = -310.f;
	const float ShownZ = -280.f;
	// Капитан стоит у стола «Курса» лицом к носу (узел — на 40 см выше ступней).
	const FVector CaptainAt(92, 14, 40);
	// Вылез из воды или ушёл в неё — брызги у борта столько секунд; только что вылез — с него капает.
	const float SplashSeconds = 0.6f;
	const float SplashRate = 1.2f;
	const float DripRate = 0.35f;
	const float DripZ = 110.f;

	// Дождь: струи в цилиндре вокруг точки между камерой и судном. Струя — вытянутый кубик; падают они сами (M_Rain)
	// со скоростью RainSpeedCm, наклон — от ветра этапа и хода судна.
	const TCHAR* RainMaterialPath = TEXT("/Game/Surfaces/M_Rain.M_Rain");
	const int32 RainStreaks = 2600;
	const float RainRadiusCm = 3200.f;
	const float RainTopCm = 2400.f;
	const float RainHeightCm = 2600.f;
	const FVector RainStreakCm(3.0f, 3.0f, 105.f);
	const float RainSpeedCm = 1100.f;
	const FVector2D StormWindCm(-320.f, 380.f);  // ветер при Wind = 1, оси моря
	const FLinearColor RainColor(0.60f, 0.66f, 0.72f);
	const float RainGlow = 0.05f;

	// Свет луны: из-за судна, чуть выше настоящей луны — блик на мокрой палубе доходит до камеры. Свет неба — навстречу
	// ему, со стороны камеры, во много раз слабее: борт в тени луны остаётся тёмным, но не чёрной дырой.
	const float MoonLightElevation = 14.f;
	const float MoonLightLux = 1.2f;
	const FLinearColor MoonLightColor(0.62f, 0.72f, 0.86f);
	const float SkyFillLux = 0.05f;
	const float SkyFillElevation = 35.f;
	const FLinearColor SkyFillColor(0.45f, 0.55f, 0.70f);

	// Огни судна для вида снаружи (оси кабины). Свет в окнах — лампа под потолком рубки с тенью: наружу он выходит только
	// через окна и иллюминатор двери. Рабочий фонарь над дверью светит на корму. Отсветы на воде — только для воды
	// (канал освещения 1): у кормы и у бортов под окнами.
	const FLinearColor ShipLampColor(1.0f, 0.66f, 0.36f);
	const FVector CabinGlowAt(0, 0, 190);
	const float CabinGlowCandelas = 45.f;
	const float CabinGlowRadiusCm = 900.f;
	const FVector SternWorkAt(-218, 0, 300);
	const FRotator SternWorkAim(-50, 180, 0);
	const float SternWorkCandelas = 420.f;
	const float SternWorkConeDegrees = 62.f;
	const float SternWorkRadiusCm = 1100.f;
	// Отсветы малы: пена у борта светлая и под ярким огнём выгорала в белые пятна.
	const FVector WaterGlowAt[] = { FVector(-560, 0, 240), FVector(40, 420, 120), FVector(40, -420, 120) };
	const float WaterGlowCandelas[] = { 240.f, 70.f, 70.f };
	const float WaterGlowRadiusCm = 1500.f;

	// Судно снаружи (оси кабины): крыша рубки — на RoofZ, поручни по её краю; труба — ближе к корме и левому борту.
	const double RoofZ = 230;
	const double RoofEdge = 196;
	const double RoofRailZ = 272;
	const FVector FunnelAt(-120, -100, RoofZ);
	const FVector RadarAt(105, 0, RoofZ);
	const double RadarPostCm = 48;
	const float RadarDegreesPerSecond = 150.f;   // оборот за 2,4 с
	const FVector SternLampAt(-214, 0, 296);     // фонарь над дверью на корму: он же светит на палубу (SternWork)
	const FLinearColor SternLampLit(1.0f, 0.90f, 0.70f);
	const FLinearColor SternLampDark(0.03f, 0.025f, 0.02f);
	const double TyreX[] = { -330, -520, -690 };   // на бортах кормы; за леерами раковин покрышки вешает AShipExterior
	const FFinish FunnelPaint{ FLinearColor(0.090f, 0.024f, 0.017f), 0.45f };
	const FFinish Soot{ FLinearColor(0.010f, 0.010f, 0.011f), 0.7f };
	const FFinish RoofIron{ FLinearColor(0.050f, 0.056f, 0.058f), 0.38f };
	const FFinish RoofWhite{ FLinearColor(0.30f, 0.31f, 0.30f), 0.5f };
	const FFinish TyreRubber{ FLinearColor(0.012f, 0.012f, 0.013f), 0.85f };
	// Рубка снаружи — не коробка: крыша плитой со свесом и скруглённой кромкой, по углам водосточные трубы, под окнами
	// бортов штормовые поручни, на кормовой стене трап на крышу; на глухом фальшборте вдоль рубки — отбойные брусья.
	const FFinish RoofDeck{ FLinearColor(0.040f, 0.045f, 0.050f), 0.62f };
	const double RoofOverhang = 14;
	const double RoofSlabCm = 7;
	const double WallCm = ShipHull::CabinCm;
	const double LadderY = 128;
	const double LadderHalf = 17;
	const double LadderRungCm = 29;
	const double HandrailZ = 92;
	const double FenderBarX[] = { -190, -110, -30, 50, 130, 210 };
}

AMenuStage::AMenuStage()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Center"));
}

void AMenuStage::BeginPlay()
{
	Super::BeginPlay();
	Menu = GetWorld()->GetSubsystem<UMenuVoyage>();
	Ocean = Cast<AOcean>(UGameplayStatics::GetActorOfClass(this, AOcean::StaticClass()));  // режим игры создал море раньше
	SetActorEnableCollision(false);  // только вид: щелчки сквозь него проходят
}

USceneComponent* AMenuStage::AddNode(const FString& Name)
{
	USceneComponent* Node = NewObject<USceneComponent>(this, *Name);
	Node->SetupAttachment(RootComponent);
	Node->RegisterComponent();
	return Node;
}

UMonsterBody* AMenuStage::AddShade(USceneComponent* Node)
{
	// Тень: тот же монстр почти чёрным силуэтом, без кожи и глаз. Нет модели — фигуры нет.
	UMonsterBody* Body = NewObject<UMonsterBody>(this, *(Node->GetName() + TEXT("Body")));
	Body->SetupAttachment(Node);
	Body->RegisterComponent();
	if (!Body->Setup(0, true))
	{
		Body->DestroyComponent();
		return nullptr;
	}
	return Body;
}

void AMenuStage::BuildShip()
{
	// Из рубки не видно ни её крыши, ни бортов снаружи, и в игре их деталей нет. Для вида снаружи: дымовая труба
	// с закопчённым верхом, плита крыши со свесом и поручни по её краю, антенна радара (вертится), плот в контейнере,
	// штыри антенн, фонарь над кормой, водосточные трубы, штормовые поручни и трап на стенах рубки, привальный брус
	// вдоль бортов и по корме, отбойные брусья, кранцы-покрышки. Только вид: теней и коллизий нет.
	Kit = AddNode(TEXT("ShipKit"));
	const auto Add = [this](const FPartMesh& Mesh, const FFinish& Finish, const FVector& At = FVector::ZeroVector)
	{
		UProceduralMeshComponent* Part = AddPartMesh(this, Kit, At, Mesh, Finish);
		Part->SetLightingChannels(true, false, true);  // как детали кормы: луна, небо и огни судна
		return Part;
	};

	// Труба чуть сужается кверху; верх закопчён, из него торчит выхлопная труба.
	FPartShape Stack;
	Stack.Sides = 20;
	Stack.Profile = { { 44, 0 }, { 39, 150 }, { 0, 150 } };
	FPartMesh Funnel;
	Funnel.Add(Stack, FTransform(FunnelAt));
	Add(Funnel, FunnelPaint);
	FPartShape Cap;
	Cap.Sides = 20;
	Cap.Profile = { { 40.5, 0 }, { 40, 34 }, { 34, 40 }, { 0, 40 } };
	FPartMesh Black;
	Black.Add(Cap, FTransform(FunnelAt + FVector(0, 0, 150)));
	Black.Add(PartShapes::Disc(9, 36, 2, 0, 12), FTransform(FunnelAt + FVector(-8, 0, 188)));
	Add(Black, Soot);

	// Крыша: стойки и поручень по краю, тумба радара, штыри антенн, стойка фонаря над кормой.
	FPartMesh Iron;
	for (double Along = -RoofEdge; Along <= RoofEdge + 1; Along += RoofEdge / 2)
	{
		for (const double Sign : { -1.0, 1.0 })
		{
			Iron.Add(PartShapes::Disc(1.8, RoofRailZ - RoofZ, 0.3, 0, 6), FTransform(FVector(Along, Sign * RoofEdge, RoofZ)));
			Iron.Add(PartShapes::Disc(1.8, RoofRailZ - RoofZ, 0.3, 0, 6), FTransform(FVector(Sign * RoofEdge, Along, RoofZ)));
		}
	}
	for (const double Sign : { -1.0, 1.0 })
	{
		Iron.Add(PartShapes::Plate(FVector2D(2 * RoofEdge + 4, 3.6), 3.6, 1.2, 0.5), FTransform(FVector(0, Sign * RoofEdge, RoofRailZ)));
		Iron.Add(PartShapes::Plate(FVector2D(3.6, 2 * RoofEdge + 4), 3.6, 1.2, 0.5), FTransform(FVector(Sign * RoofEdge, 0, RoofRailZ)));
	}
	Iron.Add(PartShapes::Disc(9, RadarPostCm, 1.5, 0, 12), FTransform(RadarAt));
	Iron.Add(PartShapes::Disc(1.2, 300, 0.2, 0, 5), FTransform(FVector(-170, 165, RoofZ)));
	Iron.Add(PartShapes::Disc(1.2, 220, 0.2, 0, 5), FTransform(FVector(150, -172, RoofZ)));
	Iron.Add(PartShapes::Disc(2.4, SternLampAt.Z - RoofZ - 4, 0.4, 0, 8), FTransform(FVector(SternLampAt.X + 20, 0, RoofZ)));
	Iron.Add(PartShapes::Plate(FVector2D(24, 3), 3, 1, 0.4), FTransform(FVector(SternLampAt.X + 9, 0, SternLampAt.Z - 6)));
	Add(Iron, RoofIron);

	// Спасательный плот в контейнере — на ложементе у правого края крыши.
	FPartMesh White;
	White.Add(PartShapes::Disc(24, 96, 6, 4, 16), FTransform(FRotationMatrix::MakeFromZ(FVector::XAxisVector).ToQuat(), FVector(-150, 110, RoofZ + 27)));
	Add(White, RoofWhite);

	// Антенна радара — планка на тумбе.
	FPartMesh Bar;
	Bar.Add(PartShapes::Plate(FVector2D(150, 13), 10, 4, 1.5));
	Radar = Add(Bar, RoofWhite, RadarAt + FVector(0, 0, RadarPostCm));

	// Фонарь над кормой: его шар светится, пока есть свет.
	FPartMesh Lamp;
	Lamp.Add(PartShapes::Ball(7));
	SternLamp = Add(Lamp, RoofWhite, SternLampAt - FVector(0, 0, 7));

	// Рубка: плита крыши со свесом, водосточные трубы по углам, штормовые поручни под окнами бортов, трап на крышу.
	const auto Rod = [](FPartMesh& Mesh, const FVector& From, const FVector& To, double Radius)
	{
		Mesh.Add(PartShapes::Disc(Radius, FVector::Dist(From, To), 0, 0, 6), FTransform(FRotationMatrix::MakeFromZ(To - From).ToQuat(), From));
	};
	FPartMesh Slab;
	Slab.Add(PartShapes::Plate(FVector2D(2 * (WallCm + RoofOverhang), 2 * (WallCm + RoofOverhang)), RoofSlabCm, 12, 3), FTransform(FVector(0, 0, RoofZ - RoofSlabCm + 1.5)));
	Add(Slab, RoofDeck);
	FPartMesh Fittings;
	for (const double SignX : { -1.0, 1.0 })
	{
		for (const double SignY : { -1.0, 1.0 })
		{
			Rod(Fittings, FVector(SignX * (WallCm + 4), SignY * (WallCm + 4), ShipHull::DeckZ), FVector(SignX * (WallCm + 4), SignY * (WallCm + 4), RoofZ - RoofSlabCm), 3);
		}
	}
	for (const double Sign : { -1.0, 1.0 })
	{
		Rod(Fittings, FVector(-170, Sign * (WallCm + 7), HandrailZ), FVector(170, Sign * (WallCm + 7), HandrailZ), 1.8);
		for (const double X : { -170.0, -57.0, 57.0, 170.0 })
		{
			Rod(Fittings, FVector(X, Sign * WallCm, HandrailZ), FVector(X, Sign * (WallCm + 7), HandrailZ), 1.4);
		}
		// Отбойные брусья на фальшборте вдоль рубки: от привального бруса до планширя.
		for (const double X : FenderBarX)
		{
			Rod(Fittings, FVector(X, Sign * (ShipHull::SideCm + ShipHull::BulwarkHalfCm + 2), -6), FVector(X, Sign * (ShipHull::SideCm + ShipHull::BulwarkHalfCm + 2), ShipHull::SideRailZ - 4), 3.2);
		}
	}
	for (const double Sign : { -1.0, 1.0 })
	{
		Rod(Fittings, FVector(-WallCm - 6, LadderY + Sign * LadderHalf, 8), FVector(-WallCm - 6, LadderY + Sign * LadderHalf, RoofRailZ), 1.8);
	}
	for (double Z = 30; Z < RoofZ; Z += LadderRungCm)
	{
		Rod(Fittings, FVector(-WallCm - 6, LadderY - LadderHalf, Z), FVector(-WallCm - 6, LadderY + LadderHalf, Z), 1.3);
	}
	Add(Fittings, RoofIron);

	// Привальный брус вдоль бортов и по корме, кранцы-покрышки на бортах кормы (у рубки и на раковинах их вешает AShipExterior).
	FPartMesh Rubber;
	const double Side = ShipHull::SideCm + ShipHull::BulwarkHalfCm + 5;
	// Брус идёт по кромке корпуса: вдоль бортов, по скруглённым углам кормы и по транцу — отрезками.
	const TArray<FVector2D> Strake = ShipHull::SternEdge(ShipHull::BowCm, -(ShipHull::BulwarkHalfCm + 5), 6);
	for (int32 Index = 0; Index + 1 < Strake.Num(); ++Index)
	{
		const FVector2D Along = Strake[Index + 1] - Strake[Index];
		Rubber.Add(PartShapes::Plate(FVector2D(Along.Size() + 6, 14), 14, 5, 2),
			FTransform(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)), 0), FVector((Strake[Index] + Strake[Index + 1]) / 2, -16)));
	}
	for (const double Sign : { -1.0, 1.0 })
	{
		for (const double X : TyreX)
		{
			Rubber.Add(PartShapes::Ring(15, 31, 17, 5), FTransform(FRotationMatrix::MakeFromZ(FVector(0, Sign, 0)).ToQuat(), FVector(X, Sign * (Side - 6), 30)));
		}
	}
	Add(Rubber, TyreRubber);
}

void AMenuStage::Build()
{
	bBuilt = true;
	const FMenuData& Data = GetGameInstance()->GetSubsystem<UGameData>()->GetMenu();
	BuildShip();
#if !UE_BUILD_SHIPPING
	// Кадры проверки (Debug/DebugKeys.h): планы камеры восемью числами через запятую — назад, над водой, угол обзора,
	// точка судна X, Y, Z и её место в кадре X, Y.
	const auto ReadShot = [](const TCHAR* Key, FMenuShot& Shot)
	{
		FString Text;
		TArray<FString> Numbers;
		if (FParse::Value(FCommandLine::Get(), Key, Text, false) && Text.ParseIntoArray(Numbers, TEXT(",")) == 8)
		{
			const auto At = [&Numbers](int32 Index) { return FCString::Atof(*Numbers[Index]); };
			Shot = { At(0), At(1), At(2), FVector(At(3), At(4), At(5)), FVector2D(At(6), At(7)) };
		}
	};
	ReadShot(TEXT("MenuMedium="), Medium);
	ReadShot(TEXT("MenuClose="), Close);
	FParse::Value(FCommandLine::Get(), TEXT("MenuReach="), HeldReach);
	FParse::Value(FCommandLine::Get(), TEXT("MenuTour="), TourSeconds);
#endif

	// Вещи в море: все виды, что встречаются на этапах меню, и сваи с огнём для стоянки.
	TArray<FString> Kinds = { MenuPropIds::Lantern };
	for (const FMenuStageData& Stage : Data.Stages)
	{
		for (const FString& Kind : Stage.Props)
		{
			Kinds.AddUnique(Kind);
		}
	}
	for (const FString& Kind : Kinds)
	{
		for (int32 Index = 0; Index < (Kind.StartsWith(MenuPropIds::Trawler) ? 1 : PropsPerKind); ++Index)
		{
			USceneComponent* Node = AddNode(FString::Printf(TEXT("Prop_%s_%d"), *Kind, Index));
			USeaProp* Prop = NewObject<USeaProp>(this, *FString::Printf(TEXT("%s_%d"), *Kind, Index));
			Prop->SetupAttachment(Node);
			Prop->RegisterComponent();
			if (!Prop->Setup(Kind))
			{
				UE_LOG(LogUnmoored, Warning, TEXT("Menu: no sea prop %s"), *Kind);
			}
			Node->SetVisibility(false, true);
			PropNodes.Add(Node);
			PropKinds.Add(Kind);
			PropCells.Add(FreeCell);
		}
	}

	CreatureNode = AddNode(TEXT("Creature"));
	Creature = NewObject<UCreatureBody>(this, TEXT("CreatureBody"));
	Creature->SetupAttachment(CreatureNode);
	Creature->RegisterComponent();
	if (!Creature->Setup(true))
	{
		Creature->DestroyComponent();
		Creature = nullptr;
	}
	CreatureNode->SetVisibility(false, true);

	FigureNode = AddNode(TEXT("Boarder"));
	Figure = AddShade(FigureNode);
	FigureNode->SetVisibility(false, true);

	// Капитан: та же модель, что у человека сцены 3, — без глаз, тёмная; нет модели — капитана нет.
	CaptainNode = AddNode(TEXT("Captain"));
	CaptainNode->SetRelativeLocation(CaptainAt);
	Captain = NewObject<UCreatureBody>(this, TEXT("CaptainBody"));
	Captain->SetupAttachment(CaptainNode);
	Captain->RegisterComponent();
	if (Captain->Setup(false))
	{
		Captain->Stand();
	}
	else
	{
		Captain->DestroyComponent();
		Captain = nullptr;
	}
	CaptainNode->SetVisibility(false, true);

	Particles = NewObject<UStageParticles>(this, TEXT("Particles"));
	Particles->SetupAttachment(RootComponent);
	Particles->RegisterComponent();
	Particles->Setup();

	// Дождь. Последняя струя стоит внизу цилиндра: по ней движок знает его полную высоту и не отбрасывает дождь,
	// когда верх цилиндра вне кадра.
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* RainMaterial = LoadObject<UMaterialInterface>(nullptr, RainMaterialPath);
	if (Cube && RainMaterial)
	{
		Rain = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Rain"));
		Rain->SetupAttachment(RootComponent);
		Rain->SetStaticMesh(Cube);
		Rain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Rain->SetCastShadow(false);
		Rain->SetLightingChannels(true, true, true);  // струи выхватывает из темноты любой огонь судна
		Rain->RegisterComponent();
		RainPaint = Rain->CreateAndSetMaterialInstanceDynamicFromMaterial(0, RainMaterial);
		RainPaint->SetVectorParameterValue(TEXT("Color"), RainColor);
		RainPaint->SetScalarParameterValue(TEXT("Glow"), RainGlow);
		RainPaint->SetScalarParameterValue(TEXT("Speed"), RainSpeedCm);
		RainPaint->SetScalarParameterValue(TEXT("Height"), RainHeightCm);
		FRandomStream Random(21);
		const FVector Scale = RainStreakCm / 100.f;  // куб движка — метр
		TArray<FTransform> Streaks;
		for (int32 Index = 0; Index < RainStreaks; ++Index)
		{
			const float Radius = RainRadiusCm * FMath::Sqrt(Random.FRand());
			const float Angle = 2.f * PI * Random.FRand();
			Streaks.Add(FTransform(FRotator::ZeroRotator, FVector(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), RainTopCm), Scale));
		}
		Streaks.Add(FTransform(FRotator::ZeroRotator, FVector(0, 0, RainTopCm - RainHeightCm), Scale));
		Rain->AddInstances(Streaks, false);
		Rain->SetVisibility(false);
	}
	else
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Menu rain skipped: material %s was not found"), RainMaterialPath);
	}

	// Свет луны и неба: судно и корма (канал 2), но не вода — у неё свой свет луны. Фигуры почти чёрные и под этим
	// светом остаются силуэтами.
	// Направленных источников два; главный для прозрачного и тумана — луна (иначе движок выбирает сам и предупреждает).
	const auto AddSky = [this](const TCHAR* Name, float Lux, const FLinearColor& Color, int32 Priority)
	{
		UDirectionalLightComponent* Light = NewObject<UDirectionalLightComponent>(this, Name);
		Light->SetupAttachment(RootComponent);
		Light->SetIntensity(Lux);
		Light->SetLightColor(Color);
		Light->SetCastShadows(false);
		Light->SetLightingChannels(true, false, true);
		Light->ForwardShadingPriority = Priority;
		Light->RegisterComponent();
		Light->SetVisibility(false);
		return Light;
	};
	Moon = AddSky(TEXT("MoonLight"), MoonLightLux, MoonLightColor, 1);
	SkyFill = AddSky(TEXT("SkyFill"), SkyFillLux, SkyFillColor, 0);

	// Огни судна для вида снаружи.
	Room = Cast<ABridgeRoom>(UGameplayStatics::GetActorOfClass(this, ABridgeRoom::StaticClass()));
	CabinGlow = NewObject<UPointLightComponent>(this, TEXT("CabinGlow"));
	CabinGlow->SetupAttachment(RootComponent);
	CabinGlow->SetRelativeLocation(CabinGlowAt);
	CabinGlow->SetIntensityUnits(ELightUnits::Candelas);
	CabinGlow->SetIntensity(0);
	CabinGlow->SetLightColor(ShipLampColor);
	CabinGlow->SetAttenuationRadius(CabinGlowRadiusCm);
	CabinGlow->SetCastShadows(true);
	CabinGlow->RegisterComponent();
	SternWork = NewObject<USpotLightComponent>(this, TEXT("SternWork"));
	SternWork->SetupAttachment(RootComponent);
	SternWork->SetRelativeLocationAndRotation(SternWorkAt, SternWorkAim);
	SternWork->SetIntensityUnits(ELightUnits::Candelas);
	SternWork->SetIntensity(0);
	SternWork->SetLightColor(ShipLampColor);
	SternWork->SetAttenuationRadius(SternWorkRadiusCm);
	SternWork->SetOuterConeAngle(SternWorkConeDegrees);
	SternWork->SetInnerConeAngle(SternWorkConeDegrees * 0.55f);
	SternWork->SetCastShadows(false);
	SternWork->SetLightingChannels(true, false, true);
	SternWork->RegisterComponent();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(WaterGlowAt); ++Index)
	{
		UPointLightComponent* Glow = NewObject<UPointLightComponent>(this, *FString::Printf(TEXT("WaterGlow%d"), Index));
		Glow->SetupAttachment(RootComponent);
		Glow->SetRelativeLocation(WaterGlowAt[Index]);
		Glow->SetIntensityUnits(ELightUnits::Candelas);
		Glow->SetIntensity(0);
		Glow->SetLightColor(ShipLampColor);
		Glow->SetAttenuationRadius(WaterGlowRadiusCm);
		Glow->SetCastShadows(false);
		Glow->SetLightingChannels(false, true, false);
		Glow->RegisterComponent();
		WaterGlows.Add(Glow);
	}
}

void AMenuStage::HideAll()
{
	for (int32 Index = 0; Index < PropNodes.Num(); ++Index)
	{
		PropNodes[Index]->SetVisibility(false, true);
		PropCells[Index] = FreeCell;
	}
	CreatureNode->SetVisibility(false, true);
	FigureNode->SetVisibility(false, true);
	CaptainNode->SetVisibility(false, true);
	Kit->SetVisibility(false, true);
	if (Rain)
	{
		Rain->SetVisibility(false);
	}
	Moon->SetVisibility(false);
	SkyFill->SetVisibility(false);
	CabinGlow->SetIntensity(0);
	SternWork->SetIntensity(0);
	for (UPointLightComponent* Glow : WaterGlows)
	{
		Glow->SetIntensity(0);
	}
	if (const APlayerController* Player = GetWorld()->GetFirstPlayerController())
	{
		if (ABridgePawn* View = Cast<ABridgePawn>(Player->GetPawn()))
		{
			View->EndOutsideView();
		}
	}
}

FVector AMenuStage::ToWorld(const FVector2D& Sea) const
{
	const FVector2D Local = (Sea - Menu->GetShipSea()).GetRotated(-Menu->GetHeading());
	const FVector Point = Ocean ? Ocean->GetSeaTransform().TransformPosition(FVector(Local.X, Local.Y, 0)) : FVector(Local.X, Local.Y, ShipHull::WaterZ);
	return FVector(Point.X, Point.Y, ShipHull::WaterZ);
}

FVector AMenuStage::GetFigurePoint() const
{
	return FigureNode ? FigureNode->GetComponentLocation() + FVector(0, 0, 120) : FVector::ZeroVector;
}

void AMenuStage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bNow = Menu && Menu->IsShown();
	if (bNow != bShown)
	{
		bShown = bNow;
		Seconds = 0;
		if (bShown && !bBuilt)
		{
			Build();
		}
		else if (bShown)
		{
			Kit->SetVisibility(true, true);
		}
		if (!bShown && bBuilt)
		{
			HideAll();
		}
	}
	if (!bShown)
	{
		return;
	}
	Seconds += DeltaSeconds;
	ShowCamera(DeltaSeconds);
	ShowProps(DeltaSeconds);
	ShowFigure(DeltaSeconds);
	ShowWeather();
}

void AMenuStage::ShowCamera(float DeltaSeconds)
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	ABridgePawn* View = Player ? Cast<ABridgePawn>(Player->GetPawn()) : nullptr;
	if (!View)
	{
		return;
	}
	// Между общим планом и средним камера ходит по часам рейса: за чёрным экраном калибровки они стоят, и меню
	// открывается общим планом. К борту она идёт с весом: долго разгоняется и долго тормозит (Ease).
	const float Reach = HeldReach >= 0 ? HeldReach : 0.5f - 0.5f * FMath::Cos(2.f * PI * Menu->GetSeconds() / ReachSeconds);
	const float Near = Ease(Menu->GetDread());
	const FMenuShot Shot = Mix(Mix(Wide, Medium, Reach), Close, Near);
	const float BackCm = Shot.BackCm;
	const float AboveCm = Shot.AboveCm + HeaveCm * FMath::Lerp(1.f, HeaveCloseShare, Near) * FMath::Sin(2.f * PI * Seconds / HeaveSeconds);
	const float Fov = Shot.Fov;
	const FVector Aim = Shot.Aim;
	const FVector2D ShipAt = Shot.ShipAt;

	// Камера стоит в осях моря: смотрит на луну, какой бы курс ни держало судно. В осях судна (мир) она поэтому
	// обходит его, когда оно поворачивает. Сами оси моря качаются — вместе с ними и камера: горизонт в кадре ровный.
	const FSeaData& Sea = GetGameInstance()->GetSubsystem<UGameData>()->GetSea();
	float TourYaw = 0.f;
#if !UE_BUILD_SHIPPING
	// -MenuTour=<секунды>: камера по очереди смотрит на судно с восьми сторон (через 45°), посередине каждой стороны —
	// снимок, как по F9: Saved/Screenshots/<платформа>/menu_<этап>_<угол>.png; обошла — строка «Menu: tour done».
	if (TourSeconds > 0.f)
	{
		const float Toured = Seconds - TourDelaySeconds;  // кадр сначала проявляется из темноты
		const int32 Side = FMath::Max(FMath::FloorToInt(Toured / TourSeconds), 0);
		const int32 Before = FMath::FloorToInt((Toured - DeltaSeconds) / TourSeconds);
		const float Middle = (Side + 0.6f) * TourSeconds;
		TourYaw = 360.f / TourSides * FMath::Min(Side, TourSides - 1);
		if (Side < TourSides && Toured >= Middle && Toured - DeltaSeconds < Middle)
		{
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("menu_%s_%03d"), *Menu->GetStage().Id, FMath::RoundToInt(TourYaw)), true, false);
		}
		if (Side == TourSides && Before < TourSides)
		{
			UE_LOG(LogUnmoored, Display, TEXT("Menu: tour done"));
		}
	}
#endif
	const float ViewYaw = GetMenuViewYaw(Sea) + OrbitDegrees * FMath::Sin(2.f * PI * Seconds / OrbitSeconds) - Menu->GetHeading() + TourYaw;
	const FTransform SeaAxes = Ocean ? Ocean->GetSeaTransform() : FTransform(FVector(0, 0, ShipHull::WaterZ));
	// Камера стоит позади точки Aim ровно на линии «Aim — луна»: что бы ни было в этой точке, за ним — лунная дорожка.
	const FVector AimAt = SeaAxes.InverseTransformPosition(Aim);
	const FVector Back = FRotator(0, ViewYaw, 0).Vector() * -BackCm;
	const FVector Eye(AimAt.X + Back.X, AimAt.Y + Back.Y, AboveCm);
	const FRotator ToShip = (AimAt - Eye).Rotation();
	const float HalfWidth = FMath::Tan(FMath::DegreesToRadians(Fov / 2));
	const float TurnRight = FMath::RadiansToDegrees(FMath::Atan((ShipAt.X - 0.5f) * 2 * HalfWidth));
	const float TurnDown = FMath::RadiansToDegrees(FMath::Atan((ShipAt.Y - 0.5f) * 2 * HalfWidth / AspectRatio));
	const float Shake = ShakeDegrees * FMath::PerlinNoise1D(Seconds * ShakeHertz);
	const FRotator Look(ToShip.Pitch + TurnDown + Shake, ToShip.Yaw - TurnRight + ShakeDegrees * FMath::PerlinNoise1D(Seconds * ShakeHertz + 31.7f),
		RollDegrees * FMath::Sin(2.f * PI * Seconds / RollSeconds));
	const FTransform Place = FTransform(Look, Eye) * SeaAxes;
	View->SetOutsideView(Place, Fov, Menu->GetStage().Dark);
	CameraPlace = Place.GetLocation();
}

void AMenuStage::ShowProps(float DeltaSeconds)
{
	const TArray<FMenuProp>& Props = Menu->GetProps();

	// Вещи: ушедшие назад прячутся, новые впереди берут свободную вещь своего вида.
	for (int32 Index = 0; Index < PropNodes.Num(); ++Index)
	{
		const int32 Cell = PropCells[Index];
		if (Cell != FreeCell && !Props.ContainsByPredicate([this, Index, Cell](const FMenuProp& Prop) { return Prop.Cell == Cell && Prop.Kind == PropKinds[Index]; }))
		{
			PropNodes[Index]->SetVisibility(false, true);
			PropCells[Index] = FreeCell;
		}
	}
	// Буй, за которым прячется существо (ближний к судну из таких), или место, где оно стоит на воде.
	const FMenuProp* Hidden = nullptr;
	const auto FromShip = [this](const FMenuProp& Prop) { return FVector2D::DistSquared(Prop.Sea, Menu->GetShipSea()); };
	for (const FMenuProp& Prop : Props)
	{
		if (Prop.Kind == MenuPropIds::Creature || (Prop.bCreature && (!Hidden || (Hidden->Kind != MenuPropIds::Creature && FromShip(Prop) < FromShip(*Hidden)))))
		{
			Hidden = &Prop;
		}
		if (Prop.Kind == MenuPropIds::Creature)
		{
			continue;  // само существо — не вещь из запаса
		}
		int32 Shown = INDEX_NONE;
		int32 Free = INDEX_NONE;
		for (int32 Index = 0; Index < PropNodes.Num(); ++Index)
		{
			if (PropKinds[Index] == Prop.Kind)
			{
				Shown = PropCells[Index] == Prop.Cell ? Index : Shown;
				Free = PropCells[Index] == FreeCell && Free == INDEX_NONE ? Index : Free;
			}
		}
		if (Shown == INDEX_NONE && Free != INDEX_NONE)
		{
			Shown = Free;
			PropCells[Shown] = Prop.Cell;
			PropNodes[Shown]->SetVisibility(true, true);
		}
		if (Shown != INDEX_NONE)
		{
			PropNodes[Shown]->SetWorldLocationAndRotation(ToWorld(Prop.Sea), FRotator(0, Prop.Yaw - Menu->GetHeading(), 0));
		}
	}

	// Существо: прячется за буем от игрока — стоит на воде по ту сторону буя от камеры — и выглядывает из-за него,
	// глядя на игрока; после «Бесконечности» стоит на воде в середине круга, по которому ходит судно.
	// К другому бую оно не перескакивает: у прежнего уходит под воду, у нового всплывает (за CreatureRiseSeconds).
	const FMenuProp* At = Props.FindByPredicate([this](const FMenuProp& Prop) { return Prop.Cell == CreatureCell; });
	if (Hidden && (!At || CreatureRise <= 0))
	{
		At = Hidden;
		if (CreatureCell != Hidden->Cell)
		{
			// Меню открылось — оно уже стоит; у следующего буя поднимается из-под воды.
			CreatureRise = Hidden->Kind == MenuPropIds::Creature || CreatureCell == MAX_int32 ? 1.f : 0.f;
			CreatureCell = Hidden->Cell;
#if !UE_BUILD_SHIPPING
			UE_LOG(LogUnmoored, Display, TEXT("Menu: the creature hides behind the buoy of cell %d, %.0f m ahead"), Hidden->Cell,
				(Hidden->Sea.X - Menu->GetShipSea().X) / 100);  // кадры проверки: судно идёт ShipSpeedCm, буй поравняется через столько
#endif
		}
	}
	const bool bCreature = At && Creature;
	if (CreatureNode->GetVisibleFlag() != bCreature)
	{
		CreatureNode->SetVisibility(bCreature, true);
	}
	if (bCreature)
	{
		const bool bStands = At->Kind == MenuPropIds::Creature;
		CreatureRise = FMath::FInterpConstantTo(CreatureRise, At == Hidden ? 1.f : 0.f, DeltaSeconds, 1.f / CreatureRiseSeconds);
		FVector Place = ToWorld(At->Sea);
		if (!bStands)
		{
			const FVector Away = (Place - CameraPlace).GetSafeNormal2D();
			Place += Away * HideCm + FVector(Away.Y, -Away.X, 0) * PeekCm;  // за буем и влево от линии взгляда
		}
		Place.Z = (Ocean ? Ocean->GetWaterZ(Place) : ShipHull::WaterZ) + StandOnWaterCm - CreatureSunkCm * (1.f - CreatureRise);
		const FVector Faces = bStands ? -Place : CameraPlace - Place;  // на судно или на игрока
		CreatureNode->SetWorldLocationAndRotation(Place, FRotator(0, Faces.Rotation().Yaw, 0));
		Creature->Pose(0, 0);
		Creature->SetLookUp(bStands ? 0.f : CreatureLookUp);
		Creature->SetFade(FMath::SmoothStep(0.f, CreatureShownAt, CreatureRise));
		Creature->Live(DeltaSeconds, 1.f);
	}
}

void AMenuStage::ShowFigure(float DeltaSeconds)
{
	const FMenuFigure Boarder = Menu->GetFigure();
	if (FigureNode->GetVisibleFlag() != Boarder.bShown)
	{
		FigureNode->SetVisibility(Boarder.bShown, true);
		if (!Boarder.bShown && Figure)
		{
			Figure->Forget();
		}
	}
	if (Boarder.bShown)
	{
		// Узел смотрит на дверь рубки; игрок — камера — у него за плечом: услышав его, он рывком поворачивает туда голову,
		// а слыша долго — разворачивается всем телом (UMonsterBody::SetAim).
		FigureNode->SetWorldLocationAndRotation(Boarder.Place, FRotator(0, Boarder.Yaw, 0));
		if (Figure)
		{
			const float ToCamera = FMath::FindDeltaAngleDegrees(Boarder.Yaw, float((CameraPlace - Boarder.Place).Rotation().Yaw));
			Figure->SetAim(ToCamera * FMath::SmoothStep(0.f, 1.f, Boarder.Turn), ToCamera);
			Figure->Follow(DeltaSeconds, Boarder.Attention, Boarder.Lean, FMath::SmoothStep(HiddenZ, ShownZ, float(Boarder.Place.Z)));
		}
		if (Menu->IsFigureWet() && Boarder.Place.Z > ShipHull::WaterZ)
		{
			Particles->Emit(TEXT("drips"), Boarder.Place + FVector(0, 0, DripZ), DripRate, DeltaSeconds);
		}
	}
	// Всплеск: он вышел из воды или ушёл в неё у борта.
	if (Menu->GetSplashCount() != SplashesSeen)
	{
		SplashesSeen = Menu->GetSplashCount();
		SplashLeft = SplashSeconds;
		SplashPoint = FVector(Boarder.Place.X, Boarder.Place.Y, ShipHull::WaterZ);
	}
	if (SplashLeft > 0)
	{
		SplashLeft -= DeltaSeconds;
		Particles->Emit(TEXT("spray"), SplashPoint, SplashRate, DeltaSeconds);
	}
}

void AMenuStage::ShowWeather()
{
	const FMenuStageData& Stage = Menu->GetStage();
	const FSeaData& Sea = GetGameInstance()->GetSubsystem<UGameData>()->GetSea();
	const float Heading = Menu->GetHeading();

	// Дождь стоит вокруг точки между камерой и судном; струи наклонены по ветру и против хода судна.
	if (Rain && RainPaint)
	{
		const bool bRain = Stage.Rain > 0;
		if (Rain->GetVisibleFlag() != bRain)
		{
			Rain->SetVisibility(bRain);
		}
		if (bRain)
		{
			const FVector2D Wind = (StormWindCm * Stage.Wind).GetRotated(-Heading);
			const FVector Fall(Wind.X - Sea.ShipSpeedCm * Menu->GetUnderway(), Wind.Y, -RainSpeedCm);
			Rain->SetWorldLocationAndRotation(FVector(CameraPlace.X / 2, CameraPlace.Y / 2, 0), FRotationMatrix::MakeFromZ(-Fall).Rotator());
			RainPaint->SetVectorParameterValue(TEXT("Fall"), FLinearColor(Fall / RainSpeedCm));
			RainPaint->SetScalarParameterValue(TEXT("Density"), Stage.Rain);
		}
	}

	// Свет луны — оттуда, где она стоит на небе: судно повернуло — блик на палубе ушёл. Свет неба — со стороны камеры.
	if (!Moon->GetVisibleFlag())
	{
		Moon->SetVisibility(true);
		SkyFill->SetVisibility(true);
	}
	Moon->SetWorldRotation((-FRotator(MoonLightElevation, Sea.MoonAzimuthDegrees - Heading, 0).Vector()).Rotation());
	Moon->SetIntensity(MoonLightLux * (1.f - Stage.Daylight));
	SkyFill->SetWorldRotation((-FRotator(SkyFillElevation, GetMenuViewYaw(Sea) + 180.f - Heading, 0).Vector()).Rotation());
	SkyFill->SetIntensity(SkyFillLux * (1.f + 4.f * Stage.Daylight));

	// Огни судна для вида снаружи горят, тускнеют и мигают вместе со светом судна; днём окна и отсветы бледнее.
	const float Lit = (Room ? Room->GetShipLight() : 0.f) * (1.f - 0.6f * Stage.Daylight);
	CabinGlow->SetIntensity(CabinGlowCandelas * Lit);
	SternWork->SetIntensity(SternWorkCandelas * Lit);
	for (int32 Index = 0; Index < WaterGlows.Num(); ++Index)
	{
		WaterGlows[Index]->SetIntensity(WaterGlowCandelas[Index] * Lit);
	}

	// Капитан виден, пока в рубке горит свет и на судне есть кому стоять (брошенное и стоящее у свай — пусты).
	const bool bCrew = Captain && Lit > 0.02f && (Stage.Ship == MenuShipIds::Sail || Stage.Ship == MenuShipIds::Loop);
	if (CaptainNode->GetVisibleFlag() != bCrew)
	{
		CaptainNode->SetVisibility(bCrew, true);
	}
	if (bCrew)
	{
		Captain->Pose(0, 0);
		Captain->SetFade(FMath::Min(Lit * 4.f, 1.f));
		Captain->Live(GetWorld()->GetDeltaSeconds(), 0.f);
	}

	// Фонарь над кормой светится, антенна радара вертится — пока на судне есть свет.
	const float Power = Room ? Room->GetShipLight() : 0.f;
	SetBasicShapeColor(SternLamp, FMath::Lerp(SternLampDark, SternLampLit, Power));
	RadarYaw = FMath::Fmod(RadarYaw + RadarDegreesPerSecond * Power * GetWorld()->GetDeltaSeconds(), 360.f);
	Radar->SetRelativeRotation(FRotator(0, RadarYaw, 0));
}
