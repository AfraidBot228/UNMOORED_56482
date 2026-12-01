#include "Bridge/BridgeWindow.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/PhaseLight.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"
#include "Cutscene/CutsceneSystem.h"
#include "Upgrades/UpgradeSystem.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Координаты поста: X — к стене окна, Y — вправо, Z — вверх. Проём в стене (BridgeParts в BridgeRoom.cpp) — от Y = -150
	// до 150 и от Z = 100 до 189, стена — от X = 190 до 200. Проём поделён на три клетки, в каждой — стекло в своей раме.
	const double WallFaceX = 190;
	const double WallDepthCm = 10;
	const double GlassDepthCm = 5;                    // стекло — посередине толщины стены
	const double CellCentersY[] = { -100, 0, 100 };
	const double CellCenterZ = 144.5;
	const FVector2D CellHalf(50, 44.5);               // половины ширины и высоты клетки
	const double FrameWidthCm = 5;                    // рама — от края клетки до стекла: между стёклами 10 см стали
	const FVector2D GlassHalf = CellHalf - FVector2D(FrameWidthCm);
	const double FrameCrownCm = 1.2;                  // рама выпуклая: середина выше краёв на столько
	const double CornerRadiusCm = 9;                  // скругление углов стекла; у рамы радиус больше на её ширину
	const int32 CornerSteps = 8;                      // отрезков на скругление одного угла
	const int32 CrownSteps = 8;                       // отрезков на выпуклый профиль рамы
	const double BoltSpacingCm = 14;                  // болты по гребню рамы — примерно через столько
	const double BoltRadiusCm = 1.0;
	const double BoltHeightCm = 0.8;
	const int32 BoltSides = 6;                        // головка шестигранная
	const FLinearColor FrameColor(0.10f, 0.13f, 0.13f);  // если не нашёлся скан краски
	const TCHAR* FramePart = TEXT("WindowFrame");     // имя рамы в surfaces.json
	const TCHAR* GlassMaterialPath = TEXT("/Game/Surfaces/M_Glass.M_Glass");  // его создаёт Tools/create_materials.py

	// Щётка очистителя: снаружи стекла, ось у нижней кромки посередине. На стоянке щётка лежит влево вдоль кромки,
	// за проход поднимается через верх к правой кромке и возвращается. Размеры — см, в осях оси щётки.
	// Ось щётки — на нижней раме под стеклом.
	const double WiperX = WallFaceX + GlassDepthCm + 1.5;
	const double WiperPivotZ = CellCenterZ - GlassHalf.Y - FrameWidthCm / 2;
	const FVector WiperArmCenter(0, -20, 0);
	const FVector WiperArmSize(0.6, 40, 0.8);
	const FVector WiperBladeCenter(-1, -24, 0);       // резинка ближе к стеклу, чем поводок
	const FVector WiperBladeSize(1, 32, 1.6);
	const FVector WiperHubSize(3, 3, 3);
	const FLinearColor WiperArmColor(0.05f, 0.055f, 0.06f);
	const FLinearColor WiperBladeColor(0.015f, 0.015f, 0.015f);

	// Контур скруглённого прямоугольника: по CornerSteps + 1 точке на каждый угол, углы — против часовой стрелки
	// от правого верхнего. Знаки углов по Y и Z:
	const FVector2D CornerSigns[4] = { { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
	const int32 LoopPoints = 4 * (CornerSteps + 1);

	// Точка контура вокруг середины стекла: Half — половины сторон, Radius — радиус углов (0 — прямые углы).
	// Outward — направление от стекла наружу в этой точке.
	FVector2D LoopPoint(const FVector2D& Half, double Radius, int32 Index, FVector2D& Outward)
	{
		const int32 Corner = Index / (CornerSteps + 1);
		const double Angle = HALF_PI * (Corner + double(Index % (CornerSteps + 1)) / CornerSteps);
		Outward = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
		return CornerSigns[Corner] * (Half - FVector2D(Radius)) + Outward * Radius;
	}

	struct FMeshData
	{
		TArray<FVector> Vertices;
		TArray<FVector> Normals;
		TArray<int32> Triangles;
		TArray<FVector2D> Pane;     // у стекла: см от его середины, x — вправо, y — вниз (грязь гуще у кромок)
		TArray<FVector2D> Pattern;  // у стекла: см по всему окну — узоры грязи и капель не повторяются от стекла к стеклу
		TArray<FProcMeshTangent> Tangents;

		int32 Add(const FVector& Vertex, const FVector& Normal)
		{
			Vertices.Add(Vertex);
			Normals.Add(Normal);
			return Vertices.Num() - 1;
		}

		// Треугольник лицевой, если со стороны нормали его вершины идут по часовой стрелке (оси движка левые):
		// векторное произведение рёбер тогда смотрит против нормали. Нужный порядок вершин выбирается здесь сам.
		void AddTriangle(int32 A, int32 B, int32 C)
		{
			const FVector Cross = FVector::CrossProduct(Vertices[B] - Vertices[A], Vertices[C] - Vertices[A]);
			const bool bFlip = FVector::DotProduct(Cross, Normals[A] + Normals[B] + Normals[C]) > 0;
			Triangles.Append({ A, bFlip ? C : B, bFlip ? B : C });
		}
	};

	// Точка профиля рамы. Offset — на сколько сантиметров наружу от края стекла, Depth — от плоскости стены вглубь
	// (минус — к игроку), Radius — радиус углов контура. Normal: X — наружу от стекла, Y — вдоль оси X поста.
	struct FProfilePoint
	{
		double Offset;
		double Depth;
		double Radius;
		FVector2D Normal;
	};

	// Полоса рамы вокруг стекла между двумя точками профиля: два контура и треугольники между ними.
	void AddStrip(FMeshData& Mesh, const FVector& Center, const FProfilePoint& From, const FProfilePoint& To)
	{
		const int32 First = Mesh.Vertices.Num();
		for (const FProfilePoint& Point : { From, To })
		{
			for (int32 Index = 0; Index < LoopPoints; ++Index)
			{
				FVector2D Outward;
				const FVector2D Place = LoopPoint(GlassHalf + FVector2D(Point.Offset), Point.Radius, Index, Outward);
				Mesh.Add(Center + FVector(Point.Depth, Place.X, Place.Y), FVector(Point.Normal.Y, Outward.X * Point.Normal.X, Outward.Y * Point.Normal.X));
			}
		}
		for (int32 Index = 0; Index < LoopPoints; ++Index)
		{
			const int32 A = First + Index;
			const int32 B = First + (Index + 1) % LoopPoints;
			Mesh.AddTriangle(A, B, A + LoopPoints);
			Mesh.AddTriangle(B, B + LoopPoints, A + LoopPoints);
		}
	}

	// Рама одного стекла: плоская стена от прямоугольной клетки до рамы, выпуклая рама и откос вглубь стены.
	void AddFrame(FMeshData& Mesh, const FVector& Center)
	{
		const double OuterRadius = CornerRadiusCm + FrameWidthCm;
		const FVector2D TowardPlayer(0, -1);
		AddStrip(Mesh, Center, { FrameWidthCm, 0, 0, TowardPlayer }, { FrameWidthCm, 0, OuterRadius, TowardPlayer });

		// Профиль рамы поперёк: высота над стеной 1 − |s|³ (s от −1 у наружного края до 1 у стекла) — плоская середина
		// и скруглённые края. Steep — на сколько профиль уходит вглубь на сантиметр наружу: из него нормаль.
		FProfilePoint Last{};
		for (int32 Step = 0; Step <= CrownSteps; ++Step)
		{
			const double Across = 2.0 * Step / CrownSteps - 1;
			const double Rise = FrameCrownCm * (1 - FMath::Pow(FMath::Abs(Across), 3));
			const double Steep = -6 * FrameCrownCm * Across * FMath::Abs(Across) / FrameWidthCm;
			const double Offset = FrameWidthCm * (1 - Across) / 2;
			const FProfilePoint Point{ Offset, -Rise, CornerRadiusCm + Offset, FVector2D(Steep, -1).GetSafeNormal() };
			if (Step > 0)
			{
				AddStrip(Mesh, Center, Last, Point);
			}
			Last = Point;
		}

		const FVector2D TowardGlass(-1, 0);
		AddStrip(Mesh, Center, { 0, 0, CornerRadiusCm, TowardGlass }, { 0, WallDepthCm, CornerRadiusCm, TowardGlass });

		// Снаружи — лицо стены вокруг проёма, от откоса до края клетки: стойки между стёклами и обвод. Из рубки его не видно,
		// а в главном меню без него оконный пояс был сквозной дырой во всю стену (задача 36).
		const FVector2D TowardSea(0, 1);
		AddStrip(Mesh, Center, { 0, WallDepthCm, CornerRadiusCm, TowardSea }, { FrameWidthCm, WallDepthCm, 0, TowardSea });
	}

	// Болт: невысокая шестигранная головка, её середина — в точке Base на гребне рамы.
	void AddBolt(FMeshData& Mesh, const FVector& Base)
	{
		const FVector Up(-1, 0, 0);  // от рамы к игроку
		const int32 Top = Mesh.Add(Base + Up * BoltHeightCm, Up);
		const int32 First = Mesh.Vertices.Num();
		for (int32 Side = 0; Side < BoltSides; ++Side)
		{
			const double Angle = 2 * PI * Side / BoltSides;
			const FVector Out(0, FMath::Cos(Angle), FMath::Sin(Angle));
			Mesh.Add(Base + Out * BoltRadiusCm, (Out + Up * 0.5).GetSafeNormal());                              // край головки
			Mesh.Add(Base + Out * BoltRadiusCm * 0.6 + Up * BoltHeightCm * 0.8, (Out * 0.5 + Up).GetSafeNormal());  // фаска
		}
		for (int32 Side = 0; Side < BoltSides; ++Side)
		{
			const int32 Edge = First + 2 * Side;
			const int32 Next = First + 2 * ((Side + 1) % BoltSides);
			Mesh.AddTriangle(Edge, Next, Edge + 1);
			Mesh.AddTriangle(Next, Next + 1, Edge + 1);
			Mesh.AddTriangle(Edge + 1, Next + 1, Top);
		}
	}

	// Болты по гребню рамы: по одному посреди каждого скругления и поровну на прямых сторонах.
	void AddBolts(FMeshData& Mesh, const FVector& Center)
	{
		const FVector2D Half = GlassHalf + FVector2D(FrameWidthCm / 2);
		const double Radius = CornerRadiusCm + FrameWidthCm / 2;
		const FVector2D Straight = Half - FVector2D(Radius);  // половины прямых участков
		const auto Put = [&Mesh, &Center](const FVector2D& Place) { AddBolt(Mesh, Center + FVector(-FrameCrownCm, Place.X, Place.Y)); };
		for (const FVector2D& Sign : CornerSigns)
		{
			Put(Sign * (Straight + FVector2D(Radius * UE_INV_SQRT_2)));
		}
		const int32 AlongWidth = FMath::Max(1, FMath::RoundToInt(2 * Straight.X / BoltSpacingCm));
		const int32 AlongHeight = FMath::Max(1, FMath::RoundToInt(2 * Straight.Y / BoltSpacingCm));
		for (const double Side : { -1.0, 1.0 })
		{
			for (int32 Index = 0; Index < AlongWidth; ++Index)
			{
				Put(FVector2D(Straight.X * (2 * (Index + 0.5) / AlongWidth - 1), Side * Half.Y));
			}
			for (int32 Index = 0; Index < AlongHeight; ++Index)
			{
				Put(FVector2D(Side * Half.X, Straight.Y * (2 * (Index + 0.5) / AlongHeight - 1)));
			}
		}
	}

	// Стекло повторяет проём: тот же скруглённый контур, веер треугольников от середины.
	// Касательная смотрит вдоль первой координаты стекла (вправо): по ней материал наклоняет поверхность у капель.
	void AddGlass(FMeshData& Mesh, const FVector& Center, double PatternShiftCm)
	{
		const auto Put = [&Mesh, &Center, PatternShiftCm](const FVector2D& Place)
		{
			Mesh.Pane.Add(FVector2D(Place.X, -Place.Y));
			Mesh.Pattern.Add(FVector2D(Center.Y + Place.X + PatternShiftCm, -(Center.Z + Place.Y)));
			Mesh.Tangents.Add(FProcMeshTangent(FVector(0, 1, 0), false));
			return Mesh.Add(Center + FVector(GlassDepthCm, Place.X, Place.Y), FVector(-1, 0, 0));
		};
		const int32 Middle = Put(FVector2D::ZeroVector);
		for (int32 Index = 0; Index < LoopPoints; ++Index)
		{
			FVector2D Outward;
			Put(LoopPoint(GlassHalf, CornerRadiusCm, Index, Outward));
		}
		for (int32 Index = 0; Index < LoopPoints; ++Index)
		{
			Mesh.AddTriangle(Middle, Middle + 1 + Index, Middle + 1 + (Index + 1) % LoopPoints);
		}
	}
}

ABridgeWindow::ABridgeWindow()
{
	PrimaryActorTick.bCanEverTick = true;
	FrameMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Frames"));
	RootComponent = FrameMesh;
	FrameMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Стёкла — в своём канале освещения 2: их освещает только лампа кабины. Блики подсветки панелей в стекле
	// у горизонта похожи на огни в море, поэтому подсветка на стёкла не светит.
	GlassMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Glass"));
	GlassMesh->SetupAttachment(FrameMesh);
	GlassMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GlassMesh->SetCastShadow(false);
	GlassMesh->LightingChannels.bChannel0 = false;
	GlassMesh->LightingChannels.bChannel2 = true;
}

void ABridgeWindow::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();
	Upgrades = GetWorld()->GetSubsystem<UUpgradeSystem>();
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();

	// Щётки создаются заранее и спрятаны до установки очистителя: посреди игры новая фигура появилась бы с задержкой.
	for (const double CellY : CellCentersY)
	{
		if (!bWiper)
		{
			break;
		}
		USceneComponent* Pivot = NewObject<USceneComponent>(this);
		Pivot->SetupAttachment(FrameMesh);
		Pivot->SetRelativeLocation(FVector(WiperX, CellY, WiperPivotZ));
		Pivot->RegisterComponent();
		for (UStaticMeshComponent* Part : {
			AddBasicShape(this, Pivot, NAME_None, TEXT("Cube"), WiperArmCenter, WiperArmSize, WiperArmColor),
			AddBasicShape(this, Pivot, NAME_None, TEXT("Cube"), WiperBladeCenter, WiperBladeSize, WiperBladeColor),
			AddBasicShape(this, Pivot, NAME_None, TEXT("Sphere"), FVector::ZeroVector, WiperHubSize, WiperArmColor) })
		{
			if (Part)
			{
				Part->SetCastShadow(false);
			}
		}
		Pivot->SetVisibility(false, true);
		WiperPivots.Add(Pivot);
	}

	// Окна повёрнуты к разным стенам: сдвиг на угол поворота даёт каждому окну свой кусок узора грязи и капель.
	const double PatternShiftCm = GetActorRotation().Yaw;
	FMeshData Frames;
	FMeshData Panes;
	for (const double CellY : CellCentersY)
	{
		const FVector Center(WallFaceX, CellY, CellCenterZ);
		AddFrame(Frames, Center);
		AddBolts(Frames, Center);
		AddGlass(Panes, Center, PatternShiftCm);
	}
	FrameMesh->CreateMeshSection(0, Frames.Vertices, Frames.Triangles, Frames.Normals, {}, {}, {}, false);
	GlassMesh->CreateMeshSection(0, Panes.Vertices, Panes.Triangles, Panes.Normals, Panes.Pane, Panes.Pattern, {}, {}, {}, Panes.Tangents, false);

	// Рама — крашеная сталь со скана, как стойки окна (строка WindowFrame в surfaces.json). Нет скана — однотонная.
	if (UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Surfaces/M_Shape.M_Shape")))
	{
		FrameMesh->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Plain)->SetVectorParameterValue(TEXT("Color"), FrameColor);
	}
	ApplySurface(FrameMesh, FramePart, Data->GetSurfaces());

	UMaterialInterface* GlassMaterial = LoadObject<UMaterialInterface>(nullptr, GlassMaterialPath);
	if (!GlassMaterial)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Window glass skipped: material %s was not found"), GlassMaterialPath);
		GlassMesh->SetVisibility(false);
		return;
	}

	// Числа вида стекла подбираются по кадру, поэтому лежат в look.json. Небо, которое подсвечивает грязь и капли
	// снаружи, — то же, что над морем (sea.json): его ставит Tick.
	const FLookData& Look = Data->GetLook();
	GlassPaint = GlassMesh->CreateAndSetMaterialInstanceDynamicFromMaterial(0, GlassMaterial);
	GlassPaint->SetVectorParameterValue(TEXT("Half"), FLinearColor(GlassHalf.X, GlassHalf.Y, 0));
	GlassPaint->SetVectorParameterValue(TEXT("Tint"), Look.GlassTint);
	GlassPaint->SetScalarParameterValue(TEXT("BaseOpacity"), Look.GlassOpacity);
	GlassPaint->SetScalarParameterValue(TEXT("Dirt"), Look.GlassDirt);
	GlassPaint->SetVectorParameterValue(TEXT("DirtColor"), Look.GlassDirtColor);
	GlassPaint->SetScalarParameterValue(TEXT("Salt"), Look.GlassSalt);
	GlassPaint->SetVectorParameterValue(TEXT("SaltColor"), Look.GlassSaltColor);
	GlassPaint->SetScalarParameterValue(TEXT("EdgeCm"), Look.GlassEdgeCm);
	GlassPaint->SetScalarParameterValue(TEXT("ScratchAmount"), Look.GlassScratches);
	GlassPaint->SetScalarParameterValue(TEXT("Haze"), Look.GlassHaze);
	GlassPaint->SetScalarParameterValue(TEXT("Bend"), Look.GlassDrops);
	GlassPaint->SetScalarParameterValue(TEXT("DropTileCm"), Look.GlassDropTileCm);
	GlassPaint->SetScalarParameterValue(TEXT("RunWidthCm"), Look.GlassRunWidthCm);
	GlassPaint->SetScalarParameterValue(TEXT("RunSpeedCm"), Look.GlassRunSpeedCm);
}

