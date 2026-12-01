#include "Bridge/StageProps.h"

#include "Bridge/Ambient.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/Ocean.h"
#include "Bridge/ShipHull.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Unmoored.h"

namespace
{
	// Модели кладёт Tools/import_sea_props.py: Content/Fab/<папка>/SM_<папка>_<номер>. Источники — в README.md.
	const TCHAR* BuoyFolder = TEXT("TGVMisterH_Harbor_Buoy");
	const TCHAR* LanternFolder = TEXT("te1ko_Harbor_Signal_Lantern");
	const TCHAR* TrawlerFolder = TEXT("JasperTobias_Trawler");
	const TCHAR* SearchlightFolder = TEXT("KWojcik_Searchlight");

	// Размеры моделей — настоящие, см: модель вписывается в свою высоту; доля под водой — сколько её высоты ниже воды
	// (ноль узла — у воды). У буя и траулера она взята из самих моделей (у буя под ним море автора, у траулера — киль).
	const float BuoyHeightCm = 533.f;
	const float BuoyUnderwater = 0.195f;
	const float BuoyLampCm = 330.f;        // фонарь буя над водой
	const float TrawlerHeightCm = 1450.f;
	const float TrawlerUnderwater = 0.176f;
	const float SearchlightHeightCm = 75.f;
	// Сигнальный огонь: железная башенка с фонарём на дощатом помосте на четырёх сваях; огонь — на этой доле башенки.
	const float LanternDeckCm = 220.f;
	const float PileDepthCm = 220.f;  // сваи уходят под воду на столько
	const float LanternTowerCm = 300.f;
	const float LanternLampShare = 0.71f;

	// Цвета: краска выцвела и потемнела в сумерках; яркий цвет светится сам (так устроен M_Shape).
	const FLinearColor BuoyRed(0.30f, 0.035f, 0.025f);
	const FLinearColor Tar(0.02f, 0.02f, 0.022f);
	const FLinearColor Iron(0.05f, 0.05f, 0.055f);
	const FLinearColor Wood(0.06f, 0.045f, 0.03f);
	const FLinearColor Hull(0.025f, 0.03f, 0.035f);
	const FLinearColor RedLight(1.f, 0.12f, 0.06f);
	const FLinearColor GreenLight(0.25f, 1.f, 0.45f);
	const FLinearColor GhostWindow(0.78f, 0.55f, 0.22f);  // тусклый свет в окнах призрака: едва тлеет
	const FLinearColor MastLight(0.95f, 0.92f, 0.8f);
	const FLinearColor BeamColor(0.98f, 0.93f, 0.8f);
	const FVector GlowSize(16, 16, 16);  // огонь поверх модели: светящийся шар в её фонаре

	// Огни: буй мигает красным, свая — зелёным; доля периода, пока огонь горит, и за сколько он разгорается и гаснет
	// (лампа, а не вспышка). Под огнём на воде — его отблеск: свет только для воды (канал освещения 1), мигает с ним.
	const float BuoyBlinkSeconds = 3.f;
	const float LanternBlinkSeconds = 4.f;
	const float BlinkOnShare = 0.3f;
	const float BlinkRampSeconds = 0.25f;
	const float WaterGlowCandelas = 60.f;
	const float WaterGlowRangeCm = 900.f;

	// На волне (AOcean::GetWaterZ): высота воды меряется в четырёх точках на Reach от середины вещи — длинное судно
	// коротких волн не замечает, буй ловит почти каждую; крен — наклон воды, умноженный на Tilt. Буй меряет воду шире
	// своего поплавка: на 2,2 м он кренился на самой короткой волне до 20° — дёргано для пятиметровой вехи.
	// Сваи и фонарь с моста стоят на дне: волну не ловят, только наклоняются вместе с морем при качке.
	const float BuoyReachCm = 150.f;
	const float BuoyTilt = 1.f;
	const float TrawlerReachCm = 700.f;
	const float FloatsamReachCm = 60.f;   // обломки и стул лежат на воде плашмя
	const float AnchoredReachCm = 200.f;
	// Обломки и стулья плывут: медленно поворачиваются и дрейфуют по ветру (AOcean::GetWindCm — туда же сносит туман).
	const float DebrisSpinDegrees = 4.f;  // в секунду
	const float ChairSpinDegrees = -6.f;
	const float DriftCmPerSecond = 10.f;

