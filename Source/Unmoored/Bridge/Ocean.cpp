#include "Bridge/Ocean.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/PhaseLight.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture.h"
#include "Cutscene/CutsceneSystem.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Menu/MenuVoyage.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Сетка воды: лучи из центра кабины и кольца между ними. Каждое кольцо дальше прежнего во столько раз,
	// чтобы клетки оставались почти квадратными: у борта — 7 см, у края — 37 м, где волн уже не видно за мглой.
	const int32 RingSegments = 256;
	const float InnerRadiusCm = 300.f;     // ближе — под кабиной, этого не видно
	const float OuterRadiusCm = 150000.f;  // полтора километра
	const float SkySizeCm = 400000.f;      // небо — сфера вокруг воды

	// Материалы собирает Tools/create_materials.py.
	const TCHAR* WaterMaterialPath = TEXT("/Game/Surfaces/M_Ocean.M_Ocean");
	const TCHAR* SkyMaterialPath = TEXT("/Game/Surfaces/M_Sky.M_Sky");

	// Туман из наборов Fab, их кладёт Tools/import_fog.py.
	const TCHAR* FogAreaMaterialPath = TEXT("/Game/FogArea/Materials/Base/MI_FogArea_Box.MI_FogArea_Box");
	const TCHAR* FogCardMaterialPath = TEXT("/Game/NiagaraExamples/Materials/MasterMaterials/M_FogBankCard.M_FogBankCard");
	const TCHAR* FogCardTextures[] = { TEXT("Seed0"), TEXT("Whisps_Seed0"), TEXT("Seed1"), TEXT("Whisps_Seed1"), TEXT("Seed2"), TEXT("Whisps_Seed2") };
	const float FogAreaHeightCm = 800.f;            // клочья лежат на воде слоем такой высоты
	const float FogCardRangeCm = 2000.f;            // карточки стоят в квадрате ±20 м вокруг судна: дальше их съедает туман
	const float FogCardNearCm = 500.f;              // и не ближе 5 м
	const FVector FogCardSizeCm(2000.f, 700.f, 1);  // ширина и высота карточки
	const float FogCardSinkCm = 200.f;              // низ карточки под водой: край тумана мягко уходит в воду
	const FVector FogWindCm(36.f, 48.f, 0);         // туман сносит ветром, см в секунду

	const float FogFadeSpeed = 0.25f;   // туман проступает за несколько секунд
	const float UnderwaySpeed = 0.2f;   // ход набирается и сбавляется за пять секунд
	const float MistHeightFalloff = 0.2f;  // мгла лежит над водой и редеет вверх: небо над горизонтом видно
	const float MenuMistStartCm = 2600.f;  // главное меню: камера в 35 м от судна, мгла ложится за ним

	// Направление в осях кабины по углу от носа (минус — влево) и высоте над горизонтом.
	FVector Direction(float AzimuthDegrees, float ElevationDegrees)
	{
		return FRotator(ElevationDegrees, AzimuthDegrees, 0).Vector();
	}

	// Небо и вода делят параметры неба: вода отражает то же небо, что видно над горизонтом.
	void SetSkyParameters(UMaterialInstanceDynamic* Paint, const FSeaData& Sea, float Brightness)
	{
		Paint->SetVectorParameterValue(TEXT("SkyZenith"), Sea.SkyZenithColor);
		Paint->SetVectorParameterValue(TEXT("SkyHorizon"), Sea.SkyHorizonColor);
		Paint->SetScalarParameterValue(TEXT("Clouds"), Sea.Clouds);
		Paint->SetVectorParameterValue(TEXT("MoonDirection"), Direction(Sea.MoonAzimuthDegrees, Sea.MoonElevationDegrees));
		Paint->SetVectorParameterValue(TEXT("MoonColor"), Sea.MoonColor);
		Paint->SetScalarParameterValue(TEXT("Brightness"), Brightness);
	}
}

AOcean::AOcean()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Sea"));

	Swell = CreateDefaultSubobject<USceneComponent>(TEXT("Swell"));
	Swell->SetupAttachment(RootComponent);

	Water = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Water"));
	Water->SetupAttachment(Swell);
	Water->SetCastShadow(false);
	Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Вода — в своём канале освещения: её освещают только огни, которые светят на неё нарочно (палубный огонь, прожектор),
	// а не лампы кабины и отсветы окон.
	Water->LightingChannels.bChannel0 = false;
	Water->LightingChannels.bChannel1 = true;

	Mist = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Mist"));
	Mist->SetupAttachment(RootComponent);
}