void ABridgeWindow::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GlassMesh && GetWorld()->GetSubsystem<UCutsceneSystem>()->IsWindowBroken(GetActorRotation().Yaw))
	{
		GlassMesh->SetVisibility(false);  // разбито в сцене пятого дня: ветер и брызги летят прямо в кабину
	}

	// Щётки: 0° — стоянка слева, 180° — у правой кромки; ведёт их кнопка очистителя (проход).
	const float Wipe = Upgrades->GetWipeShare();
	const bool bWiping = bWiper && Wipe < 1;
	for (USceneComponent* Pivot : WiperPivots)
	{
		if (!Pivot->GetVisibleFlag())
		{
			Pivot->SetVisibility(true, true);  // только по перемене: с детьми каждый кадр — дорого (CLAUDE.md)
		}
		Pivot->SetRelativeRotation(FRotator(0, 0, Upgrades->GetWiperAngle()));
	}

	if (!GlassPaint)
	{
		return;
	}

	// В тумане стекло запотевает и покрывается каплями за GlassFogSeconds, на ходу его забрызгивает за GlassSpraySeconds.
	// Ночью оно и на стоянке в каплях росы — по темноте, до доли GlassNightDrops (сумерки и рассвет ведут её плавно).
	// Туман ушёл, судно встало или рассвело — стекло сохнет за GlassDrySeconds. Доли меняются ровно, без скачков.
	const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	const bool bFog = Ship->IsFog();
	const bool bMoving = Director->IsMoving();
	FogShare = FMath::FInterpConstantTo(FogShare, bFog ? 1.f : 0.f, DeltaSeconds, 1.f / (bFog ? Look.GlassFogSeconds : Look.GlassDrySeconds));
	const float SprayGoal = bMoving ? 1.f : Look.GlassNightDrops * (1.f - Cutscene->GetDaylight());
	SprayShare = FMath::FInterpConstantTo(SprayShare, SprayGoal, DeltaSeconds, 1.f / (SprayShare < SprayGoal ? Look.GlassSpraySeconds : Look.GlassDrySeconds));

	// Очиститель: к середине прохода, когда щётки у правой кромки, конденсат и брызги сняты, а грязь и соль бледнее
	// на GlassWipeClean. Дальше туман и брызги нарастают обычным ходом, грязь и соль возвращаются за GlassResoilSeconds.
	// shortcut: стекло чистится всё сразу, а не полосой за щёткой; для полосы нужен параметр угла щётки в M_Glass.
	if (bWiper)
	{
		if (bWiping)
		{
			const float Cleared = FMath::Min(2 * Wipe, 1.f);
			FogShare = FMath::Min(FogShare, 1 - Cleared);
			SprayShare = FMath::Min(SprayShare, 1 - Cleared);
			WipedShare = FMath::Max(WipedShare, Cleared);
		}
		else
		{
			WipedShare = FMath::FInterpConstantTo(WipedShare, 0.f, DeltaSeconds, 1.f / Look.GlassResoilSeconds);
		}
		const float Dirtiness = 1 - Look.GlassWipeClean * WipedShare;
		GlassPaint->SetScalarParameterValue(TEXT("Dirt"), Look.GlassDirt * Dirtiness);
		GlassPaint->SetScalarParameterValue(TEXT("Salt"), Look.GlassSalt * Dirtiness);
	}
	GlassPaint->SetScalarParameterValue(TEXT("Fog"), FogShare);
	GlassPaint->SetScalarParameterValue(TEXT("Spray"), SprayShare);

	// Снаружи грязь и капли подсвечивает то же небо, что над морем: днём серое, ночью тёмное, в закат и рассвет финала тёплое.
	const FSkyMix Sky = MixSky(GetGameInstance()->GetSubsystem<UGameData>()->GetSea(), Cutscene->GetDaylight(), Cutscene->GetDuskShare(), Cutscene->GetDawnShare());
	const FLinearColor SkyColor = Sky.Horizon * Sky.Brightness * Look.SeaBrightness * Look.GlassSkyGlow;
	if (SkyColor != SkyColorShown)
	{
		SkyColorShown = SkyColor;
		GlassPaint->SetVectorParameterValue(TEXT("SkyColor"), SkyColor);
	}
}