	// Прожектор призрака водит лучом по воде. Где он стоит: на рубке фигуры из базовых фигур и на крыше рубки модели
	// (её длинная сторона — вдоль Y узла, нос — к +Y).
	const FVector ShapeTrawlerLamp(0, 380, 490);
	const FVector ModelTrawlerLamp(0, 300, 760);
	const float SweepDegrees = 35.f;
	const float SweepSeconds = 14.f;
	const float BeamCandelas = 6000.f;
	const float BeamRangeCm = 6000.f;
	const float BeamConeDegrees = 9.f;
	const float BeamDownDegrees = -6.f;

	// Фонарь с моста: чугунный столб стоит на дне и поднимается над водой на StreetPoleCm, наверху кронштейн с плафоном. Мигающий гаснет
	// вразнобой: в каждом слоте горит или нет, слот не короче трети секунды (12+: не чаще трёх раз в секунду).
	const float StreetPoleCm = 520.f;
	const float StreetDepthCm = 200.f;
	const float StreetArmCm = 90.f;
	const FLinearColor StreetLight(1.f, 0.74f, 0.38f);
	const float FailSlotSeconds = 0.35f;
	const float StreetCandelas = 120.f;     // свет плафона: в тумане вокруг него ореол
	const float StreetGlowRangeCm = 1200.f;
	const float FailOffShare = 0.35f;

	// Стул из кафе и обломки: выцветшая светлая краска и выбеленное водой дерево, чтобы их было видно на тёмной воде.
	const FLinearColor ChairPaint(0.32f, 0.30f, 0.27f);
	const FLinearColor Driftwood(0.20f, 0.17f, 0.13f);
}

USeaProp::USeaProp()
{
	PrimaryComponentTick.bCanEverTick = true;
}

UStaticMeshComponent* USeaProp::AddShape(USceneComponent* Parent, const TCHAR* Shape, const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Turn)
{
	UStaticMeshComponent* Part = AddBasicShape(GetOwner(), Parent, *FString::Printf(TEXT("%s_%d"), *GetName(), Parts++), Shape, Center, Size, Color);
	if (Part)
	{
		Part->SetRelativeRotation(Turn);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);  // далеко в море: тени от ламп кабины на них не нужны
	}
	return Part;
}

bool USeaProp::AddModel(USceneComponent* Parent, const TCHAR* Folder, float HeightCm, float Underwater)
{
	TArray<UStaticMesh*> Meshes;
	for (int32 Index = 0;; ++Index)
	{
		const FString Package = FString::Printf(TEXT("/Game/Fab/%s/SM_%s_%d"), Folder, Folder, Index);
		if (!FPackageName::DoesPackageExist(Package))
		{
			break;
		}
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package))))
		{
			Meshes.Add(Mesh);
		}
	}
	if (Meshes.IsEmpty())
	{
		UE_LOG(LogUnmoored, Display, TEXT("Sea prop %s: no model, built from shapes"), Folder);
		return false;
	}

	// Вписать в свою высоту: низ — на Underwater высоты под нулём узла, середина — на оси; длинной стороной — вдоль Y
	// узла (поперёк взгляда: судно идёт боком). Модели Sketchfab приходят в своих единицах, поэтому — по высоте.
	FBox Box(ForceInit);
	for (const UStaticMesh* Mesh : Meshes)
	{
		Box += Mesh->GetBoundingBox();
	}
	const float Scale = HeightCm / FMath::Max(Box.GetSize().Z, 1.0);
	const FRotator Turn(0, Box.GetSize().X > Box.GetSize().Y ? 90 : 0, 0);
	const FVector Offset = Turn.RotateVector(-FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z) * Scale) - FVector(0, 0, HeightCm * Underwater);
	for (UStaticMesh* Mesh : Meshes)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner(), *FString::Printf(TEXT("%s_Model%d"), *GetName(), Parts++));
		Part->SetupAttachment(Parent);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetRelativeLocationAndRotation(Offset, Turn);
		Part->SetRelativeScale3D(FVector(Scale));
		Part->RegisterComponent();
	}
	return true;
}

