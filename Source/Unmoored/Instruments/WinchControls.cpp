#include "Instruments/WinchControls.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/Desk.h"
#include "Bridge/ShipHull.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Instruments/InstrumentParts.h"
#include "Instruments/InventoryItems.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Отделка лебёдки: литой чугун в краске, сталь в масле, мокрый пеньковый канат, жёлтая краска кромки выреза.
	const FFinish CastIron{ FLinearColor(0.045f, 0.050f, 0.048f), 0.45f };
	const FFinish Steel{ FLinearColor(0.15f, 0.15f, 0.145f), 0.28f };
	const FFinish WetRope{ FLinearColor(0.075f, 0.058f, 0.036f), 0.25f };
	const FFinish Liner{ FLinearColor(0.018f, 0.019f, 0.020f), 0.75f };
	const FFinish RimPaint{ FLinearColor(0.45f, 0.33f, 0.04f), 0.6f };  // ярче 0,7 краска засветилась бы (M_Shape)
	const FFinish NeedlePaint{ FLinearColor(0.62f, 0.12f, 0.04f), 0.4f };

	// Панель стола в осях поста (Bridge/Desk): через неё ставятся направляющая на кромке стола и всё, что за окном.
	// Функция, а не константа: DeskPanelEdge задан в другом файле, и порядок их создания при запуске не определён.
	FTransform PanelInStation()
	{
		return FTransform(FRotator(DeskPanelTilt, 0, 0), DeskPanelEdge);
	}

	// Вырез стола «Находок» — Well в таблице Desks (Bridge/BridgeRoom.cpp), глубина — DeskWellDepth. Оси панели.
	const FVector2D WellMin(23, -30);
	const FVector2D WellMax(45, 30);
	const double LinerCm = 0.5;           // стенки и дно ванны
	const double RimWidth = 2.5;          // жёлтая кромка выреза поверх панели
	const double RimHeight = 0.8;
	const double RimBoltStep = 7.5;

	// Барабан: ось вдоль Y на середине выреза, чуть ниже лица панели — над панелью видна верхняя треть намотки.
	const FVector DrumCenter(34, 0, -2.5);
	const double BarrelRadius = 3.0;
	const double BarrelLength = 40;
	const double FlangeRadius = 7.0;
	const double FlangeThick = 1.2;
	const int32 FlangeRibs = 6;           // рёбра на щеках: по ним видно, что барабан крутится
	const double ShaftRadius = 0.9;
	const double ShaftHalf = 28;
	const double PedestalY = 24.5;        // стойки подшипников
	const FVector2D PedestalSize(6, 2.2);
	const double GearY = 26.1;            // шестерня слева, храповик справа — за стойками
	const double GearRadius = 5.5;
	const double RatchetRadius = 4.2;
	const double DrumTurnsPerCrank = 0.25;  // ручка крутит барабан через шестерню вчетверо медленнее

	// Канат и намотка: ниток каната на барабане — по его толщине; всё за бортом — один слой у самой бочки.
	const double RopeRadius = 0.45;
	const double CoilFullRadius = 6.2;
	const double CoilBump = 0.3;          // насколько витки выступают
	const int32 RopeSides = 12;

	// Направляющая — ролик между щёк на верхней кромке стола (оси поста); с неё канат уходит за стол, в клюз у борта.
	const FVector FairleadBase(120.5, 0, 106.6);
	const FVector RollerCenter(120.5, 0, 110.0);
	const double RollerRadius = 1.1;
	const double RollerLength = 5.4;
	const FVector HawsePoint(190, 0, 90);  // клюз в стене под окном, ниже латунного подоконника (97,5): канат идёт под ним, а не сквозь; дальше — внутри борта

	// Счётчик глубины слева от выреза: литая площадка, латунный ободок, шкала на три четверти круга, стрелка.
	const FVector2D DialCenter(35, -39.5);
	const FVector2D DialPlate(14, 13);
	const double DialRadius = 4.7;
	const double DialSweep = 270;
	const int32 DialTicks = 9;

	// За окном (оси поста: X — от игрока к окну, Y — вдоль стены вправо): шлюпбалка на планшире правее окна — столб,
	// на нём стрела с блоком, стрела поворачивается вокруг столба. Без дела она лежит вдоль борта к корме: там она не на пути
	// фигур сцен (по палубе они ходят ближе к стене, через фальшборт лезут левее). У находки и с канатом за бортом стрела
	// смотрит в море, поднятую находку несёт к воронке у стены под окном. Углы — от оси X поста, вправо плюс: путь стрелы
	// между ними идёт над морем, а не сквозь стену рубки.
	const FVector DavitFoot(283, 160, 100);   // планширь фальшборта: ShipHull::SideCm, SideRailZ
	const double DavitRadius = 4;
	const double DavitHeight = 88;            // от планширя до оси стрелы: находка с водорослями под блоком проходит над воронкой
	const double JibRadius = 3;
	const double JibRise = 5;                 // конец стрелы выше её корня
	const double BraceDrop = 30;              // подкос — от столба ниже оси стрелы
	const double StowedDegrees = 60;          // вдоль борта к корме
	const double OutboardDegrees = -20;       // над водой: блок и трос видны в правом стекле, не за стойкой окна
	const double JibDegreesPerSecond = 50;
	// Фонарь на стреле: горит, пока лебёдка в работе (канат за бортом, находка в захвате, стрела у воронки).
	// Светит недалеко: в рубку через стекло его свет не доходит.
	const double WorkLampRadiusCm = 95;
	const float LampFadeSeconds = 0.4f;
	const FLinearColor WorkLampColor(1.0f, 0.80f, 0.55f);
	const FLinearColor LensOn(1.0f, 0.86f, 0.62f);   // ярче 0,7 — M_Shape светится сам
	const FLinearColor LensOff(0.07f, 0.065f, 0.05f);
	const double SheaveRadius = 6;
	const double HookHeight = 9;
	const double CmPerMetre = 100;

	// Воронка у стены под окном, правее середины: труба с палубы и раструб, край виден над подоконником. Стоит почти вплотную
	// к стене: дальше по палубе к окну подходит монстр ночи и ходят фигуры сцен. Край — так низко, а стрела — так высоко,
	// что находка с водорослями (до 55 см) под блоком проходит над краем; от стены — так, что над воронкой она не входит в стену.
	const FVector FunnelCenter(220, 110, 0);
	const double FunnelRim = 118;
	const double FunnelMouth = 13.5;          // радиус раструба
	const double FunnelNeck = 4.5;            // радиус трубы
	const double FunnelDepth = 21;            // высота раструба
	// Профиль раструба (радиус, высота над его низом): наружная сторона, отогнутый край, внутренняя сторона (последние две точки).
	const TArray<FPartPoint> FunnelProfile = { { FunnelNeck, 0 }, { FunnelMouth, FunnelDepth }, { FunnelMouth + 1.0, FunnelDepth + 1.0 },
		{ FunnelMouth + 0.5, FunnelDepth + 1.5 }, { FunnelMouth - 0.6, FunnelDepth + 0.9 }, { FunnelNeck - 0.7, 0.6 } };
	const FFinish FunnelPaint{ FLinearColor(0.10f, 0.062f, 0.042f), 0.55f };  // краска в ржавчине

	// Путь стрелы с находкой — доли WinchUnloadSeconds: к воронке, опустить в неё, раскрыть захват, поднять его.
	// Дальше стрела ложится вдоль борта сама.
	const double UnloadSwing = 0.4;
	const double UnloadLower = 0.6;
	const double UnloadDrop = 0.66;
	const double UnloadRaise = 0.86;
	// Захват опускает находку, она касается края воронки низом (водорослями) и, пока захват давит, уменьшается к устью —
	// до размера, с которым проходит в него. Захват раскрылся — она уходит вглубь не шире, чем раструб на этой высоте
	// (CargoFloor), и исчезает; время и кривая — CargoSwallow... в look.json. Сквозь стенки она не проходит.
	const double CargoGap = 1;                // низ находки над краем воронки
	const double CargoMargin = 0.8;           // запас от стенок раструба
	const double CargoWallGap = 2;            // запас от стены рубки (и рам окна на ней)
	const double PipeTopHeight = 1.5;         // над низом раструба — верх трубы: глубже находка не уходит

	// Ниже какой высоты (оси поста) не опуститься низу находки радиусом Radius, не задев воронку. Внутри раструба — где его
	// внутренняя стенка (прямая между последними точками FunnelProfile) не ближе Radius к оси; шире устья — над краем
	// (прямая от внутренней кромки края выше его верха к наружной кромке).
	double CargoFloor(double Radius)
	{
		const FPartPoint& Bottom = FunnelProfile[5];
		const FPartPoint& Lip = FunnelProfile[4];
		const double Height = Radius <= Lip.Offset
			? Bottom.Height + (Lip.Height - Bottom.Height) * FMath::Max(Radius - Bottom.Offset, 0.0) / (Lip.Offset - Bottom.Offset)
			: Lip.Height + (FunnelProfile[3].Height + CargoGap - Lip.Height) * FMath::Min((Radius - Lip.Offset) / (FunnelProfile[2].Offset - Lip.Offset), 1.0);
		return FunnelRim - FunnelProfile[3].Height + FMath::Max(Height, PipeTopHeight);
	}

	// Стрела достаёт до середины воронки; угол стрелы над воронкой.
	double JibReach() { return FVector2D(FunnelCenter - DavitFoot).Size(); }
	double BlockZ() { return DavitFoot.Z + DavitHeight + JibRise - SheaveRadius - 1; }  // блок стрелы: выше захват не поднять
	double FunnelDegrees() { return FMath::RadiansToDegrees(FMath::Atan2(FunnelCenter.Y - DavitFoot.Y, FunnelCenter.X - DavitFoot.X)); }

	// Находка в захвате — какой её достают со дна: ил, камни, ракушки и мидии, водоросли свисают ниже неё.
	const double CargoScale = 1.6;            // крупнее вещи в ящике: из рубки до неё два-четыре метра
	const FFinish Kelp{ FLinearColor(0.15f, 0.12f, 0.035f), 0.3f };
	const FFinish Weed{ FLinearColor(0.055f, 0.15f, 0.045f), 0.35f };
	const FFinish Pebble{ FLinearColor(0.20f, 0.19f, 0.17f), 0.8f };
	const FFinish Barnacle{ FLinearColor(0.58f, 0.55f, 0.48f), 0.55f };
	const FFinish Mussel{ FLinearColor(0.03f, 0.035f, 0.055f), 0.2f };
	const FFinish Silt{ FLinearColor(0.09f, 0.068f, 0.045f), 0.6f };
	const FFinish Rust{ FLinearColor(0.22f, 0.10f, 0.045f), 0.7f };
	const FFinish BottleGlass{ FLinearColor(0.02f, 0.07f, 0.04f), 0.08f };

	// Тело вращения по контуру (радиус, высота): бутылка, банка.
	FPartShape Lathe(TArray<FPartPoint> Profile, int32 Sides)
	{
		FPartShape Shape;
		Shape.Profile = MoveTemp(Profile);
		Shape.Sides = Sides;
		return Shape;
	}

	// Лента водоросли: отрезки сверху вниз, каждый чуть в сторону — лента волнится. Плоскостью к окну.
	void AddKelp(FPartMesh& Mesh, FRandomStream& Random, const FVector& Start, int32 Segments, double Width)
	{
		FVector At = Start;
		const double Phase = Random.FRandRange(0, 2 * PI);
		const double Sway = Random.FRandRange(0.35, 0.7);
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const double Length = Random.FRandRange(6, 10);
			const FVector Along = FVector(0.15 * FMath::Cos(Phase + Index), Sway * FMath::Sin(Phase + 0.9 * Index), -1).GetSafeNormal();
			const FVector Face = (FVector::RightVector ^ Along).GetSafeNormal();  // верх пластины — к окну: низа у неё нет
			const double Half = FMath::Min(Width, Length) / 2 - 0.05;
			Mesh.Add(PartShapes::Plate(FVector2D(Length, Width), 0.25, FMath::Min(0.6, Half), 0.08),
				FTransform(FRotationMatrix::MakeFromXZ(Along, Face).Rotator(), At + Along * Length / 2));
			At += Along * Length * 0.92;
			Width *= 0.9;  // к концу лента уже
		}
	}

	// Ручка на подложке PadCrank: литое основание, на оси — плечо и рукоять, торчащая к игроку.
	const FVector CrankCenter(10, 0, 0.5);
	const double CrankPivotZ = 2.4;       // ось плеча над основанием
	const double CrankArm = 6.8;          // от оси до рукояти
	const double CrankHitDiameter = 17;   // невидимый круг, за который ручку берут
	const double CrankMinRadiusShare = 0.012;  // ближе этой доли ширины экрана к оси угол курсора скачет: там ручку не ведут

	// Рычаг захвата посередине подложки PadBigLever, лампа «захват» — над ним.
	// Модель Switchers (README.md, Tools/import_bridge_models.py): основание и U-образная ручка, ноль модели — ось ручки.
	// В модели X — вправо, Z — вверх, Y — к игроку; основание 33 × 60 см левее оси, ручка смотрит вверх и к игроку под 45°.
	const TCHAR* KnifeBasePath = TEXT("/Game/Fab/Bumstrum_Switchers/KnifeBase.KnifeBase");
	const TCHAR* KnifeHandlePath = TEXT("/Game/Fab/Bumstrum_Switchers/KnifeHandle.KnifeHandle");
	const double KnifeScale = 0.4;
	const FVector KnifeHinge(22, 69.7, 4.16);    // основание задом на подложке; над осью оно выше, чем под ней
	const FRotator ModelToPanel = FMatrix(FVector(0, 1, 0), FVector(0, 0, 1), FVector(1, 0, 0), FVector::ZeroVector).Rotator();
	const double LeverOpenDegrees = 90;          // ручка вниз — захват раскрыт; 0 — вверх, закрыт
	const double LeverSwingDegreesPerSecond = 400;
	const FVector LeverHitCenter(21.5, 60, 6);
	const FVector LeverHitSize(26, 24, 11);
	const FVector2D LampCenter(43.5, 65);
	const double LampRadius = 1.4;
	const FLinearColor LampOff(0.05f, 0.04f, 0.03f);
	const FLinearColor LampFind(0.10f, 0.90f, 0.20f);
	const FLinearColor LampEmpty(0.95f, 0.10f, 0.05f);

	// Цилиндр высотой 1 см вдоль оси Z детали: канат или трос между двумя точками (Stretch).
	FPartShape Strand(double Radius)
	{
		FPartShape Shape;
		Shape.Sides = RopeSides;
		Shape.Profile = { { 0, 0 }, { Radius, 0 }, { Radius, 1 }, { 0, 1 } };
		return Shape;
	}

	void Stretch(USceneComponent* Rope, const FVector& From, const FVector& To)
	{
		const FVector Along = To - From;
		Rope->SetRelativeLocationAndRotation(From, FRotationMatrix::MakeFromZ(Along).Rotator());
		Rope->SetRelativeScale3D(FVector(1, 1, FMath::Max(Along.Size(), 0.01)));
	}

	// Ось детали (Z) вдоль Y панели: так лежат барабан, вал и ролик.
	FTransform AlongY(double FromY, const FVector& Center = FVector::ZeroVector)
	{
		return FTransform(FRotator(0, 0, 90), Center + FVector(0, FromY, 0));
	}
}