void AOcean::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const FSeaData& Sea = Data->GetSea();
	const float Brightness = Data->GetLook().SeaBrightness;
	Swell->SetRelativeLocation(FVector(0, 0, Sea.LevelCm));
	Mist->SetRelativeLocation(FVector(0, 0, Sea.LevelCm));
	Mist->SetFogHeightFalloff(MistHeightFalloff);
	Mist->SetStartDistance(Sea.FogStartCm);

	// Объёмный туман: в нём виден свет палубного огня. Включает его Tick и только в тумане.
	Mist->SetVolumetricFogDistance(Sea.FogVolumetricCm);
	Mist->SetVolumetricFogStartDistance(Sea.FogStartCm);
	Mist->SetVolumetricFogAlbedo(FLinearColor(Sea.FogAlbedo, Sea.FogAlbedo, Sea.FogAlbedo).ToFColor(true));
	UMaterialInterface* FogAreaMaterial = Sea.FogAreaDensity > 0 ? LoadObject<UMaterialInterface>(nullptr, FogAreaMaterialPath) : nullptr;
	UStaticMeshComponent* FogArea = FogAreaMaterial ? AddBasicShape(this, RootComponent, TEXT("FogArea"), TEXT("Cube"),
		FVector(0, 0, Sea.LevelCm + FogAreaHeightCm / 2), FVector(2 * Sea.FogVolumetricCm, 2 * Sea.FogVolumetricCm, FogAreaHeightCm), FLinearColor::Black) : nullptr;
	if (FogArea)
	{
		FogArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // огромная коробка вокруг кабины не должна ловить щелчки
		FogArea->SetCastShadow(false);
		FogAreaPaint = FogArea->CreateAndSetMaterialInstanceDynamicFromMaterial(0, FogAreaMaterial);
		FogAreaPaint->SetVectorParameterValue(TEXT("Emissive Color"), Sea.FogGlow);
	}

	UMaterialInterface* FogCardMaterial = Sea.FogCards > 0 ? LoadObject<UMaterialInterface>(nullptr, FogCardMaterialPath) : nullptr;
	FRandomStream Random(Sea.FogCards);
	for (int32 Index = 0; FogCardMaterial && Index < Sea.FogCards; ++Index)
	{
		FVector Spot(0, 0, FogCardSizeCm.Y / 2 - FogCardSinkCm);
		while (Spot.Size2D() < FogCardNearCm)
		{
			Spot.X = Random.FRandRange(-FogCardRangeCm, FogCardRangeCm);
			Spot.Y = Random.FRandRange(-FogCardRangeCm, FogCardRangeCm);
		}
		UStaticMeshComponent* Card = AddBasicShape(this, Swell, *FString::Printf(TEXT("FogCard%d"), Index), TEXT("Plane"), Spot, FogCardSizeCm, FLinearColor::Black);
		if (!Card)
		{
			break;
		}
		Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Card->SetCastShadow(false);
		Card->SetVisibility(false);
		UMaterialInstanceDynamic* Paint = Card->CreateAndSetMaterialInstanceDynamicFromMaterial(0, FogCardMaterial);
		Paint->SetVectorParameterValue(TEXT("Base Color"), Sea.FogCardColor);
		const FString Texture = FString::Printf(TEXT("/Game/NiagaraExamples/FX_Fog/T_FogBank_%s_NNOO.T_FogBank_%s_NNOO"),
			FogCardTextures[Index % UE_ARRAY_COUNT(FogCardTextures)], FogCardTextures[Index % UE_ARRAY_COUNT(FogCardTextures)]);
		Paint->SetTextureParameterValue(TEXT("Normal/AO/Opacity Texture"), LoadObject<UTexture>(nullptr, *Texture));
		FogCards.Add(Card);
		FogCardPaints.Add(Paint);
		FogCardSpots.Add(Spot);
	}

	// Сетка воды: вершины по кольцам, между соседними кольцами — по два треугольника на клетку.
	// Треугольник обходит вершины против часовой стрелки, если смотреть сверху: так движок видит его лицевую сторону.
	const float Growth = 1.f + 2.f * PI / RingSegments;
	TArray<FVector> Vertices;
	for (float Radius = InnerRadiusCm; Radius < OuterRadiusCm; Radius *= Growth)
	{
		for (int32 Segment = 0; Segment < RingSegments; ++Segment)
		{
			const float Angle = 2.f * PI * Segment / RingSegments;
			Vertices.Add(FVector(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), 0));
		}
	}
	TArray<int32> Triangles;
	const int32 Rings = Vertices.Num() / RingSegments;
	for (int32 Ring = 0; Ring + 1 < Rings; ++Ring)
	{
		for (int32 Segment = 0; Segment < RingSegments; ++Segment)
		{
			const int32 A = Ring * RingSegments + Segment;
			const int32 B = Ring * RingSegments + (Segment + 1) % RingSegments;
			Triangles.Append({ A, B, A + RingSegments, B, B + RingSegments, A + RingSegments });
		}
	}
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, Vertices.Num());
	Water->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, {}, {}, {}, false);

	// Волны, цвет воды и пена — параметры материала воды; небо — материал на большой сфере.
	UMaterialInterface* WaterMaterial = LoadObject<UMaterialInterface>(nullptr, WaterMaterialPath);
	UMaterialInterface* SkyMaterial = LoadObject<UMaterialInterface>(nullptr, SkyMaterialPath);
	if (!WaterMaterial || !SkyMaterial)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Sea view stays dark: material %s or %s was not found"), WaterMaterialPath, SkyMaterialPath);
		Water->SetVisibility(false);
		return;
	}

	WaterPaint = Water->CreateAndSetMaterialInstanceDynamicFromMaterial(0, WaterMaterial);
	for (int32 Index = 0; Index < Sea.Waves.Num(); ++Index)
	{
		const FSeaWaveData& Wave = Sea.Waves[Index];
		WaterPaint->SetVectorParameterValue(*FString::Printf(TEXT("Wave%d"), Index),
			FLinearColor(Wave.DirectionDegrees, Wave.LengthCm, Wave.HeightCm, Wave.Sharpness));
	}
	WaterPaint->SetVectorParameterValue(TEXT("Ripple"), FLinearColor(Sea.RippleLengthCm, Sea.RippleStrength, Sea.WaveFadeCm, Sea.Whitecaps));
	WaterPaint->SetVectorParameterValue(TEXT("WaterColor"), Sea.WaterColor);
	WaterPaint->SetVectorParameterValue(TEXT("CrestColor"), Sea.CrestColor);
	WaterPaint->SetVectorParameterValue(TEXT("FoamColor"), Sea.FoamColor);
	WaterPaint->SetScalarParameterValue(TEXT("MoonGlint"), Sea.MoonGlint);
	WaterPaint->SetScalarParameterValue(TEXT("WakeSlope"), FMath::Tan(FMath::DegreesToRadians(Sea.WakeAngleDegrees)));
	SetSkyParameters(WaterPaint, Sea, Brightness);

	UStaticMeshComponent* Sky = AddBasicShape(this, Swell, TEXT("Sky"), TEXT("Sphere"), FVector::ZeroVector, FVector(SkySizeCm), FLinearColor::Black);
	if (Sky)
	{
		Sky->SetCastShadow(false);
		Sky->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SkyPaint = Sky->CreateAndSetMaterialInstanceDynamicFromMaterial(0, SkyMaterial);
		SetSkyParameters(SkyPaint, Sea, Brightness);
	}
}