void USeaProp::AddSearchlight(USceneComponent* Parent, const FVector& Where)
{
	Beam = NewObject<USceneComponent>(GetOwner(), *(GetName() + TEXT("_Beam")));
	Beam->SetupAttachment(Parent);
	Beam->SetRelativeLocation(Where);
	Beam->RegisterComponent();
	// Стекло фонаря смотрит вдоль X узла — туда же светит луч.
	float LensCm = 80.f;
	if (AddModel(Beam, SearchlightFolder, SearchlightHeightCm))
	{
		// Стекло модели светится само: ночью издалека виден огонь, который ведёт лучом (события вахт, 25.11).
		LensCm = SearchlightHeightCm * 0.6f;
		Lamps.Add(AddShape(Beam, TEXT("Sphere"), FVector(SearchlightHeightCm * 0.3f, 0, LensCm), FVector(90, 90, 90), BeamColor));  // крупнее стекла: огонь виден за сотню метров
	}
	else
	{
		// Тумба, вилка, барабан фонаря и стекло.
		AddShape(Beam, TEXT("Cylinder"), FVector(0, 0, 20), FVector(30, 30, 40), Iron);
		AddShape(Beam, TEXT("Cube"), FVector(0, 0, 55), FVector(12, 66, 40), Iron);
		AddShape(Beam, TEXT("Cylinder"), FVector(0, 0, 80), FVector(56, 56, 62), Iron, FRotator(90, 0, 0));
		Lamps.Add(AddShape(Beam, TEXT("Cylinder"), FVector(32, 0, 80), FVector(48, 48, 3), BeamColor, FRotator(90, 0, 0)));
	}
	BeamLight = NewObject<USpotLightComponent>(GetOwner(), *(GetName() + TEXT("_Light")));
	BeamLight->SetupAttachment(Beam);
	BeamLight->SetRelativeLocationAndRotation(FVector(40, 0, LensCm), FRotator(BeamDownDegrees, 0, 0));
	BeamLight->SetIntensityUnits(ELightUnits::Candelas);
	BeamLight->SetIntensity(BeamCandelas);
	BeamLight->SetLightColor(BeamColor);
	BeamLight->SetAttenuationRadius(BeamRangeCm);
	BeamLight->SetOuterConeAngle(BeamConeDegrees);
	BeamLight->SetInnerConeAngle(BeamConeDegrees * 0.5f);
	BeamLight->SetCastShadows(false);
	BeamLight->SetVolumetricScatteringIntensity(2.f);  // в тумане луч виден
	BeamLight->SetLightingChannels(false, true, false);  // светит на воду (канал 1), а не сквозь стены в кабину
	BeamLight->RegisterComponent();
	LampColor = BeamColor;
}