AWinchDrum::AWinchDrum()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AWinchDrum::BeginPlay()
{
	Super::BeginPlay();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();
	WaterZ = GetGameInstance()->GetSubsystem<UGameData>()->GetSea().LevelCm;

	// Ванна в вырезе: дно и четыре стенки от лица панели вниз.
	const FVector2D WellSize = WellMax - WellMin;
	const FVector2D WellMiddle = (WellMin + WellMax) / 2;
	FPartMesh Tub;
	Tub.Add(PartShapes::Plate(WellSize, LinerCm, 0.3, 0.1), FTransform(FVector(WellMiddle, -DeskWellDepth)));
	const FVector2D EndWall(DeskWellDepth, WellSize.Y);   // стенки поперёк X: Z детали — вдоль X панели
	const FVector2D SideWall(WellSize.X, DeskWellDepth);  // стенки поперёк Y
	Tub.Add(PartShapes::Plate(EndWall, LinerCm, 0.1, 0.05), FTransform(FRotator(-90, 0, 0), FVector(WellMin.X, WellMiddle.Y, -DeskWellDepth / 2)));
	Tub.Add(PartShapes::Plate(EndWall, LinerCm, 0.1, 0.05), FTransform(FRotator(90, 0, 0), FVector(WellMax.X, WellMiddle.Y, -DeskWellDepth / 2)));
	Tub.Add(PartShapes::Plate(SideWall, LinerCm, 0.1, 0.05), FTransform(FRotator(0, 0, 90), FVector(WellMiddle.X, WellMin.Y, -DeskWellDepth / 2)));
	Tub.Add(PartShapes::Plate(SideWall, LinerCm, 0.1, 0.05), FTransform(FRotator(0, 0, -90), FVector(WellMiddle.X, WellMax.Y, -DeskWellDepth / 2)));
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Tub, Liner);

	// Жёлтая кромка выреза с болтами — поверх панели, закрывает швы листов вокруг выреза.
	AddPart(this, RootComponent, FVector(WellMiddle, 0), PartShapes::Frame(WellSize, RimWidth, RimHeight), RimPaint);
	FPartMesh Bolts;
	const FVector2D BoltLoop = WellSize / 2 + FVector2D(RimWidth / 2);
	for (double Y = -BoltLoop.Y; Y <= BoltLoop.Y + 0.01; Y += 2 * BoltLoop.Y / FMath::RoundToDouble(2 * BoltLoop.Y / RimBoltStep))
	{
		for (const double Side : { -1.0, 1.0 })
		{
			Bolts.Add(PartShapes::Disc(0.5, 0.35, 0.1, 0, 6), FTransform(FVector(WellMiddle.X + Side * BoltLoop.X, WellMiddle.Y + Y, RimHeight)));
		}
	}
	for (const double Side : { -1.0, 1.0 })
	{
		Bolts.Add(PartShapes::Disc(0.5, 0.35, 0.1, 0, 6), FTransform(FVector(WellMiddle.X, WellMiddle.Y + Side * BoltLoop.Y, RimHeight)));
	}
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Bolts, Steel);

	// Стойки подшипников стоят на дне ванны; вал проходит сквозь них.
	FPartMesh Pedestals;
	for (const double Side : { -1.0, 1.0 })
	{
		const double Height = DrumCenter.Z + DeskWellDepth - LinerCm + 1.2;
		Pedestals.Add(PartShapes::Plate(PedestalSize, Height, 0.4, 0.2), FTransform(FVector(DrumCenter.X, Side * PedestalY, -DeskWellDepth + LinerCm)));
	}
	UProceduralMeshComponent* Stands = AddPartMesh(this, RootComponent, FVector::ZeroVector, Pedestals, CastIron);

	// Барабан на оси: литая бочка со щеками, рёбра и ступицы на щеках, вал; намотка — отдельно, её толщина меняется.
	Drum = NewObject<USceneComponent>(this);
	Drum->SetupAttachment(RootComponent);
	Drum->SetRelativeLocation(DrumCenter);
	Drum->RegisterComponent();
	FPartMesh Cast;
	Cast.Add(PartShapes::Disc(BarrelRadius, BarrelLength, 0), AlongY(-BarrelLength / 2));
	Cast.Add(PartShapes::Disc(ShaftRadius, 2 * ShaftHalf, 0.1), AlongY(-ShaftHalf));
	for (const double Side : { -1.0, 1.0 })
	{
		// Щека снаружи бочки; рёбра и ступица — на её наружной стороне.
		const double Inner = Side * BarrelLength / 2;
		const double Outer = Side * (BarrelLength / 2 + FlangeThick);
		Cast.Add(PartShapes::Disc(FlangeRadius, FlangeThick, 0.3), AlongY(FMath::Min(Inner, Outer)));
		const FQuat Face(FRotator(0, 0, Side * 90));  // Z детали — наружу от щеки
		Cast.Add(PartShapes::Disc(1.8, 1.4, 0.3), FTransform(Face, FVector(0, Outer, 0)));
		for (int32 Rib = 0; Rib < FlangeRibs; ++Rib)
		{
			const FQuat Turn = Face * FQuat(FRotator(0, 360.0 * Rib / FlangeRibs, 0));
			const double Middle = (1.8 + FlangeRadius - 0.6) / 2;
			Cast.Add(PartShapes::Plate(FVector2D(FlangeRadius - 2.4, 0.7), 0.6, 0.2, 0.1), FTransform(Turn, Turn.RotateVector(FVector(Middle, 0, 0)) + FVector(0, Outer, 0)));
		}
	}
	UProceduralMeshComponent* Barrel = AddPartMesh(this, Drum, FVector::ZeroVector, Cast, CastIron);

	// Шестерня и храповик за стойками: зубья — рифление по краю диска.
	FPartMesh Gears;
	for (const double Side : { -1.0, 1.0 })
	{
		FPartShape Wheel;
		Wheel.Sides = Side < 0 ? 36 : 20;
		Wheel.KnurlDepth = Side < 0 ? 0.45 : 0.6;
		const double Radius = Side < 0 ? GearRadius : RatchetRadius;
		Wheel.Profile = { { 0, 0 }, { Radius, 0, true }, { Radius, 1.2 }, { 0, 1.2 } };
		Gears.Add(Wheel, FTransform(FRotator(0, 0, Side * 90), FVector(0, Side * GearY, 0)));
	}
	AddPartMesh(this, Drum, FVector::ZeroVector, Gears, Steel);

	// Намотка: витки — волнистый контур вдоль оси. Сделана по полному барабану, тоньше — сжата по радиусу.
	FPartShape Turns;
	Turns.Sides = 28;
	Turns.Profile.Add({ 0, 0 });
	const double Pitch = 2 * RopeRadius;
	const int32 TurnCount = FMath::FloorToInt32(BarrelLength / Pitch);
	const double Base = CoilFullRadius - CoilBump;
	for (int32 Turn = 0; Turn < TurnCount; ++Turn)
	{
		for (int32 Step = 0; Step < 4; ++Step)
		{
			Turns.Profile.Add({ Base + CoilBump * FMath::Sin(PI * Step / 4), (Turn + Step / 4.0) * BarrelLength / TurnCount });
		}
	}
	Turns.Profile.Add({ Base, BarrelLength });
	Turns.Profile.Add({ 0, BarrelLength });
	FPartMesh CoilMesh;
	CoilMesh.Add(Turns);
	Coil = AddPartMesh(this, Drum, FVector::ZeroVector, CoilMesh, WetRope);
	Coil->SetRelativeTransform(AlongY(-BarrelLength / 2));

	// Тени в ванне: барабан затеняет её дно и стенки, и он читается утопленным.
	Stands->SetCastShadow(true);
	Barrel->SetCastShadow(true);
	Coil->SetCastShadow(true);

	// Направляющая на верхней кромке стола (оси поста): щёки на плите, между ними ролик; за окном — шлюпбалка, тоже в осях поста.
	Station = NewObject<USceneComponent>(this);
	Station->SetupAttachment(RootComponent);
	Station->SetRelativeTransform(PanelInStation().Inverse());
	Station->RegisterComponent();
	FPartMesh Fairlead;
	Fairlead.Add(PartShapes::Plate(FVector2D(7, RollerLength + 3), 0.5, 0.5, 0.15), FTransform(FairleadBase));
	for (const double Side : { -1.0, 1.0 })
	{
		const FVector Cheek(RollerCenter.X, Side * (RollerLength / 2 + 0.6), (FairleadBase.Z + RollerCenter.Z + RollerRadius + 1.2) / 2);
		Fairlead.Add(PartShapes::Plate(FVector2D(5, RollerCenter.Z + RollerRadius + 1.2 - FairleadBase.Z), 0.6, 1.4, 0.2),
			FTransform(FRotator(0, 0, -Side * 90), Cheek + FVector(0, Side * 0.3, 0)));
	}
	AddPartMesh(this, Station, FVector::ZeroVector, Fairlead, CastIron);
	AddPart(this, Station, FVector::ZeroVector, PartShapes::Disc(RollerRadius, RollerLength, 0.2), Steel)->SetRelativeTransform(AlongY(-RollerLength / 2, RollerCenter));

	// Канат: от намотки к ролику (оси панели) и от ролика за стол, к клюзу (оси поста). Концы ставит Tick.
	RopeUp = AddPart(this, RootComponent, FVector::ZeroVector, Strand(RopeRadius), WetRope);
	RopeBack = AddPart(this, Station, FVector::ZeroVector, Strand(RopeRadius), WetRope);
	const FVector Back = (HawsePoint - RollerCenter).GetSafeNormal();
	Stretch(RopeBack, RollerCenter + FVector(-Back.Z, 0, Back.X) * RollerRadius, HawsePoint);

	// Счётчик глубины: литая площадка у кромки выреза, латунный ободок, чёрная шкала, деления, стрелка.
	AddPart(this, RootComponent, FVector(DialCenter, 0), PartShapes::Plate(DialPlate, RimHeight, 1.2, 0.3), CastIron);
	const double FaceZ = RimHeight + 0.15;
	AddPart(this, RootComponent, FVector(DialCenter, RimHeight), PartShapes::Ring(DialRadius - 0.1, DialRadius + 0.7, 1.0, 0.25), Finishes::Brass);
	AddPart(this, RootComponent, FVector(DialCenter, RimHeight), PartShapes::Disc(DialRadius, 0.15, 0), Finishes::Black);
	FPartMesh Ticks;
	FPartMesh Bottom;
	for (int32 Index = 0; Index < DialTicks; ++Index)
	{
		const double Length = (Index % 4 == 0) ? 1.3 : 0.8;
		const FRotator Turn(0, (double(Index) / (DialTicks - 1) - 0.5) * DialSweep, 0);
		const FTransform Where(Turn, Turn.RotateVector(FVector(DialRadius - 0.4 - Length / 2, 0, 0)));
		(Index + 1 == DialTicks ? Bottom : Ticks).Add(PartShapes::Plate(FVector2D(Length, 0.28), 0.08, 0.1, 0.03), Where);
	}
	AddPartMesh(this, RootComponent, FVector(DialCenter, FaceZ), Ticks, Finishes::Ivory);
	AddPartMesh(this, RootComponent, FVector(DialCenter, FaceZ), Bottom, NeedlePaint);  // последнее деление — дно
	Needle = NewObject<USceneComponent>(this);
	Needle->SetupAttachment(RootComponent);
	Needle->SetRelativeLocation(FVector(DialCenter, FaceZ + 0.1));
	Needle->RegisterComponent();
	AddPart(this, Needle, FVector(1.3, 0, 0), PartShapes::Plate(FVector2D(3.8, 0.3), 0.08, 0.12, 0.03), NeedlePaint);
	AddPart(this, Needle, FVector::ZeroVector, PartShapes::Disc(0.55, 0.3, 0.1, 0.1), Finishes::Brass);

	// За окном: шлюпбалка на планшире — столб с фланцем, на нём поворотная головка, стрела с подкосом и блоком.
	FPartMesh Post;
	Post.Add(PartShapes::Disc(DavitRadius + 3.5, 2, 0.5), FTransform(DavitFoot));
	Post.Add(PartShapes::Disc(DavitRadius, DavitHeight, 0.5), FTransform(DavitFoot));
	AddPartMesh(this, Station, FVector::ZeroVector, Post, CastIron);
	Slew = NewObject<USceneComponent>(this);
	Slew->SetupAttachment(Station);
	Slew->SetRelativeLocation(DavitFoot + FVector(0, 0, DavitHeight));
	Slew->RegisterComponent();
	const FVector JibEnd(JibReach(), 0, JibRise);
	const FVector BraceFoot(DavitRadius, 0, -BraceDrop);
	const FVector BraceTop = JibEnd * 0.45;
	FPartMesh Jib;
	Jib.Add(PartShapes::Disc(DavitRadius + 1.2, 7, 0.6), FTransform(FVector(0, 0, -4)));
	Jib.Add(PartShapes::Disc(DavitRadius + 1.2, 4, 0.4), FTransform(FVector(0, 0, -BraceDrop - 2)));
	Jib.Add(PartShapes::Disc(JibRadius, JibEnd.Size(), 0), FTransform(FRotationMatrix::MakeFromZ(JibEnd).Rotator()));
	Jib.Add(PartShapes::Disc(JibRadius * 0.6, (BraceTop - BraceFoot).Size(), 0), FTransform(FRotationMatrix::MakeFromZ(BraceTop - BraceFoot).Rotator(), BraceFoot));
	Jib.Add(PartShapes::Disc(SheaveRadius, 2.5, 0.4), AlongY(-1.25, JibEnd - FVector(0, 0, 1)));
	AddPartMesh(this, Slew, FVector::ZeroVector, Jib, CastIron);
	JibAngle = StowedDegrees;
	const FVector LampAt = JibEnd * 0.62 - FVector(0, 0, JibRadius);  // ближе к столбу: светит на находку сверху и со стороны рубки
	AddPart(this, Slew, LampAt - FVector(0, 0, 4.5), PartShapes::Disc(2.4, 4.5, 0.5), CastIron);
	WorkLens = AddPart(this, Slew, LampAt - FVector(0, 0, 5.0), PartShapes::Disc(1.9, 0.6, 0.2), FFinish{ LensOff, 0.2f });
	WorkLamp = NewObject<UPointLightComponent>(this);
	WorkLamp->SetupAttachment(Slew);
	WorkLamp->SetRelativeLocation(LampAt - FVector(0, 0, 9));
	WorkLamp->SetMobility(EComponentMobility::Movable);
	WorkLamp->IntensityUnits = ELightUnits::Candelas;
	WorkLamp->Intensity = 0;
	WorkLamp->AttenuationRadius = WorkLampRadiusCm;
	WorkLamp->SetLightColor(WorkLampColor);
	WorkLamp->SetCastShadows(false);
	WorkLamp->RegisterComponent();
	Ship = GetWorld()->GetSubsystem<UShipState>();

	// Воронка у стены под окном: труба с палубы и фланец, муфта, раструб с отогнутым краем, скоба к стене рубки.
	const double ConeBase = FunnelRim - FunnelProfile[3].Height;  // верх края — FunnelRim
	FPartMesh Funnel;
	Funnel.Add(Lathe(FunnelProfile, 24), FTransform(FunnelCenter + FVector(0, 0, ConeBase)));
	Funnel.Add(PartShapes::Disc(FunnelNeck, ConeBase + 1, 0), FTransform(FunnelCenter));
	Funnel.Add(PartShapes::Disc(FunnelNeck + 3.5, 1.5, 0.4), FTransform(FunnelCenter));
	Funnel.Add(PartShapes::Disc(FunnelNeck + 1.2, 3, 0.4), FTransform(FunnelCenter + FVector(0, 0, ConeBase - 3)));
	Funnel.Add(PartShapes::Plate(FVector2D(FunnelCenter.X - ShipHull::CabinCm, 3), 1.2, 0.4, 0.1),
		FTransform(FVector((ShipHull::CabinCm + FunnelCenter.X) / 2, FunnelCenter.Y, ConeBase - 10)));
	AddPartMesh(this, Station, FVector::ZeroVector, Funnel, FunnelPaint);

	// Трос с блока, захват на нём, находка под захватом (собирается, когда захват её взял: BuildCargo).
	Cable = AddPart(this, Station, FVector::ZeroVector, Strand(1.2), WetRope);
	Hook = NewObject<USceneComponent>(this);
	Hook->SetupAttachment(Station);
	Hook->RegisterComponent();
	AddPart(this, Hook, FVector(0, 0, -HookHeight), PartShapes::Disc(3.0, HookHeight, 0.6), CastIron);
	Cargo = NewObject<USceneComponent>(this);
	Cargo->SetupAttachment(Station);
	Cargo->RegisterComponent();
	Cargo->SetVisibility(false);
}