FVector AOcean::GetWindCm()
{
	return FogWindCm;
}

FTransform AOcean::GetSeaTransform() const
{
	return Swell->GetComponentTransform();
}

float AOcean::GetWaterZ(const FVector& Point, bool bWaves) const
{
	// Как WAVES в Tools/create_materials.py: точка в осях моря (Swell, с качкой; судно повёрнуто на курс и прошло
	// свой путь), у каждой волны — синус по фазе, амплитуда — половина высоты, к горизонту волны сглаживаются.
	const FSeaData& Sea = GetGameInstance()->GetSubsystem<UGameData>()->GetSea();
	const FTransform& Axes = Swell->GetComponentTransform();
	const FVector Local = Axes.InverseTransformPosition(Point);
	const FVector2D Moved = FVector2D(Local.X, Local.Y).GetRotated(HeadingDegrees) + Travel;
	const float Fade = FMath::Clamp(1.f - float(FVector2D(Local.X, Local.Y).Size()) / FMath::Max(Sea.WaveFadeCm, 1.f), 0.f, 1.f);
	const float Time = GetWorld()->GetTimeSeconds();
	float Height = 0;
	for (const FSeaWaveData& Wave : Sea.Waves)
	{
		const float K = 2.f * PI / FMath::Max(Wave.LengthCm, 1.f);
		const float Speed = FMath::Sqrt(980.f / K);  // глубокая вода
		const FVector2D Along(FMath::Cos(FMath::DegreesToRadians(Wave.DirectionDegrees)), FMath::Sin(FMath::DegreesToRadians(Wave.DirectionDegrees)));
		Height += Wave.HeightCm * 0.5f * Fade * FMath::Sin(K * (float(FVector2D::DotProduct(Along, Moved)) - Speed * Time));
	}
	return float(Axes.TransformPosition(FVector(Local.X, Local.Y, bWaves ? Height : 0.f)).Z);
}