bool USeaProp::Setup(const FString& Kind)
{
	Float = NewObject<USceneComponent>(GetOwner(), *(GetName() + TEXT("_Float")));
	Float->SetupAttachment(this);
	Float->RegisterComponent();
	Ocean = Cast<AOcean>(UGameplayStatics::GetActorOfClass(this, AOcean::StaticClass()));  // режим игры создал море раньше сцены

	if (Kind.StartsWith(TEXT("buoy")))
	{
		// Красный буй: поплавок с чёрным поясом, решётчатая башенка, мигающий красный огонь и шар-топовая фигура.
		ReachCm = BuoyReachCm;
		Tilt = BuoyTilt;
		BlinkSeconds = BuoyBlinkSeconds;
		LampColor = RedLight;
		if (AddModel(Float, BuoyFolder, BuoyHeightCm, BuoyUnderwater))
		{
			Lamps.Add(AddShape(Float, TEXT("Sphere"), FVector(0, 0, BuoyLampCm), GlowSize, RedLight));
			AddWaterGlow(Lamps.Last());
			return true;
		}
		AddShape(Float, TEXT("Cylinder"), FVector(0, 0, -20), FVector(170, 170, 120), BuoyRed);
		AddShape(Float, TEXT("Cylinder"), FVector(0, 0, 32), FVector(174, 174, 16), Tar);
		AddShape(Float, TEXT("Cylinder"), FVector(0, 0, 43), FVector(120, 120, 6), Iron);
		for (int32 Leg = 0; Leg < 4; ++Leg)
		{
			const FVector Side = FRotator(0, 45 + 90 * Leg, 0).Vector();
			AddShape(Float, TEXT("Cylinder"), Side * 34 + FVector(0, 0, 140), FVector(7, 7, 196), BuoyRed, FRotator(0, 90 * Leg, 0) + FRotator(-6, 0, 0));
		}
		AddShape(Float, TEXT("Cylinder"), FVector(0, 0, 150), FVector(86, 86, 4), BuoyRed);
		AddShape(Float, TEXT("Cylinder"), FVector(0, 0, 238), FVector(62, 62, 6), Iron);
		AddShape(Float, TEXT("Cylinder"), FVector(0, 0, 252), FVector(26, 26, 18), Iron);
		Lamps.Add(AddShape(Float, TEXT("Cylinder"), FVector(0, 0, 274), FVector(22, 22, 24), RedLight));
		AddWaterGlow(Lamps.Last());
		AddShape(Float, TEXT("Cone"), FVector(0, 0, 294), FVector(30, 30, 16), Iron);
		AddShape(Float, TEXT("Sphere"), FVector(0, 0, 330), FVector(40, 40, 40), Tar);
		return true;
	}
	if (Kind.StartsWith(TEXT("lantern")))
	{
		// Сигнальный огонь: дощатый помост на четырёх просмолённых сваях, на нём — железная башенка с фонарём (модель)
		// или фонарь с зелёным стеклом под колпаком. Сваи стоят на дне: волну не ловят.
		ReachCm = AnchoredReachCm;
		Tilt = 1;
		bAnchored = true;
		BlinkSeconds = LanternBlinkSeconds;
		LampColor = GreenLight;
		for (int32 Pile = 0; Pile < 4; ++Pile)
		{
			const FVector Corner = FRotator(0, 45 + 90 * Pile, 0).Vector() * 100;
			AddShape(Float, TEXT("Cylinder"), Corner + FVector(0, 0, (LanternDeckCm - PileDepthCm) / 2), FVector(26, 26, LanternDeckCm + PileDepthCm), Wood);
			AddShape(Float, TEXT("Cylinder"), Corner, FVector(30, 30, 40), Tar);  // просмолено у воды
		}
		AddShape(Float, TEXT("Cube"), FVector(0, 0, LanternDeckCm - 6), FVector(190, 190, 12), Wood);
		USceneComponent* Deck = NewObject<USceneComponent>(GetOwner(), *(GetName() + TEXT("_Deck")));
		Deck->SetupAttachment(Float);
		Deck->SetRelativeLocation(FVector(0, 0, LanternDeckCm));
		Deck->RegisterComponent();
		if (AddModel(Deck, LanternFolder, LanternTowerCm))
		{
			Lamps.Add(AddShape(Deck, TEXT("Sphere"), FVector(0, 0, LanternTowerCm * LanternLampShare), GlowSize, GreenLight));
			AddWaterGlow(Lamps.Last());
			return true;
		}
		AddShape(Deck, TEXT("Cylinder"), FVector(0, 0, 11), FVector(36, 36, 14), Iron);
		Lamps.Add(AddShape(Deck, TEXT("Cylinder"), FVector(0, 0, 38), FVector(30, 30, 40), GreenLight));
		AddWaterGlow(Lamps.Last());
		AddShape(Deck, TEXT("Cone"), FVector(0, 0, 68), FVector(42, 42, 22), Iron);
		AddShape(Deck, TEXT("Sphere"), FVector(0, 0, 84), FVector(10, 10, 10), Iron);
		return true;
	}
	if (Kind.StartsWith(TEXT("trawler")))
	{
		// Судно-призрак: модель или тёмный корпус с острым носом (нос — к +Y узла: судно идёт боком к игроку), рубка
		// с тлеющими окнами, мачта с топовым огнём, П-образная рама на корме. На крыше рубки — прожектор.
		// Длинное и тяжёлое: поднимается и кренится только на длинных волнах.
		ReachCm = TrawlerReachCm;
		Tilt = 1;
		BlinkSeconds = 0;
		if (AddModel(Float, TrawlerFolder, TrawlerHeightCm, TrawlerUnderwater))
		{
			AddSearchlight(Float, ModelTrawlerLamp);
			LampColor = BeamColor;
			return true;
		}
		AddShape(Float, TEXT("Cube"), FVector(0, -150, 60), FVector(620, 1900, 320), Hull);
		AddShape(Float, TEXT("Cube"), FVector(0, 800, 60), FVector(440, 440, 320), Hull, FRotator(0, 45, 0));
		AddShape(Float, TEXT("Cube"), FVector(0, -150, 226), FVector(640, 1900, 12), Iron);
		AddShape(Float, TEXT("Cube"), FVector(0, 250, 360), FVector(420, 450, 260), Hull);
		Lamps.Add(AddShape(Float, TEXT("Cube"), FVector(0, 478, 410), FVector(380, 6, 50), GhostWindow));
		AddShape(Float, TEXT("Cylinder"), FVector(0, 150, 900), FVector(34, 34, 860), Iron);
		AddShape(Float, TEXT("Cube"), FVector(0, 150, 1150), FVector(380, 30, 20), Iron);
		Lamps.Add(AddShape(Float, TEXT("Sphere"), FVector(0, 150, 1340), FVector(22, 22, 22), MastLight));
		for (const float Side : { -1.f, 1.f })
		{
			AddShape(Float, TEXT("Cylinder"), FVector(Side * 240, -950, 520), FVector(30, 30, 600), Iron);
		}
		AddShape(Float, TEXT("Cube"), FVector(0, -950, 820), FVector(510, 30, 30), Iron);
		AddSearchlight(Float, ShapeTrawlerLamp);
		LampColor = GhostWindow;
		return true;
	}
	if (Kind.StartsWith(TEXT("searchlight")))
	{
		AddSearchlight(Float, FVector::ZeroVector);
		return true;
	}
	if (Kind.StartsWith(TEXT("streetlamp")))
	{
		// Фонарь с моста посреди моря: столб уходит под воду, у воды постамент, наверху на кронштейне плафон
		// с тёплым светом (кронштейн вдоль Y узла, поперёк взгляда). Стоит на дне: волну не ловит. streetlamp_blink
		// мигает, у streetlamp_dead лампа уже не горит.
		ReachCm = AnchoredReachCm;
		Tilt = 1;
		bAnchored = true;
		bFailing = Kind.Contains(TEXT("blink"));
		LampColor = Kind.Contains(TEXT("dead")) ? StreetLight * 0.06f : StreetLight;
		AddShape(Float, TEXT("Cylinder"), FVector(0, 0, (StreetPoleCm - StreetDepthCm) / 2), FVector(18, 18, StreetPoleCm + StreetDepthCm), Iron);
		AddShape(Float, TEXT("Cylinder"), FVector(0, 0, 30), FVector(32, 32, 60), Iron);
		AddShape(Float, TEXT("Cube"), FVector(0, StreetArmCm / 2, StreetPoleCm - 8), FVector(10, StreetArmCm, 10), Iron);
		AddShape(Float, TEXT("Cylinder"), FVector(0, StreetArmCm, StreetPoleCm - 24), FVector(8, 8, 30), Iron);
		AddShape(Float, TEXT("Cone"), FVector(0, StreetArmCm, StreetPoleCm - 50), FVector(58, 58, 26), Iron);
		Lamps.Add(AddShape(Float, TEXT("Sphere"), FVector(0, StreetArmCm, StreetPoleCm - 66), FVector(30, 30, 22), LampColor));
		if (!Kind.Contains(TEXT("dead")))
		{
			Glow = NewObject<UPointLightComponent>(GetOwner(), *(GetName() + TEXT("_Glow")));
			Glow->SetupAttachment(Float);
			Glow->SetRelativeLocation(FVector(0, StreetArmCm, StreetPoleCm - 80));
			Glow->SetIntensityUnits(ELightUnits::Candelas);
			Glow->SetIntensity(StreetCandelas);
			Glow->SetLightColor(StreetLight);
			Glow->SetAttenuationRadius(StreetGlowRangeCm);
			Glow->SetCastShadows(false);
			Glow->SetVolumetricScatteringIntensity(2.5f);
			Glow->RegisterComponent();
		}
		return true;
	}
	if (Kind.StartsWith(TEXT("debris")))
	{
		// Обломки: разбитый ящик и доски вразброс, почти вровень с водой; лежат на волне, медленно поворачиваются и дрейфуют.
		ReachCm = FloatsamReachCm;
		Tilt = 1;
		SpinDegreesPerSecond = DebrisSpinDegrees;
		bDrift = true;
		AddShape(Float, TEXT("Cube"), FVector(0, 0, 10), FVector(120, 90, 70), Driftwood, FRotator(8, 20, 5));
		AddShape(Float, TEXT("Cube"), FVector(30, 170, 2), FVector(30, 320, 10), Driftwood, FRotator(0, 15, 3));
		AddShape(Float, TEXT("Cube"), FVector(-70, -160, 2), FVector(26, 280, 10), Driftwood, FRotator(0, -25, -4));
		AddShape(Float, TEXT("Cube"), FVector(110, -50, 4), FVector(22, 200, 10), Driftwood, FRotator(0, 70, 2));
		return true;
	}
	if (Kind.StartsWith(TEXT("chair")))
	{
		// Стул из кафе плывёт вверх ногами: сиденье вровень с водой, ножки торчат вверх, спинка под водой. Лежит на волне,
		// поворачивается и дрейфует; второй стул вертится в другую сторону.
		ReachCm = FloatsamReachCm;
		Tilt = 1;
		SpinDegreesPerSecond = Kind == TEXT("chair") ? ChairSpinDegrees : -0.7f * ChairSpinDegrees;
		bDrift = true;
		USceneComponent* Flipped = NewObject<USceneComponent>(GetOwner(), *(GetName() + TEXT("_Flipped")));
		Flipped->SetupAttachment(Float);
		Flipped->SetRelativeLocationAndRotation(FVector(0, 0, 48), FRotator(0, 0, 180));
		Flipped->RegisterComponent();
		AddShape(Flipped, TEXT("Cylinder"), FVector(0, 0, 48), FVector(50, 50, 6), ChairPaint);
		for (int32 Leg = 0; Leg < 4; ++Leg)
		{
			const FVector Corner = FRotator(0, 45 + 90 * Leg, 0).Vector() * 20;
			AddShape(Flipped, TEXT("Cylinder"), Corner + FVector(0, 0, 24), FVector(6, 6, 48), ChairPaint);
		}
		AddShape(Flipped, TEXT("Cube"), FVector(-22, 0, 76), FVector(5, 44, 46), ChairPaint, FRotator(-8, 0, 0));
		return true;
	}
	return false;
}