FVector AWinchDrum::GetFunnelPoint() const
{
	return Station ? Station->GetComponentTransform().TransformPosition(FunnelCenter + FVector(0, 0, FunnelRim)) : GetActorLocation();
}

void AWinchDrum::BuildCargo(const FString& Key)
{
	CargoKey = Key;
	TArray<USceneComponent*> Old;
	Cargo->GetChildrenComponents(true, Old);
	for (USceneComponent* Part : Old)
	{
		Part->DestroyComponent();
	}

	// Сама вещь — модель из ящика «Инвентаря», верхом к окну и чуть вкось. Бумага пролежала на дне в том, что её сберегло:
	// письма — в жестянке, фото — в банке под крышкой, чек — в бутылке.
	FRandomStream Random(GetTypeHash(Key));
	USceneComponent* Core = NewObject<USceneComponent>(this);
	Core->SetupAttachment(Cargo);
	Core->SetRelativeScale3D(FVector(CargoScale));
	Core->RegisterComponent();
	const FRotator Askew(Random.FRandRange(-12, 12), Random.FRandRange(-25, 25), Random.FRandRange(-12, 12));
	if (Key == TEXT("letters"))
	{
		Core->SetRelativeRotation(FRotator(80, 0, 0) + Askew);
		AddPart(this, Core, FVector::ZeroVector, PartShapes::Plate(FVector2D(16, 11), 4.5, 1.2, 0.4), Rust);
		AddPart(this, Core, FVector(0, 0, 4.2), PartShapes::Plate(FVector2D(16.6, 11.6), 1.2, 1.4, 0.4), Rust);
	}
	else if (Key == TEXT("photo"))
	{
		Core->SetRelativeRotation(FRotator(15, 0, 0) + Askew);
		AddPart(this, Core, FVector::ZeroVector, Lathe({ { 0, 0 }, { 4.6, 0 }, { 4.9, 0.6 }, { 4.9, 10 }, { 4.3, 11.2 }, { 4.3, 12 }, { 0, 12 } }, 20), BottleGlass);
		AddPart(this, Core, FVector(0, 0, 11.5), PartShapes::Disc(4.7, 1.6, 0.3), Rust);
	}
	else if (Key == TEXT("cafe"))
	{
		Core->SetRelativeRotation(FRotator(0, 0, 70) + Askew);  // бутылка лежит в захвате почти поперёк
		AddPart(this, Core, FVector::ZeroVector, Lathe({ { 0, 0 }, { 3.4, 0 }, { 3.6, 0.5 }, { 3.6, 15 }, { 3.0, 17.5 }, { 1.2, 19.5 }, { 1.1, 23 },
			{ 1.35, 23.4 }, { 1.3, 24.2 }, { 0, 24.3 } }, 16), BottleGlass);
	}
	else
	{
		Core->SetRelativeRotation(FRotator(90, 0, 0) + Askew);  // верх вещи, как она лежит в ящике, — к окну
		if (!AddInventoryItem(this, Core, Key))
		{
			UE_LOG(LogUnmoored, Warning, TEXT("Winch cargo %s has no model: only silt and weed come up"), *Key);
		}
	}

	// Где вещь в осях захвата; её верх — под захватом, посередине.
	FBox Box(ForceInit);
	TArray<USceneComponent*> Parts;
	Core->GetChildrenComponents(true, Parts);
	const FTransform ToCargo = Cargo->GetComponentTransform().Inverse();
	for (const USceneComponent* Part : Parts)
	{
		if (const UPrimitiveComponent* Mesh = Cast<UPrimitiveComponent>(Part))
		{
			Box += Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox().TransformBy(ToCargo);
		}
	}
	if (!Box.IsValid)
	{
		Box = FBox(FVector(-5), FVector(5));
	}
	const FVector Shift(-Box.GetCenter().X, -Box.GetCenter().Y, -Box.Max.Z);
	Core->SetRelativeLocation(Shift);
	Box = Box.ShiftBy(Shift);
	const FVector Size = Box.GetSize();

	// Со дна: ил и камни снизу, ракушки и мидии на боку к окну, водоросли с верха свисают ниже вещи.
	FPartMesh Mud;
	FPartMesh Stones;
	FPartMesh Shells;
	FPartMesh Mussels;
	FPartMesh Fronds;
	FPartMesh Tufts;
	const FVector Bottom(0, 0, Box.Min.Z);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const double Radius = FMath::Max3(Size.X, Size.Y, 8.0) * Random.FRandRange(0.22, 0.34);
		Mud.Add(PartShapes::Disc(Radius, 1.8, 1.2, Radius * 0.25, 9),
			FTransform(FRotator(Random.FRandRange(-20, 20), Random.FRandRange(0, 360), Random.FRandRange(-20, 20)),
				Bottom + FVector(Random.FRandRange(-0.3, 0.3) * Size.X, Random.FRandRange(-0.35, 0.35) * Size.Y, -1)));
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const double Radius = Random.FRandRange(1.8, 3.8);
		Stones.Add(PartShapes::Disc(Radius, Radius * 0.9, Radius * 0.4, Radius * 0.35, Random.RandRange(6, 8)),
			FTransform(FRotator(Random.FRandRange(-60, 60), Random.FRandRange(0, 360), Random.FRandRange(-60, 60)),
				Bottom + FVector(Random.FRandRange(-0.35, 0.35) * Size.X, Random.FRandRange(-0.4, 0.4) * Size.Y, -Radius * 0.6)));
	}
	const FRotator TowardWindow(90, 0, 0);  // ось Z формы — к окну, минус X
	for (int32 Index = 0; Index < 9; ++Index)
	{
		const double Radius = Random.FRandRange(0.6, 1.1);
		const FVector At(Box.Min.X + 1.2, Random.FRandRange(-0.3, 0.3) * Size.Y, Box.Min.Z + Random.FRandRange(0.15, 0.8) * Size.Z);
		Shells.Add(Lathe({ { Radius, 0 }, { Radius * 0.75, Radius * 0.7 }, { Radius * 0.45, Radius * 0.95 }, { Radius * 0.3, Radius * 0.8 } }, 8),
			FTransform(TowardWindow, At));
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FVector At(Box.Min.X + 1.0, Random.FRandRange(-0.35, 0.35) * Size.Y, Box.Min.Z + Random.FRandRange(0.05, 0.4) * Size.Z);
		const FQuat Turn = FQuat(FVector::ForwardVector, Random.FRandRange(0, 2 * PI)) * TowardWindow.Quaternion();
		Mussels.Add(PartShapes::Plate(FVector2D(3.4, 1.7), 1.1, 0.8, 0.5), FTransform(Turn, At));
	}
	for (int32 Index = 0; Index < 7; ++Index)
	{
		const bool bFront = Index < 2;  // две ленты ложатся на вещь спереди, остальные свисают из-за неё
		const FVector Start(bFront ? Box.Min.X - 0.4 : Box.Max.X + Random.FRandRange(-0.3, 0.3) * Size.X, Random.FRandRange(-0.5, 0.5) * Size.Y, -Random.FRandRange(0, 0.4) * Size.Z);
		AddKelp(Fronds, Random, Start, Random.RandRange(4, 6), Random.FRandRange(2.0, 3.4));
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector Start(Random.FRandRange(Box.Min.X, Box.Max.X), (Index % 2 ? 0.5 : -0.5) * Size.Y, Random.FRandRange(-0.6, -0.1) * Size.Z);
		AddKelp(Tufts, Random, Start, 2, 2.2);
	}
	AddPartMesh(this, Cargo, FVector::ZeroVector, Mud, Silt);
	AddPartMesh(this, Cargo, FVector::ZeroVector, Stones, Pebble);
	AddPartMesh(this, Cargo, FVector::ZeroVector, Shells, Barnacle);
	AddPartMesh(this, Cargo, FVector::ZeroVector, Mussels, Mussel);
	AddPartMesh(this, Cargo, FVector::ZeroVector, Fronds, Kelp);
	AddPartMesh(this, Cargo, FVector::ZeroVector, Tufts, Weed);
	Cargo->SetVisibility(Cargo->GetVisibleFlag(), true);  // новые детали — как захват сейчас

	// Весь груз в осях захвата — с илом, ракушками и водорослями.
	CargoBox = FBox(ForceInit);
	Cargo->GetChildrenComponents(true, Parts);
	for (const USceneComponent* Part : Parts)
	{
		if (const UPrimitiveComponent* Mesh = Cast<UPrimitiveComponent>(Part))
		{
			CargoBox += Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox().TransformBy(ToCargo);
		}
	}
	CargoRadius = FVector2D(FMath::Max(-CargoBox.Min.X, CargoBox.Max.X), FMath::Max(-CargoBox.Min.Y, CargoBox.Max.Y)).Size();

	// Под блоком находка проходит над краем воронки, а над воронкой не входит в стену рубки. Новая находка выше или толще
	// этого — меньше целиком (в логе предупреждение): иначе пересекла бы воронку или стену.
	const double Height = -CargoBox.Min.Z;
	CargoFit = FMath::Min3(1.0, (BlockZ() - HookHeight - FunnelRim - CargoGap) / FMath::Max(Height, 1.0),
		(FunnelCenter.X - ShipHull::CabinCm - CargoWallGap) / FMath::Max(-CargoBox.Min.X, 1.0));
	UE_LOG(LogUnmoored, Display, TEXT("Winch cargo %s: X %.1f..%.1f, Y %.1f..%.1f, Z %.1f..%.1f cm"), *Key,
		CargoBox.Min.X, CargoBox.Max.X, CargoBox.Min.Y, CargoBox.Max.Y, CargoBox.Min.Z, CargoBox.Max.Z);
	if (CargoFit < 1)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Winch cargo %s does not clear the funnel or the wall: shown at %.2f of its size"), *Key, CargoFit);
	}
}