void AOcean::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FSeaData& Sea = GetGameInstance()->GetSubsystem<UGameData>()->GetSea();

	// Качка: два медленных синуса — с борта на борт и с носа на корму. Качаются вода и небо, кабина стоит.
	const float Seconds = GetWorld()->GetTimeSeconds();
	Swell->SetRelativeRotation(FRotator(
		Sea.PitchDegrees * FMath::Sin(2.f * PI * Seconds / Sea.PitchSeconds), 0,
		Sea.RollDegrees * FMath::Sin(2.f * PI * Seconds / Sea.RollSeconds)));

	// Небо и вода по дневному свету (сумерки и рассвет — сцены между вахтами), закату и рассвету финала: меняются только
	// тогда, когда меняются эти доли. Мгла у горизонта днём серая, ночью тёмная, в закат тлеет.
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	const float Daylight = Cutscene->GetDaylight();
	const float Dusk = Cutscene->GetDuskShare();
	const float Dawn = Cutscene->GetDawnShare();
	if (Daylight != DaylightShown || Dusk != DuskShown || Dawn != DawnShown)
	{
		DaylightShown = Daylight;
		DuskShown = Dusk;
		DawnShown = Dawn;
		const FSkyMix Sky = MixSky(Sea, Daylight, Dusk, Dawn);
		MistShown = Sky.Mist;
		for (UMaterialInstanceDynamic* Paint : { WaterPaint.Get(), SkyPaint.Get() })
		{
			if (Paint)
			{
				Paint->SetVectorParameterValue(TEXT("SkyZenith"), Sky.Zenith);
				Paint->SetVectorParameterValue(TEXT("SkyHorizon"), Sky.Horizon);
				Paint->SetVectorParameterValue(TEXT("MoonColor"), Sky.Moon);
				Paint->SetScalarParameterValue(TEXT("Brightness"), GetGameInstance()->GetSubsystem<UGameData>()->GetLook().SeaBrightness * Sky.Brightness);
			}
		}
	}

	// Главное меню — вид снаружи: мгла ложится за судном, её плотность — по этапу меню.
	const UMenuVoyage* Menu = GetWorld()->GetSubsystem<UMenuVoyage>();
	const bool bMenu = Menu && Menu->IsShown();
	if (bMenu != bMenuShown)
	{
		bMenuShown = bMenu;
		Mist->SetStartDistance(bMenu ? MenuMistStartCm : Sea.FogStartCm);
	}

	// Туман второй вахты: мгла густеет, светлеет и закрывает вид из окон за несколько секунд.
	FogShown = FMath::FInterpConstantTo(FogShown, Ship->IsFog() ? 1.f : 0.f, DeltaSeconds, FogFadeSpeed);
	Mist->SetFogDensity(FMath::Lerp(bMenu ? Menu->GetStage().Mist : Sea.MistDensity, Sea.FogDensity, FogShown));
	Mist->SetFogInscatteringColor(FMath::Lerp(MistShown, Sea.FogColor, FogShown));
	const bool bVolumetric = Sea.FogVolumetricCm > 0 && FogShown > 0;
	if (Mist->bEnableVolumetricFog != bVolumetric)
	{
		Mist->SetVolumetricFog(bVolumetric);
	}
	if (bVolumetric)
	{
		Mist->SetVolumetricFogEmissive(Sea.FogGlow * FogShown);
	}
	if (FogAreaPaint)
	{
		FogAreaPaint->SetScalarParameterValue(TEXT("Density"), Sea.FogAreaDensity * FogShown);
	}

	// Ход: вода уходит назад вдоль борта, от носа расходится пена. В главном меню судно идёт по кривой: где оно
	// в осях моря и куда смотрит нос, считает UMenuVoyage; в игре оно идёт прямо.
	if (bMenu)
	{
		Underway = Menu->GetUnderway();
		Travel = Menu->GetShipSea();
		HeadingDegrees = Menu->GetHeading();
	}
	else
	{
		Underway = FMath::FInterpConstantTo(Underway, Director->IsMoving() ? 1.f : 0.f, DeltaSeconds, UnderwaySpeed);
		TravelCm += Sea.ShipSpeedCm * Underway * DeltaSeconds;
		Travel = FVector2D(TravelCm, 0);
		HeadingDegrees = 0;
	}
	// Луна стоит в осях моря: судно повернуло — на небе и в отражении она ушла в другую сторону.
	if (HeadingDegrees != MoonHeading)
	{
		MoonHeading = HeadingDegrees;
		for (UMaterialInstanceDynamic* Paint : { WaterPaint.Get(), SkyPaint.Get() })
		{
			if (Paint)
			{
				Paint->SetVectorParameterValue(TEXT("MoonDirection"), Direction(Sea.MoonAzimuthDegrees - HeadingDegrees, Sea.MoonElevationDegrees));
			}
		}
	}

	// Карточки тумана сносит ветром, на ходу они уходят назад; ушедшая за край квадрата появляется с другой стороны.
	// Каждая повёрнута лицом к кабине: игрок стоит в её центре.
	const FVector Shift = FogWindCm * Seconds - FVector(TravelCm, 0, 0);
	for (int32 Index = 0; Index < FogCards.Num(); ++Index)
	{
		FVector Spot = FogCardSpots[Index] + Shift;
		Spot.X = FMath::Wrap(Spot.X, -double(FogCardRangeCm), double(FogCardRangeCm));
		Spot.Y = FMath::Wrap(Spot.Y, -double(FogCardRangeCm), double(FogCardRangeCm));
		const FVector ToCabin = FVector(-Spot.X, -Spot.Y, 0).GetSafeNormal();
		FogCards[Index]->SetRelativeLocationAndRotation(Spot, FRotationMatrix::MakeFromZY(ToCabin, FVector::UpVector).Rotator());
		FogCards[Index]->SetVisibility(FogShown > 0);
		// Ближняя карточка тает: она проходит рядом с кабиной.
		const float Near = FMath::SmoothStep(FogCardNearCm * 0.5f, FogCardNearCm, float(Spot.Size2D()));
		FogCardPaints[Index]->SetScalarParameterValue(TEXT("Opacity Gain"), Sea.FogCardOpacity * FogShown * Near);
	}
	if (WaterPaint)
	{
		WaterPaint->SetScalarParameterValue(TEXT("Travel"), Travel.X);
		WaterPaint->SetScalarParameterValue(TEXT("TravelSide"), Travel.Y);
		WaterPaint->SetScalarParameterValue(TEXT("Heading"), HeadingDegrees);
		WaterPaint->SetScalarParameterValue(TEXT("Wake"), Underway);

		// Морская карта на воде — только в главном меню: изобаты, глубины, роза ветров и золотой пунктир курса,
		// по которому идёт судно (или круга). Подписи повёрнуты «верхом» от камеры меню.
		WaterPaint->SetScalarParameterValue(TEXT("Chart"), bMenu && Menu->IsChartShown() ? 1.f : 0.f);
		if (bMenu)
		{
			const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
			const FMenuData& Chart = Data->GetMenu();
			FLinearColor Course = Data->GetLook().ChartCourseColor;
			Course.A = Menu->IsCourseShown() ? 1.f : 0.f;
			const FVector Up = FRotator(0, GetMenuViewYaw(Sea), 0).Vector();
			WaterPaint->SetVectorParameterValue(TEXT("ChartInk"), Data->GetLook().ChartInkColor);
			WaterPaint->SetVectorParameterValue(TEXT("CourseColor"), Course);
			WaterPaint->SetVectorParameterValue(TEXT("CourseA"), FLinearColor(Chart.SwingACm, Chart.LengthACm, Chart.SwingBCm, Chart.LengthBCm));
			WaterPaint->SetScalarParameterValue(TEXT("AheadCm"), Menu->GetCourseAhead());
			WaterPaint->SetVectorParameterValue(TEXT("Loop"), FLinearColor(Menu->GetLoopCenter().X, Menu->GetLoopCenter().Y, Chart.LoopRadiusCm, Menu->IsLoop() ? 1.f : 0.f));
			WaterPaint->SetVectorParameterValue(TEXT("ChartUp"), FLinearColor(Up.X, Up.Y, 0));
		}
	}
}