void USeaProp::AddWaterGlow(const UStaticMeshComponent* Lamp)
{
	if (!Lamp)
	{
		return;
	}
	WaterGlow = NewObject<UPointLightComponent>(GetOwner(), *(GetName() + TEXT("_WaterGlow")));
	WaterGlow->SetupAttachment(Lamp->GetAttachParent());
	WaterGlow->SetRelativeLocation(Lamp->GetRelativeLocation());
	WaterGlow->SetIntensityUnits(ELightUnits::Candelas);
	WaterGlow->SetIntensity(0);
	WaterGlow->SetLightColor(LampColor);
	WaterGlow->SetAttenuationRadius(WaterGlowRangeCm);
	WaterGlow->SetCastShadows(false);
	WaterGlow->SetLightingChannels(false, true, false);  // только вода (канал 1, см. AOcean): сама вещь и кабина его не видят
	WaterGlow->RegisterComponent();
}

void USeaProp::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsVisible())
	{
		Time = 0;  // показали снова — дрейф и поворот начинаются заново, с места сцены
		return;
	}
	Time += DeltaTime;

	// На волне: подъём, дифферент и крен — по высоте воды вокруг (FloatOnWater); вещь на дне — только по наклону моря.
	// Обломки ещё поворачиваются и дрейфуют по ветру. Узел вещи — у воды, его ставит сцена (AStage); масштаб фигуры
	// (стулья крупнее) на высоту воды не влияет: подъём делится на него.
	const FTransform& Here = GetComponentTransform();
	const float Spin = SpinDegreesPerSecond * Time;
	const FVector Shift = bDrift ? Here.InverseTransformVector(AOcean::GetWindCm().GetSafeNormal2D() * DriftCmPerSecond * Time) : FVector::ZeroVector;
	FFloatPose Pose;
	if (Ocean && ReachCm > 0)
	{
		const FVector Middle = Here.TransformPosition(Shift);
		const FQuat Facing = Here.GetRotation() * FRotator(0, Spin, 0).Quaternion();
		const auto Water = [&](float X, float Y)
		{
			return Ocean->GetWaterZ(Middle + Facing.RotateVector(FVector(X, Y, 0)), !bAnchored) - ShipHull::WaterZ;
		};
		Pose = FloatOnWater(Water(ReachCm, 0), Water(-ReachCm, 0), Water(0, -ReachCm), Water(0, ReachCm), ReachCm, Tilt);
	}
	Float->SetRelativeLocationAndRotation(Shift + FVector(0, 0, Pose.Heave / FMath::Max(Here.GetScale3D().Z, 0.01)),
		FRotator(Pose.PitchDegrees, Spin, Pose.RollDegrees));

	if (bFailing)
	{
		// Лампа доживает своё: в каждом слоте горит или нет, вразнобой, но одинаково при каждом показе.
		const int32 Slot = FMath::FloorToInt32(Time / FailSlotSeconds);
		const bool bOn = FMath::Frac(FMath::Sin(Slot * 12.9898f) * 43758.5453f) > FailOffShare;
		for (UStaticMeshComponent* Lamp : Lamps)
		{
			SetBasicShapeColor(Lamp, bOn ? LampColor : LampColor * 0.08f);
		}
		if (Glow)
		{
			Glow->SetIntensity(bOn ? StreetCandelas : 0.f);
		}
	}
	else if (BlinkSeconds > 0)
	{
		// Огонь разгорается и гаснет, как лампа, а не вспыхивает; отблеск на воде — вместе с ним.
		const float Share = BlinkShare(Time, BlinkSeconds, BlinkOnShare, BlinkRampSeconds);
		for (UStaticMeshComponent* Lamp : Lamps)
		{
			SetBasicShapeColor(Lamp, LampColor * FMath::Lerp(0.08f, 1.f, Share));
		}
		if (WaterGlow)
		{
			WaterGlow->SetIntensity(WaterGlowCandelas * Share);
		}
	}
	if (Beam)
	{
		Beam->SetRelativeRotation(FRotator(0, SweepDegrees * FMath::Sin(2.f * PI * Time / SweepSeconds), 0));
	}
}