void AWinchDrum::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Барабан крутится от ручки через шестерню; канат сходит с верха намотки к ролику направляющей.
	// Поворот барабана — по канату, а не по ручке: пока храповик проскальзывает, барабан отстаёт от ручки.
	const double Share = FMath::Clamp(Director->GetRopeShare(), 0.f, 1.f);
	const double DrumCrankDegrees = Share * GetBalance().WinchDepth / FMath::Max(GetBalance().CrankMetresPerTurn, 0.01f) * 360;
	Drum->SetRelativeRotation(FRotator(-DrumCrankDegrees * DrumTurnsPerCrank, 0, 0));  // канат вниз — верх барабана уходит к ролику
	const double CoilRadius = FMath::Lerp(CoilFullRadius, BarrelRadius + 2 * RopeRadius, Share);
	Coil->SetRelativeScale3D(FVector(CoilRadius / CoilFullRadius, CoilRadius / CoilFullRadius, 1));
	const FVector RollerOnPanel = PanelInStation().InverseTransformPosition(RollerCenter);
	const FVector Toward = FVector(RollerOnPanel.X - DrumCenter.X, 0, RollerOnPanel.Z - DrumCenter.Z).GetSafeNormal();
	const FVector Up(-Toward.Z, 0, Toward.X);  // сторона касательной сверху
	Stretch(RopeUp, DrumCenter + Up * CoilRadius, RollerOnPanel + Up * RollerRadius);

	// Стрелка счётчика: от верха до дна — три четверти круга по часовой.
	Needle->SetRelativeRotation(FRotator(0, (Share - 0.5) * DialSweep, 0));

	// За окном. Стрела: отданную рычагом находку несёт к воронке; у находки и с канатом за бортом смотрит в море, без дела —
	// вдоль борта к корме. Захват опускается с блока на длину каната (под водой его не видно, трос уходит в воду),
	// у воронки — в неё и обратно.
	const EWinchHook Grab = Director->GetHook();
	const bool bUnloading = Director->IsUnloading();
	const double Unload = Director->GetUnloadShare();
	if (Grab == EWinchHook::Find && CargoKey != Director->GetHookedKey())
	{
		BuildCargo(Director->GetHookedKey());
	}
	double Lower = 0;
	double Swallow = 0;  // доля входа находки в воронку: захват раскрылся — от нуля до единицы за CargoSwallowSeconds
	const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	if (bUnloading)
	{
		const double UnloadSeconds = GetBalance().WinchUnloadSeconds;
		const double SwallowSeconds = FMath::Min(double(Look.CargoSwallowSeconds), (1 - UnloadDrop) * UnloadSeconds);  // успеть, пока стрела у воронки
		Swallow = FMath::Clamp((Unload - UnloadDrop) * UnloadSeconds / FMath::Max(SwallowSeconds, 0.01), 0.0, 1.0);
		JibAngle = FMath::Lerp(OutboardDegrees, FunnelDegrees(), FMath::SmoothStep(0.0, UnloadSwing, Unload));
		Lower = Unload < UnloadDrop ? FMath::SmoothStep(UnloadSwing, UnloadLower, Unload) : 1 - FMath::SmoothStep(UnloadDrop, UnloadRaise, Unload);
		if (UnloadSeen < UnloadDrop && Unload >= UnloadDrop)
		{
			++DropCount;  // захват раскрылся над воронкой
		}
	}
	else
	{
		const bool bOut = Share > 0 || Grab != EWinchHook::Open || Director->CanLift();
		JibAngle = FMath::FInterpConstantTo(JibAngle, bOut ? OutboardDegrees : StowedDegrees, double(DeltaSeconds), JibDegreesPerSecond);
	}
	UnloadSeen = bUnloading ? Unload : 0;
	Slew->SetRelativeRotation(FRotator(0, JibAngle, 0));
	const FVector Block = Slew->GetRelativeLocation() + FRotator(0, JibAngle, 0).RotateVector(FVector(JibReach(), 0, JibRise)) - FVector(0, 0, SheaveRadius + 1);
	const double Entry = FunnelRim + CargoGap;  // низ находки на краю воронки
	const double Height = -CargoBox.Min.Z;
	const double Pressed = FMath::Min(double(CargoFit), (FunnelProfile[4].Offset - CargoMargin) / FMath::Max(CargoRadius, 1.0));  // проходит в устье
	const double Lowered = Entry + Pressed * Height + HookHeight;
	const double HookZ = Block.Z - Share * GetBalance().WinchDepth * CmPerMetre - Lower * (Block.Z - Lowered);
	const double CableEnd = FMath::Max(HookZ, double(WaterZ) - 60);
	Stretch(Cable, FVector(Block.X, Block.Y, CableEnd), Block);
	Hook->SetRelativeLocation(FVector(Block.X, Block.Y, HookZ));
	const bool bAbove = HookZ > WaterZ - 40;
	if (Hook->GetVisibleFlag() != bAbove)
	{
		Hook->SetVisibility(bAbove, true);  // только по перемене: с детьми SetVisibility перерисовывает их каждый раз
	}

	// Фонарь на стреле: горит, пока лебёдка в работе с канатом или находкой.
	const bool bLit = Ship->IsWorking(EConsumer::Winch) && (Share > 0 || Grab != EWinchHook::Open || bUnloading);
	const float Lit = FMath::FInterpConstantTo(LampShare, bLit ? 1.f : 0.f, FApp::GetDeltaTime(), 1.f / LampFadeSeconds);
	if (Lit != LampShare)
	{
		LampShare = Lit;
		WorkLamp->SetIntensity(Look.WinchLampCandelas * LampShare);
		SetBasicShapeColor(WorkLens, FMath::Lerp(LensOff, LensOn, LampShare));
	}

	// Находка — под захватом. Над воронкой захват опускает её на край и давит: она уменьшается к устью (низ — на краю).
	// Раскрылся — она уходит вглубь, а низ её не опускается туда, где раструб уже неё (CargoFloor).
	double Scale = CargoFit;
	FVector At(Block.X, Block.Y, HookZ - HookHeight);
	if (bUnloading && Swallow <= 0)
	{
		Scale = FMath::Clamp((At.Z - Entry) / FMath::Max(Height, 1.0), Pressed, double(CargoFit));
	}
	else if (bUnloading)
	{
		const double Sunk = FMath::Pow(Swallow, double(Look.CargoSwallowEase));
		Scale = Pressed * (1 - Sunk);
		const double Bottom = FMath::Max(FMath::Lerp(Entry, CargoFloor(0), Sunk), CargoFloor(Scale * CargoRadius + CargoMargin));
		At = FVector(FunnelCenter.X, FunnelCenter.Y, Bottom + Scale * Height);
	}
	Cargo->SetRelativeLocation(At);
	Cargo->SetRelativeScale3D(FVector(FMath::Max(Scale, 0.01)));
	const bool bCargo = bAbove && (Grab == EWinchHook::Find || (bUnloading && Swallow < 1));
	if (Cargo->GetVisibleFlag() != bCargo)
	{
		Cargo->SetVisibility(bCargo, true);
	}
}

AWinchCrank::AWinchCrank()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AWinchCrank::BeginPlay()
{
	Super::BeginPlay();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();

	// Ручку берут за любую её часть: невидимый круг во весь размах плеча.
	AddHitBox(this, RootComponent, TEXT("Cylinder"), CrankCenter + FVector(0, 0, 3), FVector(CrankHitDiameter, CrankHitDiameter, 6));

	// Литое основание с бобышкой подшипника.
	FPartMesh Base;
	Base.Add(PartShapes::Disc(5.6, 0.6, 0.2));
	Base.Add(PartShapes::Disc(2.2, CrankPivotZ - 0.6, 0.3), FTransform(FVector(0, 0, 0.6)));
	AddPartMesh(this, RootComponent, CrankCenter, Base, CastIron);

	// Плечо с гайкой на оси и рукоять: стальная шпилька, бакелитовая ручка к игроку.
	Pivot = NewObject<USceneComponent>(this);
	Pivot->SetupAttachment(RootComponent);
	Pivot->SetRelativeLocation(CrankCenter + FVector(0, 0, CrankPivotZ));
	Pivot->RegisterComponent();
	FPartMesh Arm;
	Arm.Add(PartShapes::Plate(FVector2D(CrankArm + 2.4, 1.8), 0.9, 0.85, 0.25), FTransform(FVector(CrankArm / 2, 0, 0)));
	Arm.Add(PartShapes::Disc(1.2, 0.6, 0.15, 0, 6), FTransform(FVector(0, 0, 0.9)));
	AddPartMesh(this, Pivot, FVector::ZeroVector, Arm, CastIron);
	AddPart(this, Pivot, FVector(CrankArm, 0, 0.9), PartShapes::Disc(0.35, 0.8, 0.1), Steel);
	FPartShape Grip;
	Grip.Sides = 20;
	Grip.Profile = { { 0.3, 0 }, { 0.75, 0.1 }, { 0.95, 1.5 }, { 0.85, 3.3 }, { 0.95, 3.9 }, { 0.6, 4.4 }, { 0, 4.5 } };
	AddPart(this, Pivot, FVector(CrankArm, 0, 1.7), Grip, Finishes::Bakelite);
}

void AWinchCrank::Dragged(const FVector2D& Delta)
{
	// Курсор водит по кругу вокруг оси ручки на экране: на сколько градусов он обошёл её за кадр, столько и просит ручка.
	// По часовой на экране (ось Y экрана вниз) — плюс.
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	int32 Width = 0;
	int32 Height = 0;
	FVector2D Cursor;
	FVector2D Axis;
	if (!Player || !Player->GetMousePosition(Cursor.X, Cursor.Y) || !Player->ProjectWorldLocationToScreen(Pivot->GetComponentLocation(), Axis))
	{
		return;
	}
	Player->GetViewportSize(Width, Height);
	const FVector2D Now = Cursor - Axis;
	const FVector2D Before = Now - Delta * Width;
	const double MinRadius = CrankMinRadiusShare * Width;
	if (Now.Size() < MinRadius || Before.Size() < MinRadius)
	{
		return;
	}
	Director->TurnCrank(FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(Before, Now), FVector2D::DotProduct(Before, Now))));
}

void AWinchCrank::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Pivot->SetRelativeRotation(FRotator(0, Director->GetCrankAngle(), 0));  // по часовой для игрока — рыскание растёт
}

EPressable AWinchCrank::GetPressable() const
{
	return Director->CanTurnCrank() ? EPressable::Drag : EPressable::Locked;
}

AWinchLever::AWinchLever()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AWinchLever::BeginPlay()
{
	Super::BeginPlay();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();

	PressPart = AddHitBox(this, RootComponent, TEXT("Cube"), LeverHitCenter, LeverHitSize);
	Lamp = AddLamp(this, RootComponent, LampCenter, LampRadius);
	Angle = Director->GetHook() == EWinchHook::Open ? LeverOpenDegrees : 0;

	// Модели нет — рычаг без вида: щелчок ловит невидимая фигура, захват показывает лампа.
	UStaticMesh* Base = LoadObject<UStaticMesh>(nullptr, KnifeBasePath);
	UStaticMesh* Bail = LoadObject<UStaticMesh>(nullptr, KnifeHandlePath);
	if (!Base || !Bail)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Prop Knife skipped: model %s was not found"), KnifeBasePath);
		return;
	}
	Handle = NewObject<USceneComponent>(this);
	Handle->SetupAttachment(RootComponent);
	Handle->SetRelativeLocationAndRotation(KnifeHinge, FRotator(Angle, 0, 0));
	Handle->RegisterComponent();
	for (const TPair<UStaticMesh*, USceneComponent*>& Part : { TPair<UStaticMesh*, USceneComponent*>(Base, RootComponent), TPair<UStaticMesh*, USceneComponent*>(Bail, Handle) })
	{
		UStaticMeshComponent* Model = NewObject<UStaticMeshComponent>(this);
		Model->SetStaticMesh(Part.Key);
		Model->SetupAttachment(Part.Value);
		Model->SetRelativeLocationAndRotation(Part.Value == RootComponent ? KnifeHinge : FVector::ZeroVector, ModelToPanel);
		Model->SetRelativeScale3D(FVector(KnifeScale));
		Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // щелчок ловит невидимая фигура
		Model->SetCastShadow(false);
		Model->RegisterComponent();
	}
}

void AWinchLever::Pressed()
{
	Director->PullWinchLever();
}

void AWinchLever::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const EWinchHook Hook = Director->GetHook();
	Angle = FMath::FInterpConstantTo(Angle, Hook == EWinchHook::Open ? LeverOpenDegrees : 0., FApp::GetDeltaTime(), LeverSwingDegreesPerSecond);
	if (Handle)
	{
		Handle->SetRelativeRotation(FRotator(Angle, 0, 0));
	}
	SetBasicShapeColor(Lamp, Hook == EWinchHook::Find || Director->IsUnloading() ? LampFind : (Hook == EWinchHook::Empty ? LampEmpty : LampOff));  // пока стрела несёт находку к воронке — зелёная
}

EPressable AWinchLever::GetPressable() const
{
	return Director->CanPullWinchLever() ? EPressable::Press : EPressable::Locked;
}
