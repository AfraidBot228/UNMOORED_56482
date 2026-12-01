#include "Bridge/BridgeRoom.h"

#include "Bridge/Ambient.h"
#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/Desk.h"
#include "Bridge/PanelText.h"
#include "Bridge/PhaseLight.h"
#include "Bridge/ShipHull.h"
#include "Kismet/GameplayStatics.h"
#include "Bridge/BridgePawn.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GameData.h"
#include "Engine/CollisionProfile.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureLightProfile.h"
#include "Cutscene/CutsceneSystem.h"
#include "Engine/World.h"
#include "Instruments/DoorBolt.h"
#include "Instruments/InstrumentParts.h"
#include "Menu/MenuVoyage.h"
#include "Misc/App.h"
#include "Monster/MonsterSystem.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"

// Где задано положение детали.
enum class EPartSpace
{
	Room,     // в координатах кабины, деталь одна
	Station,  // в координатах поста: X смотрит на стену поста
	Panel,    // в плоскости рабочей панели стола поста
};

// Одна строка таблицы — одна деталь. Деталь поста или панели ставится на каждый пост, отмеченный в Stations.
struct FBridgePart
{
	const TCHAR* Name;
	const TCHAR* Shape;  // имя фигуры в /Engine/BasicShapes/
	EPartSpace Space;
	int32 Stations;      // набор постов: сумма чисел OnRadio, OnCourse, OnFinds, OnInventory
	FVector Center;      // см
	FVector Size;        // см
	FLinearColor Color;
};

namespace
{
	// Дверь открывается наружу, на корму (план — ShipHull::DoorHingeAt): петли — у правого косяка, ось — у наружной стороны
	// полотна. Оси поста «Инвентарь» — оси кабины, повёрнутые на 180°. Засов — свой прибор (ADoorBolt): его выбивает монстр,
	// когда рвёт дверь на себя (скилл-чеки, задача 42); дверь он держит через скобу на полотне (DoorLeafStaple).
	const FVector DoorHinge(-ShipHull::DoorHingeAt.X, -ShipHull::DoorHingeAt.Y, 0);
	const TCHAR* DoorLeafName = TEXT("DoorLeaf");  // все детали полотна: имя с этого начинается

	// Иллюминатор в полотне двери (оси поста «Инвентарь»): середина, просвет, латунный фланец с болтами — он стоит
	// перед невидимой пластиной стука (ADoorKnocker), чтобы щелчок по иллюминатору ловил он, а не дверь.
	const FVector PortholeCenter(185.5, 0, 162);
	const double PortholeRadius = 13.5;
	const double FlangeRadius = 20.5;     // закрывает углы квадратного выреза в полотне (±14 см)
	const double FlangeHeight = 3;
	const double SleeveDepth = 3.4;       // втулка в толщине полотна: в вырезе не видно его торцов
	const int32 FlangeBolts = 8;
	const double FlangeBoltCircle = 17;

	// Столы постов (Bridge/Desk), порядок — как в EStation. Боковые столы не доходят до кормы: между ними проход к двери.
	// Передние углы столов сходятся «на ус»: профили одинаковые, и тела пересекаются по диагонали угла.
	// «Инвентарь» придвинут к кормовой стене и стоит слева от двери. Вырез в панели — только у «Находок»: в нём модуль
	// лебёдки (AWinchDrum, его размеры — те же).
	const FDeskStyle Desks[StationCount] =
	{
		// Имя                    От     До    Боковины       К стене Панель: ноль, края   Щиток  Кромка             Эмаль, если нет скана
		{ TEXT("RadioDesk"),      -95,   128,  true,  false,  0,      0,    -80, 80,   0,     EDeskTrim::Ledge,  FLinearColor(0.32f, 0.30f, 0.26f) },
		{ TEXT("CourseDesk"),     -128,  128,  false, false,  0,      0,    -80, 80,   0,     EDeskTrim::Lip,    FLinearColor(0.16f, 0.24f, 0.24f) },
		{ TEXT("FindsDesk"),      -128,  95,   false, true,   0,      0,    -80, 80,   0,     EDeskTrim::Hazard, FLinearColor(0.07f, 0.075f, 0.08f), FBox2D(FVector2D(23, -30), FVector2D(45, 30)) },
		{ TEXT("InventoryDesk"),  -188,  -50,  true,  true,   62,     -103, -80, 48,   -78,   EDeskTrim::Lip,    FLinearColor(0.17f, 0.19f, 0.11f) },
	};

	// Щиток под столешницей: середина крышки по высоте и откуда на неё смотрит камера (в осях щитка: X вверх, Z к игроку).
	// У «Инвентаря» глаз выше и правее: прямо перед его щитком кончается стол «Находок».
	const double HatchZ = 38;
	const FVector HatchEyes[StationCount] = { FVector(26, 0, 50), FVector(26, 0, 50), FVector(26, 0, 50), FVector(36, 12, 38) };

	// Шкаф щитка под столешницей — модель с Sketchfab (README.md, Tools/import_bridge_models.py): корпус с автоматами
	// и проводкой внутри и дверца. Ноль модели — петли дверцы внизу слева; в модели X — вправо, Z — вверх, Y — к игроку;
	// шкаф 34 × 50 см. Здесь — где петли в осях щитка (X вверх, Y вправо, Z к игроку): шкаф посередине места,
	// перёд на 4 см перед тумбой, остальное утоплено в неё. Щелчок ловит невидимая коробка перед дверцей — её ставит
	// щиток починки (ARepairHatch): пока камера у щитка, коробка убрана, и щелчок доходит до деталей внутри.
	const TCHAR* BreakerCabinetPath = TEXT("/Game/Fab/Zhecheva_Breaker_Panel/BreakerCabinet.BreakerCabinet");
	const TCHAR* BreakerDoorPath = TEXT("/Game/Fab/Zhecheva_Breaker_Panel/BreakerDoor.BreakerDoor");
	const FVector BreakerHinge(-25, -18.15, 3.6);
	const FVector BreakerDoorOffset(3.4, 0, 1.3);  // дверца модели уже проёма: на столько вправо и вверх — посередине (оси модели)

	// Тумблер питания на столе — место PadPower (оси панели).
	const FVector2D PowerPadCenter(11.5, -59);

	// Выключатель света — на кормовой стене справа от двери (оси поста «Инвентарь»), коробка выключателя под ним:
	// между скобой засова (до Y 50,5) и снимком на полке, ни с тем, ни с другим не сливаясь.
	// Камера подходит так, чтобы в кадре были и выключатель, и иллюминатор двери.
	const FVector LightSwitchCenter(185.9, 61, 138);
	const FVector LightSwitchEye(-65.9, -21, 12);
	const FVector LightSwitchLook(0.1, -16, 12);   // середина кадра — на коробке двери, а не на самой двери

	// Гнездо для деталей — лицевая сторона щитка FuseBox (оси поста «Инвентарь»): правее барометра, левее куртки.
	const FVector SocketCenter(181, 110, 150);

	// Дверь: камера встаёт в 94 см от полотна и видит иллюминатор, засов и верх двери; середина кадра — под фланцем
	// иллюминатора, на самой двери. Иллюминатор — в 30 см от фланца.
	const FVector DoorSpotCenter(186, 0, 137);
	const FVector DoorEye(-94, 0, 15);
	const FVector PortholeEye(-32, 0, 0);

	// Лампа под потолком в центре кабины: тусклый тёплый свет. Яркость и цвет ламп — в look.json.
	const FVector LampLocation(0, 0, 205);
	const float LampRadiusCm = 700.f;
	const float LampFadeSpeed = 4.f;     // лампа гаснет за доли секунды
	const float LampReturnSpeed = 0.8f;  // и загорается снова плавно, за пару секунд
	const float LowChargeLampShare = 0.35f;  // при низком заряде лампа тускнеет до этой доли
	// Контактные тени: короткий луч по кадру от каждой точки к лампе дорисовывает мелкие тени под ручками и кнопками,
	// которые карта теней лампы слишком груба поймать. Длина — доля экрана.
	const float LampContactShadow = 0.03f;

	// Луч прожектора на крыше (BridgeProps) — на воду впереди: вода в 10–20 м от носа, палуба — в метре, и одним светом
	// палуба пересветилась бы. Поэтому у воды свой свет того же цвета, из стекла прожектора вперёд и вниз, и он освещает
	// только воду (канал освещения 1, см. AOcean): в кабину сквозь стены он не попадёт. В тумане луч виден.
	const FVector SearchlightBeamLocation(236, 84, 172);
	const FRotator DeckWaterAim(-18, -6, 0);
	const float DeckWaterConeDegrees = 50.f;
	const float DeckWaterInnerConeDegrees = 25.f;
	const float DeckWaterRadiusCm = 3000.f;

	// Подсветка панели: слабый янтарный свет над приборами, горит вместе со светом кабины. Положение — над серединой панели.
	const FVector GlowLocation(24, 0, 45);
	const float GlowRadiusCm = 220.f;

	// Название поста — шильдик на передней кромке стола: латунная пластинка под 45° с гравировкой (UPanelText::AddPlate),
	// шириной по названию; на кромке ей отведено TitleRoomCm.
	const double TitleRoomCm = 21;
	// Точка на скруглении кромки, оси поста (X, Z): там, где скругление (Lip, Ledge в Bridge/Desk.cpp) смотрит под 45°;
	// глубже — середина пластинки уходит под дерево или металл кромки.
	const FVector2D TitleOnLip(71.9, 74.5);
	const FVector2D TitleOnLedge(60.4, 74.2);    // то же у широкой деревянной столешницы «Эфира»
	const float TitleTilt = 45.f;

	const FLinearColor Deck(0.04f, 0.04f, 0.04f);
	const FLinearColor Steel(0.10f, 0.13f, 0.13f);
	// Подложки приборов — один тёмный металл с тонкой латунной рамкой: цвет на панели несут лампы и шкалы, а не заливка.
	// Листы с текстом (находки) остаются бумажными: на них тёмные чернила.
	const FLinearColor PadMetal(0.050f, 0.055f, 0.060f);
	const FLinearColor PadFrame(0.20f, 0.14f, 0.06f);
	const FLinearColor TapePaper(0.35f, 0.32f, 0.24f);
	const double PadFrameWidth = 0.5;  // рамка шире подложки на столько с каждой стороны, см
	const double PadFrameDrop = 0.1;   // и ниже её на столько

	// Обстановка: трубы, короба, дверь, нос буксира за передним окном, борта и корма за дверью.
	const FLinearColor Copper(0.22f, 0.11f, 0.05f);
	const FLinearColor Iron(0.035f, 0.035f, 0.035f);
	const FLinearColor Brass(0.20f, 0.14f, 0.06f);
	const FLinearColor DeckSteel(0.05f, 0.06f, 0.07f);
	const FLinearColor DeckLamp(1.00f, 0.60f, 0.22f);  // яркий цвет светится сам: палубный огонь на мачте носа
	const FLinearColor BulbLit(1.00f, 0.62f, 0.28f);   // плафон над постом при полном свете

	// Живой фон: подвешенное качается от качки (HangSway в Bridge/Ambient) — в Gain раз сильнее судна и позже на Lag.
	// Плафон над каждым постом висит на тяге с потолка (оси поста): колпак, под ним лампочка, цвет ей задаёт Tick по
	// яркости лампы кабины. Висит низко, у верхнего края кадра (взгляд у поста опущен на 18°, верх кадра — 11° над
	// горизонтом), и левее середины — у стойки окна, а не перед мачтой и флагом; перед кабельным коробом над окном,
	// чтобы колпак его не задевал и в самом сильном качании. У кормы — над столом, не над дверью. Куртка висит на крючке
	// (CoatHook) и качается вокруг него только с борта на борт: к стене некуда.
	const FVector PendantTop(170, -60, 220);
	const double AftPendantY = -119;
	const double PendantRodCm = 36;
	const float PendantSwayGain = 4.f;
	const float PendantLagSeconds = 0.6f;
	const FVector CoatHang(181, 150, 182);
	const float CoatSwayGain = 3.f;
	const float CoatLagSeconds = 1.2f;

	// Судно снаружи (план — Bridge/ShipHull, оси кабины). Вдоль рубки борт с фальшбортом — одна плита от дна (ниже воды)
	// до планширя. Корму за рубкой — палубу, борт, леера, буксирные дуги и оборудование — строит AShipExterior; здесь
	// остаются фонарь над дверью и модели на ней (бухта каната, спасательный круг).
	const double HullBottomZ = -230;
	const double HullZ = (HullBottomZ + ShipHull::SideRailZ) / 2;
	const double HullHeight = ShipHull::SideRailZ - HullBottomZ;
	const double AlongCabin = ShipHull::BowCm;   // полудлина фальшборта вдоль рубки
	const double CapWidth = 14;                  // планширь — полоса поверх фальшборта
	const double CapHeight = 4;
	const double CapZ = ShipHull::SideRailZ + CapHeight / 2;
	const double SideDeckInner = ShipHull::SideCm - ShipHull::BulwarkHalfCm;   // палуба — до внутренней стороны фальшборта
	const double SideDeckWidth = SideDeckInner - ShipHull::CabinCm;
	const double SideDeckY = (SideDeckInner + ShipHull::CabinCm) / 2;
	const double SideDeckLength = ShipHull::BowCm + ShipHull::CabinCm;          // от кормовой стены рубки до бака
	const double SideDeckX = (ShipHull::BowCm - ShipHull::CabinCm) / 2;
	const TCHAR* SternBulbName = TEXT("SternBulb");
	const TCHAR* SternPrefix = TEXT("Stern");

	// Свет над кормой (оси кабины). Небо: прожектор высоко над серединой кормы смотрит вниз, его конус накрывает палубу
	// и не достаёт до рубки; яркость и цвет — по фазе, как отсвет окон (ABridgePawn::GetGrade). Фонарь над дверью смотрит
	// назад и вниз с высоты стойки над кромкой крыши (там же его показывает главное меню, AMenuStage): палубу он освещает
	// так же, как с высоты двери, а голова того, кто стоит у двери, — в метре с лишним от него, а не в двадцати
	// сантиметрах, и не выгорает в белое. Оба светят только в канал 2 и без тени — дешёвые.
	const FVector SternSkyLocation(-560, 0, 430);
	const float SternSkyConeDegrees = 42.f;
	const float SternSkyRadiusCm = 600.f;
	const FVector SternLampLocation(-218, 0, 290);
	const FRotator SternLampAim(-50, 180, 0);
	const float SternLampConeDegrees = 62.f;
	const float SternLampInnerConeDegrees = 35.f;
	const float SternLampRadiusCm = 800.f;

	const EPartSpace Room = EPartSpace::Room;
	const EPartSpace Station = EPartSpace::Station;
	const EPartSpace Panel = EPartSpace::Panel;

	// Наборы постов для столбца «Посты».
	const int32 OnRadio = 1 << int32(EStation::Radio);
	const int32 OnCourse = 1 << int32(EStation::Course);
	const int32 OnFinds = 1 << int32(EStation::Finds);
	const int32 OnInventory = 1 << int32(EStation::Inventory);
	const int32 OnAll = OnRadio | OnCourse | OnFinds | OnInventory;
	const int32 OnWindows = OnRadio | OnCourse | OnFinds;  // посты с окном
	const int32 Once = 0;                                  // деталь кабины, не поста

	// Оси кабины: X — вперёд, к носу; Y — вправо; Z — вверх. Ноль — на полу под глазами игрока.
	// Оси поста — те же, повёрнутые к его стене. Оси панели описаны у ABridgeRoom::GetPanelRoot.
	// Подложки Pad* отмечают места приборов; какой прибор на каком посту, сказано в AUnmooredGameMode::StartPlay.
	const FBridgePart BridgeParts[] =
	{
		// Имя                        Фигура        Где      Посты        Центр, см                 Размер, см               Цвет
		// Коробка кабины: стены стоят в двух метрах от центра
		{ TEXT("Floor"),              TEXT("Cube"), Room,    Once,        FVector(0, 0, -5),        FVector(400, 400, 10),   Deck },
		{ TEXT("Ceiling"),            TEXT("Cube"), Room,    Once,        FVector(0, 0, 225),       FVector(400, 400, 10),   Steel },

		// Стена с окном во всю ширину: проём от Y = -150 до 150 и от Z = 100 до 189. Три рамы со стёклами в нём строит ABridgeWindow
		{ TEXT("WindowSill"),         TEXT("Cube"), Station, OnWindows,   FVector(195, 0, 50),      FVector(10, 400, 100),   Steel },
		{ TEXT("WindowHeader"),       TEXT("Cube"), Station, OnWindows,   FVector(195, 0, 204.5),   FVector(10, 400, 31),    Steel },
		{ TEXT("WindowPillarLeft"),   TEXT("Cube"), Station, OnWindows,   FVector(195, -175, 144.5), FVector(10, 50, 89),    Steel },
		{ TEXT("WindowPillarRight"),  TEXT("Cube"), Station, OnWindows,   FVector(195, 175, 144.5),  FVector(10, 50, 89),    Steel },

		// Глухая кормовая стена с проёмом двери (Y от -47 до 47, до высоты 200)
		{ TEXT("BlindWall"),          TEXT("Cube"), Station, OnInventory, FVector(195, -123.5, 110), FVector(10, 153, 220),  Steel },
		{ TEXT("BlindWall"),          TEXT("Cube"), Station, OnInventory, FVector(195, 123.5, 110),  FVector(10, 153, 220),  Steel },
		{ TEXT("BlindWall"),          TEXT("Cube"), Station, OnInventory, FVector(195, 0, 210),      FVector(10, 94, 20),    Steel },

		// Дверь: заперта изнутри, поперёк неё засов. Коробка обнимает проём, в полотне — вырез под иллюминатор (AddPorthole).
		// Полотно вровень с внутренней стороной коробки, над порогом, и открывается наружу: петли — снаружи у правого косяка,
		// на оси DoorHinge (изнутри их не видно)
		{ TEXT("DoorFrame"),          TEXT("Cube"), Station, OnInventory, FVector(193, -44, 100),   FVector(14, 6, 200),     Iron },
		{ TEXT("DoorFrame"),          TEXT("Cube"), Station, OnInventory, FVector(193, 44, 100),    FVector(14, 6, 200),     Iron },
		{ TEXT("DoorFrame"),          TEXT("Cube"), Station, OnInventory, FVector(193, 0, 197),     FVector(14, 94, 6),      Iron },
		{ TEXT("DoorSill"),           TEXT("Cube"), Station, OnInventory, FVector(193, 0, 2),       FVector(14, 82, 4),      Iron },
		{ TEXT("DoorLeaf"),           TEXT("Cube"), Station, OnInventory, FVector(187, 0, 76),      FVector(3, 82, 144),     Steel },
		{ TEXT("DoorLeaf"),           TEXT("Cube"), Station, OnInventory, FVector(187, 0, 185),     FVector(3, 82, 18),      Steel },
		{ TEXT("DoorLeaf"),           TEXT("Cube"), Station, OnInventory, FVector(187, -27.5, 162), FVector(3, 27, 28),      Steel },
		{ TEXT("DoorLeaf"),           TEXT("Cube"), Station, OnInventory, FVector(187, 27.5, 162),  FVector(3, 27, 28),      Steel },
		{ TEXT("DoorHinge"),          TEXT("Cylinder"), Station, OnInventory, FVector(DoorHinge.X, DoorHinge.Y, 30),  FVector(3, 3, 12), Iron },
		{ TEXT("DoorHinge"),          TEXT("Cylinder"), Station, OnInventory, FVector(DoorHinge.X, DoorHinge.Y, 170), FVector(3, 3, 12), Iron },
		// Скобы засова — на стойках коробки и стене за ними (до стены, а не в воздухе перед ней); правая не заходит
		// на коробку выключателя (Y от 52). Дверь открывается наружу, поэтому держит её скоба на самом полотне у свободного
		// края: засов проходит сквозь неё и выходит из неё, только когда отодвинут почти весь. Снаружи у того же края — ручка:
		// за неё монстр рвёт дверь на себя (DoorGrip в Bridge/MonsterFigure.cpp). Скоба и ручка ходят с полотном, щелчков не ловят.
		{ TEXT("DoorBracketLeft"),    TEXT("Cube"), Station, OnInventory, FVector(185.25, -47, 128), FVector(9.5, 7, 14),    Brass },
		{ TEXT("DoorBracketRight"),   TEXT("Cube"), Station, OnInventory, FVector(185.25, 47, 128),  FVector(9.5, 7, 14),    Brass },
		{ TEXT("DoorLeafStaple"),     TEXT("Cube"), Station, OnInventory, FVector(182.5, -37, 133),  FVector(6, 4, 2),       Iron },
		{ TEXT("DoorLeafStaple"),     TEXT("Cube"), Station, OnInventory, FVector(182.5, -37, 123),  FVector(6, 4, 2),       Iron },
		{ TEXT("DoorLeafStaple"),     TEXT("Cube"), Station, OnInventory, FVector(180.25, -37, 128), FVector(1.5, 4, 12),    Iron },
		{ TEXT("DoorLeafPull"),       TEXT("Cube"), Station, OnInventory, FVector(190.5, -30, 98),   FVector(4, 3, 2.5),     Iron },
		{ TEXT("DoorLeafPull"),       TEXT("Cube"), Station, OnInventory, FVector(190.5, -30, 122),  FVector(4, 3, 2.5),     Iron },
		{ TEXT("DoorLeafPull"),       TEXT("Cube"), Station, OnInventory, FVector(193.25, -30, 110), FVector(1.5, 3, 26),    Iron },

		// Судно вокруг рубки — по плану Bridge/ShipHull (оси кабины): вдоль бортов рубки — палуба на уровне пола кабины,
		// фальшборт с планширем, ниже него борт уходит в воду. Из окон видно только верх фальшборта: палуба ниже подоконника.
		// Детали Stern* (корма и всё, что за рубкой) — в канале освещения 2: их освещают свет неба над кормой, фонарь над
		// дверью и лампа кабины — сквозь проём и иллюминатор; подсветка панелей, которая светит без тени, сквозь стену не проходит.
		{ TEXT("SideDeck"),           TEXT("Cube"), Room,    Once,        FVector(SideDeckX, -SideDeckY, -5), FVector(SideDeckLength, SideDeckWidth, 10), DeckSteel },
		{ TEXT("SideDeck"),           TEXT("Cube"), Room,    Once,        FVector(SideDeckX, SideDeckY, -5),  FVector(SideDeckLength, SideDeckWidth, 10), DeckSteel },
		{ TEXT("Bulwark"),            TEXT("Cube"), Room,    Once,        FVector(0, -ShipHull::SideCm, HullZ),  FVector(2 * AlongCabin, 2 * ShipHull::BulwarkHalfCm, HullHeight), Steel },
		{ TEXT("Bulwark"),            TEXT("Cube"), Room,    Once,        FVector(0, ShipHull::SideCm, HullZ),   FVector(2 * AlongCabin, 2 * ShipHull::BulwarkHalfCm, HullHeight), Steel },
		{ TEXT("RailCap"),            TEXT("Cube"), Room,    Once,        FVector(0, -ShipHull::SideCm, CapZ),   FVector(2 * AlongCabin, CapWidth, CapHeight), Iron },
		{ TEXT("RailCap"),            TEXT("Cube"), Room,    Once,        FVector(0, ShipHull::SideCm, CapZ),    FVector(2 * AlongCabin, CapWidth, CapHeight), Iron },

		// Корма за дверью: открытая палуба буксира (только вид, как из окна: игрок туда не выходит). Палубу, леера, буксирные
		// дуги и оборудование (гак на тумбе, кнехты, шпиль, люк, грибок вентиляции, палубный фонарь) строит AShipExterior,
		// бухта каната и спасательный круг — модели (BridgeProps); здесь — фонарь над дверью снаружи. Сюда в сценах
		// приходит монстр — из воды через кормовой поручень.
		{ TEXT("SternLampBox"),       TEXT("Cube"), Room,    Once,        FVector(-206, 0, 214),    FVector(10, 22, 10),     Iron },
		{ SternBulbName,              TEXT("Sphere"), Room,  Once,        FVector(-212, 0, 208),    FVector(9, 12, 7),       Iron },

		// Выключатель света на стене справа от двери: коробка, на ней тумблер (APowerSwitch, GetSwitchRoot)
		{ TEXT("LightSwitchBox"),     TEXT("Cube"), Station, OnInventory, FVector(188, 61, 138),    FVector(4, 14, 18),      Iron },

		// Плафоны над постами висят на тягах с потолка и качаются: их строит AddPendants.

		// Трубы и короба на стенах: медные стояки у окон (от подоконника до кабельного короба), хомуты — до стены,
		// кабельный короб под потолком (на кормовой стене он обходит дверь: полотно открывается выше его низа), щиток у двери
		{ TEXT("PipeLeft"),           TEXT("Cylinder"), Station, OnWindows, FVector(185, -166, 144.5), FVector(6, 6, 89),    Copper },
		{ TEXT("PipeRight"),          TEXT("Cylinder"), Station, OnWindows, FVector(185, 166, 144.5), FVector(6, 6, 89),     Copper },
		{ TEXT("PipeRightThin"),      TEXT("Cylinder"), Station, OnWindows, FVector(186, 176, 144.5), FVector(3, 3, 89),     Iron },
		{ TEXT("PipeClampLeft"),      TEXT("Cube"), Station, OnWindows,   FVector(187.5, -166, 150), FVector(5, 9, 3),       Iron },
		{ TEXT("PipeClampRight"),     TEXT("Cube"), Station, OnWindows,   FVector(187.5, 170, 150), FVector(5, 17, 3),       Iron },
		{ TEXT("HeaderDuct"),         TEXT("Cube"), Station, OnWindows,   FVector(187, 0, 192),     FVector(6, 400, 6),      Iron },
		{ TEXT("HeaderDuct"),         TEXT("Cube"), Station, OnInventory, FVector(187, -123.5, 192), FVector(6, 153, 6),     Iron },
		{ TEXT("HeaderDuct"),         TEXT("Cube"), Station, OnInventory, FVector(187, 123.5, 192), FVector(6, 153, 6),      Iron },
		// Щиток справа от двери, между барометром и курткой: гнездо для деталей (AUpgradeSocket, GetSocketRoot).
		{ TEXT("FuseBox"),            TEXT("Cube"), Station, OnInventory, FVector(185, 110, 150),   FVector(8, 24, 40),      Iron },
		{ TEXT("WindowLedge"),        TEXT("Cube"), Station, OnWindows,   FVector(186, 0, 99),      FVector(12, 300, 3),     Brass },

		// Нос буксира за передним окном (бак, мачта, огни) и всё снаружи у бортов — AShipExterior. Прожектор и его свет на воде —
		// свет судна: он гаснет вместе со светом кабины (Tick).
		// Кронштейн прожектора (модель — в BridgeProps): с передней кромки крыши над правым передним окном спущены две тяги,
		// на них площадка; выше линии окна — поперечина и упор в стену, их из кабины не видно.
		{ TEXT("SearchlightPlatform"), TEXT("Cube"), Station, OnCourse,   FVector(228, 85, 149),    FVector(30, 34, 2),      Iron },
		{ TEXT("SearchlightRod"),     TEXT("Cube"), Station, OnCourse,    FVector(228, 66, 190),    FVector(3, 3, 84),       Iron },
		{ TEXT("SearchlightRod"),     TEXT("Cube"), Station, OnCourse,    FVector(228, 104, 190),   FVector(3, 3, 84),       Iron },
		{ TEXT("SearchlightRod"),     TEXT("Cube"), Station, OnCourse,    FVector(228, 85, 230),    FVector(4, 44, 4),       Iron },
		{ TEXT("SearchlightRod"),     TEXT("Cube"), Station, OnCourse,    FVector(214, 85, 230),    FVector(28, 4, 4),       Iron },

		// Полка за столом «Эфир» под декор поста (военный терминал и радиостанция) и её стойки; опущена вместе со столом
		{ TEXT("MonitorShelf"),       TEXT("Cube"), Station, OnRadio,     FVector(156, 80, 104),    FVector(58, 70, 4),      Iron },
		{ TEXT("MonitorShelfLeg"),    TEXT("Cube"), Station, OnRadio,     FVector(181, 50, 51),     FVector(4, 4, 102),      Iron },
		{ TEXT("MonitorShelfLeg"),    TEXT("Cube"), Station, OnRadio,     FVector(181, 110, 51),    FVector(4, 4, 102),      Iron },

		// Полка за правым краем стола «Курс» под радар (декор) и её стойка
		{ TEXT("RadarShelf"),         TEXT("Cube"), Station, OnCourse,    FVector(154, 95, 104),    FVector(50, 56, 4),      Iron },
		{ TEXT("RadarShelfLeg"),      TEXT("Cube"), Station, OnCourse,    FVector(176, 95, 51),     FVector(4, 4, 102),      Iron },

		// Места приборов на рабочих панелях (разделы 3.1–3.4 docs/bridge-redesign.md). На всех столах слева колба заряда,
		// справа от неё внизу — тумблер питания поста (у «Инвентаря» свет включается на стене у двери, у «Курса» двигатель — ключом).
		{ TEXT("PadCharge"),          TEXT("Cube"), Panel,   OnAll,       FVector(25, -74, 0.25),   FVector(48, 10, 0.5),    PadMetal },
		{ TEXT("PadPower"),           TEXT("Cube"), Panel,   OnRadio | OnFinds, FVector(11.5, -59, 0.25), FVector(19, 14, 0.5),    PadMetal },

		// «Курс»: экран курса и сигнала во всю высоту, кнопки курса, «Отбой», очиститель, путь, ключ зажигания
		{ TEXT("PadWiper"),           TEXT("Cube"), Panel,   OnCourse,    FVector(11.5, -39.5, 0.25), FVector(19, 19, 0.5),  PadMetal },
		{ TEXT("PadCourseScreen"),    TEXT("Cube"), Panel,   OnCourse,    FVector(25, 0, 0.25),     FVector(48, 56, 0.5),    PadMetal },
		{ TEXT("PadCourseDial"),   TEXT("Cube"), Panel,   OnCourse,    FVector(34, 41, 0.25),    FVector(28, 20, 0.5),    PadMetal },
		{ TEXT("PadRest"),            TEXT("Cube"), Panel,   OnCourse,    FVector(10.5, 41, 0.25),  FVector(17, 20, 0.5),    PadMetal },
		{ TEXT("PadPath"),            TEXT("Cube"), Panel,   OnCourse,    FVector(40, 66, 0.25),    FVector(16, 26, 0.5),    PadMetal },
		{ TEXT("PadIgnition"),        TEXT("Cube"), Panel,   OnCourse,    FVector(15, 66, 0.25),    FVector(26, 26, 0.5),    PadMetal },

		// «Эфир»: сверху два плоских экрана — длины волны и амплитуды, под каждым его ручка, между ручками монитор приёма;
		// справа — большой монитор задач. Низ подложки экранов — по их нижней кромке: ниже начинается PadPower
		{ TEXT("PadScreens"),         TEXT("Cube"), Panel,   OnRadio,     FVector(35, -21, 0.25),   FVector(28, 84, 0.5),    PadMetal },
		{ TEXT("PadRadioRow"),        TEXT("Cube"), Panel,   OnRadio,     FVector(10.5, -21, 0.25), FVector(17, 60, 0.5),    PadMetal },
		{ TEXT("PadTaskMonitor"),     TEXT("Cube"), Panel,   OnRadio,     FVector(25, 51, 0.25),    FVector(46, 56, 0.5),    PadMetal },

		// «Находки»: под модулем лебёдки (AWinchDrum, в вырезе стола — Well в таблице Desks) ручка, справа большой рычаг
		{ TEXT("PadCrank"),           TEXT("Cube"), Panel,   OnFinds,     FVector(10, 0, 0.25),     FVector(16, 40, 0.5),    PadMetal },
		{ TEXT("PadBigLever"),        TEXT("Cube"), Panel,   OnFinds,     FVector(25, 60, 0.25),    FVector(46, 36, 0.5),    PadMetal },

		// «Инвентарь»: рычаг и большой ящик на две трети стола
		{ TEXT("PadLever"),           TEXT("Cube"), Panel,   OnInventory, FVector(25, -58, 0.25),   FVector(46, 16, 0.5),    PadMetal },
		{ TEXT("PadBox"),             TEXT("Cube"), Panel,   OnInventory, FVector(25, 0, 0.25),     FVector(46, 92, 0.5),    PadMetal },


		// Вещи героя у двери (модели — в BridgeProps): полка с бортиком от качки под барометром и щитком, крючок для куртки
		// справа от щитка; хомут огнетушителя — на правом борту между столом «Находок» и столом «Инвентаря»
		{ TEXT("KeepsakeShelf"),      TEXT("Cube"), Station, OnInventory, FVector(181, 87, 117),    FVector(18, 54, 2),      Iron },
		{ TEXT("KeepsakeShelfRail"),  TEXT("Cube"), Station, OnInventory, FVector(172.5, 87, 120),  FVector(1, 54, 4),       Brass },
		{ TEXT("KeepsakeBracketLeft"),  TEXT("Cube"), Station, OnInventory, FVector(184, 64, 110),  FVector(12, 2, 12),      Iron },
		{ TEXT("KeepsakeBracketRight"), TEXT("Cube"), Station, OnInventory, FVector(184, 110, 110), FVector(12, 2, 12),      Iron },
		{ TEXT("CoatHook"),           TEXT("Cube"), Station, OnInventory, FVector(185, 147, 181),   FVector(10, 2, 2),       Brass },
		{ TEXT("ExtinguisherStrap"),  TEXT("Cube"), Station, OnInventory, FVector(115, -182, 62),   FVector(20, 17, 3),      Iron },
	};

	// Предмет обстановки: готовая модель со своим материалом (ассет с Fab или Sketchfab, источники — в README.md).
	// Висит на стене поста или стоит на полке и ни к чему не подключён: это не прибор, нажатия на него пропадают.
	struct FBridgeProp
	{
		const TCHAR* Name;
		const TCHAR* Mesh;   // путь к модели в Content
		int32 Stations;      // набор постов, как у деталей
		FVector Center;      // см, в координатах поста
		FRotator Turn;       // как повернуть модель: у каждой свои оси
		double Scale;        // модели сделаны в своих единицах
	};

	// Барометр справа от двери, над выключателем и щитком: корпус с циферблатом, стрелка и два винта — четыре части одной
	// модели, стоят вместе. Стекло из набора не взято: ему нужен прозрачный материал. Циферблат модели смотрит вдоль
	// её Z, а винты стоят по её Y, поэтому она повёрнута так: циферблат — к игроку, винты — вниз.
	const FVector BarometerCenter(189, 80, 165);
	const FRotator BarometerTurn(0, 90, 90);
	const double BarometerScale = 0.065;  // корпус модели — 398 единиц в поперечнике, на стене он 26 см

	// Декор поста «Эфир» (Sketchfab, README.md; оси поста «Эфир», ноль моделей — середина низа, перед — их Y): на полке
	// за столом военный терминал Ericsson и радиостанция Ra 801 MT, повёрнутые к игроку; на деревянной столешнице —
	// клавиатура большого монитора (ATaskMonitor) перед ним и телеграфный ключ слева. Столешница — на высоте 74,6 см.
	const FVector EricssonCenter(156, 97, 106);
	const FVector RadioSetCenter(150, 57, 106);
	const FVector KeyboardCenter(68.5, 45, 74.6);
	const FVector TelegraphKeyCenter(67, -56, 74.6);

	// Вещи героя у двери, без слов о нём (источники — в README.md). Куртка висит на крючке справа от щитка: спиной
	// к стене, вровень с передом щитка, перед модели смотрит вдоль её Y. На полке с бортиком — выцветший снимок
	// в рамке (прислонён к стене), тетрадь и на ней эмалированная кружка; полка ниже щитка ровно на высоту кружки.
	// Огнетушитель — в хомуте на правом борту, у прохода к двери. Модели Sketchfab (glTF) пришли в сотнях
	// единиц на метр, куртка из Blender — в метрах, Megascans и огнетушитель — в сантиметрах.
	const FVector CoatCenter(172.4, 150, 22);             // ноль модели: верх воротника на 160 см выше, спина — на 8,6 см дальше
	const FVector PhotoCenter(186.5, 79, 124.8);
	const FVector NotebookCenter(171.6, 100.2, 118.5);
	const FVector MugCenter(181, 102, 123.6);             // донце на тетради
	const FVector ExtinguisherCenter(115, -181, 30);      // ноль модели — у дна

	// Декор поста «Курс» (Sketchfab, README.md): на полке справа — экран радара, повёрнутый к игроку.
	const FVector RadarCenter(152, 95, 106);   // ноль модели — середина низа подставки, на полке

	// Прожектор (Sketchfab, README.md) — на кронштейне, спущенном с передней кромки крыши: на самой крыше (230 см) его не
	// видно — взгляд через верх окна выше 189 см у стекла не поднимается. Стоит над правым передним окном, в 33 см от
	// стекла: его головка — в верхней половине окна, левее радара; над средним окном её закрыл бы
	// блик лампы кабины на стекле. Ноль модели — середина низа тумбы, стекло смотрит вдоль её X: вперёд и чуть к оси судна.
	// Модель — 7045 единиц в высоту, здесь — 35 см; четыре части одной модели стоят вместе. Луч — SearchlightBeamLocation.
	const FVector SearchlightCenter(228, 85, 150);
	const FRotator SearchlightTurn(0, -10, 0);
	const double SearchlightScale = 0.005;

	// Корма (оси поста «Инвентарь»: X — к корме, Y — к левому борту): бухта каната на палубе у левого борта и спасательный
	// круг на кормовых леерах, прислонённый к ним изнутри, — те же модели, что на носу. Круг — у правой раковины:
	// посередине транца через поручень лезут фигуры, а из иллюминатора двери круг виден между шпилем и кнехтом.
	const FVector SternRopeCenter(470, 150, 12);
	const FVector SternLifebuoyCenter(865, -163, 52);
	const FRotator SternLifebuoyTurn(80, 0, 0);

	const FBridgeProp BridgeProps[] =
	{
		{ TEXT("BarometerBody"),    TEXT("/Game/Fab/Pixol3d_Barometer_Gauge/base_de_medidor_obj"),     OnInventory, BarometerCenter, BarometerTurn, BarometerScale },
		{ TEXT("BarometerNeedle"),  TEXT("/Game/Fab/Pixol3d_Barometer_Gauge/AGUJA"),                   OnInventory, BarometerCenter, BarometerTurn, BarometerScale },
		{ TEXT("BarometerScrewA"),  TEXT("/Game/Fab/Pixol3d_Barometer_Gauge/tornilo"),                 OnInventory, BarometerCenter, BarometerTurn, BarometerScale },
		{ TEXT("BarometerScrewB"),  TEXT("/Game/Fab/Pixol3d_Barometer_Gauge/tornilo_1"),               OnInventory, BarometerCenter, BarometerTurn, BarometerScale },
		{ TEXT("EricssonTerminal"), TEXT("/Game/Fab/LuddePudde_Ericsson_Terminal/LuddePudde_Ericsson_Terminal"),   OnRadio,    EricssonCenter,     FRotator(0, 122, 0), 0.18 },
		{ TEXT("RadioSet"),         TEXT("/Game/Fab/LuddePudde_Ra801/LuddePudde_Ra801"),                OnRadio,    RadioSetCenter,     FRotator(0, 110, 0), 0.42 },
		{ TEXT("TaskKeyboard"),     TEXT("/Game/Fab/NoMoreFeelings_Vintage_Terminal/TaskKeyboard"),    OnRadio,    KeyboardCenter,     FRotator(0, 90, 0),  0.19 },
		{ TEXT("TelegraphKey"),     TEXT("/Game/Fab/GRPM_Telegraph_Key/GRPM_Telegraph_Key"),            OnRadio,    TelegraphKeyCenter, FRotator(0, 75, 0),  0.001 },
		// Поворот: у снимка к игроку смотрит его -Y, верх наклонён к стене; круг лежит в своей плоскости XY — поставлен
		// на ребро вдоль фальшборта и чуть наклонён к нему; огнетушитель на правом борту смотрит в кабину.
		{ TEXT("Coat"),             TEXT("/Game/Fab/Lovric_Coat/coat_hanging"),                                   OnInventory, CoatCenter,         FRotator(0, 90, 0),   0.01 },
		{ TEXT("Photo"),            TEXT("/Game/Fab/Wyme_Picture_Frame/scene/StaticMeshes/scene"),                OnInventory, PhotoCenter,        FRotator(0, -90, 12), 0.1 },
		{ TEXT("Notebook"),         TEXT("/Game/Fab/FrodoUndead_Notebook_Torn_Page/scene/StaticMeshes/Object_8"), OnInventory, NotebookCenter,     FRotator(0, 0, 0),    0.075 },
		{ TEXT("Mug"),              TEXT("/Game/Fab/RustyExe_Soviet_Enamel_Mug/scene/StaticMeshes/scene"),        OnInventory, MugCenter,          FRotator(0, 150, 0),  0.06 },
		{ TEXT("Extinguisher"),     TEXT("/Game/Fab/3DNik_Fire_Extinguisher/fire_extinguisher1"),                 OnInventory, ExtinguisherCenter, FRotator(0, 180, 0),  1 },
		{ TEXT("SternRope"),        TEXT("/Game/Fab/Megascans_Rope_Coil/Rope_Coil_vcsoddfs_Mid"),                 OnInventory, SternRopeCenter,    FRotator(0, 40, 0),   1 },
		{ TEXT("SternLifebuoy"),    TEXT("/Game/Fab/Megascans_Lifebuoy/Lifebuoy_vkoqbcrfa_Mid"),                  OnInventory, SternLifebuoyCenter, SternLifebuoyTurn,   1 },
		{ TEXT("SearchlightBase"),  TEXT("/Game/Fab/KWojcik_Searchlight/SM_KWojcik_Searchlight_1"),               OnCourse,    SearchlightCenter,  SearchlightTurn,      SearchlightScale },
		{ TEXT("SearchlightYoke"),  TEXT("/Game/Fab/KWojcik_Searchlight/SM_KWojcik_Searchlight_0"),               OnCourse,    SearchlightCenter,  SearchlightTurn,      SearchlightScale },
		{ TEXT("SearchlightDrum"),  TEXT("/Game/Fab/KWojcik_Searchlight/SM_KWojcik_Searchlight_2"),               OnCourse,    SearchlightCenter,  SearchlightTurn,      SearchlightScale },
		{ TEXT("SearchlightGlass"), TEXT("/Game/Fab/KWojcik_Searchlight/SM_KWojcik_Searchlight_3"),               OnCourse,    SearchlightCenter,  SearchlightTurn,      SearchlightScale },
		{ TEXT("Radar"),            TEXT("/Game/Fab/FevziBeydili_Radar_Screen/FevziBeydili_Radar_Screen"),        OnCourse,    RadarCenter,        FRotator(0, 122, 0),  0.21 },  // модель в 5 раз больше настоящей
	};

	// Одна деталь таблицы: фигура, текстура из surfaces.json и, у подложки прибора, тонкая рамка вокруг неё.
	UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, const FString& Name, const FBridgePart& Part, const FSurfaceList& Surfaces)
	{
		UStaticMeshComponent* Shape = AddBasicShape(Owner, Parent, *Name, Part.Shape, Part.Center, Part.Size, Part.Color);
		ApplySurface(Shape, Part.Name, Surfaces);
		if (FCString::Strncmp(Part.Name, TEXT("Pad"), 3) == 0)
		{
			AddBasicShape(Owner, Parent, *(Name + TEXT("Frame")), Part.Shape, Part.Center - FVector(0, 0, PadFrameDrop),
				Part.Size + FVector(2 * PadFrameWidth, 2 * PadFrameWidth, -2 * PadFrameDrop), PadFrame);
		}
		return Shape;
	}

	// Ось Z детали смотрит к игроку, X — вверх: так стоят панель на тумбе, щиток и выключатель на стене.
	const FRotator FacingPlayer(90, 0, 0);

	// Модель, у которой X — вправо, Y — к игроку, Z — вверх, в осях щитка (X вверх, Y вправо, Z к игроку).
	const FRotator ModelToPanel = FMatrix(FVector(0, 1, 0), FVector(0, 0, 1), FVector(1, 0, 0), FVector::ZeroVector).Rotator();
}

ABridgeRoom::ABridgeRoom()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Room"));

	CabinLamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("CabinLamp"));
	CabinLamp->SetupAttachment(RootComponent);
	CabinLamp->SetRelativeLocation(LampLocation);
	CabinLamp->SetMobility(EComponentMobility::Movable);
	CabinLamp->IntensityUnits = ELightUnits::Candelas;
	CabinLamp->AttenuationRadius = LampRadiusCm;
	CabinLamp->ContactShadowLength = LampContactShadow;
	CabinLamp->LightingChannels.bChannel2 = true;  // и на стёкла окон: у них свой канал, см. ABridgeWindow

	// Пятно той же лампы по профилю света (look.json, LampProfile): ось профиля — ось X источника, поэтому он смотрит вниз.
	// Тень нужна и ему: без неё пятно светило бы сквозь столы и стену на палубу. На стёкла не светит (канал 2 не взят):
	// полупрозрачные стёкла формы профиля не видят.
	// shortcut: второй точечный источник с тенью стоит около 0,4 мс кадра на RTX 3070 Ti (замер в README.md);
	// не хватит запаса на GTX 1660 Super — заменить прожектором с конусом 80°: одна карта теней вместо шести.
	LampPool = CreateDefaultSubobject<UPointLightComponent>(TEXT("LampPool"));
	LampPool->SetupAttachment(RootComponent);
	LampPool->SetRelativeLocationAndRotation(LampLocation, FRotator(-90, 0, 0));
	LampPool->SetMobility(EComponentMobility::Movable);
	LampPool->IntensityUnits = ELightUnits::Candelas;
	LampPool->AttenuationRadius = LampRadiusCm;
	LampPool->ContactShadowLength = LampContactShadow;
	LampPool->SetIntensity(0);

	DeckWaterLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("DeckWaterLight"));
	DeckWaterLight->SetupAttachment(RootComponent);
	DeckWaterLight->SetRelativeLocationAndRotation(SearchlightBeamLocation, DeckWaterAim);
	DeckWaterLight->SetMobility(EComponentMobility::Movable);
	DeckWaterLight->IntensityUnits = ELightUnits::Candelas;
	DeckWaterLight->AttenuationRadius = DeckWaterRadiusCm;
	DeckWaterLight->OuterConeAngle = DeckWaterConeDegrees;
	DeckWaterLight->InnerConeAngle = DeckWaterInnerConeDegrees;
	DeckWaterLight->SetCastShadows(false);
	DeckWaterLight->LightingChannels.bChannel0 = false;
	DeckWaterLight->LightingChannels.bChannel1 = true;

	// Корма за дверью: свет неба над ней и фонарь над дверью. Светят только в канал 2 (детали кормы и фигуры на ней).
	SternSky = CreateDefaultSubobject<USpotLightComponent>(TEXT("SternSky"));
	SternSky->SetupAttachment(RootComponent);
	SternSky->SetRelativeLocationAndRotation(SternSkyLocation, FRotator(-90, 0, 0));
	SternSky->SetMobility(EComponentMobility::Movable);
	SternSky->IntensityUnits = ELightUnits::Candelas;
	SternSky->AttenuationRadius = SternSkyRadiusCm;
	SternSky->OuterConeAngle = SternSkyConeDegrees;
	SternSky->InnerConeAngle = 0.f;
	SternSky->SetCastShadows(false);
	SternSky->LightingChannels.bChannel0 = false;
	SternSky->LightingChannels.bChannel2 = true;

	SternLamp = CreateDefaultSubobject<USpotLightComponent>(TEXT("SternLamp"));
	SternLamp->SetupAttachment(RootComponent);
	SternLamp->SetRelativeLocationAndRotation(SternLampLocation, SternLampAim);
	SternLamp->SetMobility(EComponentMobility::Movable);
	SternLamp->IntensityUnits = ELightUnits::Candelas;
	SternLamp->AttenuationRadius = SternLampRadiusCm;
	SternLamp->OuterConeAngle = SternLampConeDegrees;
	SternLamp->InnerConeAngle = SternLampInnerConeDegrees;
	SternLamp->SetCastShadows(false);
	SternLamp->LightingChannels.bChannel0 = false;
	SternLamp->LightingChannels.bChannel2 = true;

	// Четыре поста: один и тот же набор осей, повёрнутый к своей стене. На каждом — стол со своей панелью и щитком.
	for (int32 Index = 0; Index < StationCount; ++Index)
	{
		const FDeskStyle& Desk = Desks[Index];
		StationRoots[Index] = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("Station%d"), Index));
		StationRoots[Index]->SetupAttachment(RootComponent);
		StationRoots[Index]->SetRelativeRotation(FRotator(0, GetStationYaw(EStation(Index)), 0));

		PanelRoots[Index] = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("Panel%d"), Index));
		PanelRoots[Index]->SetupAttachment(StationRoots[Index]);
		PanelRoots[Index]->SetRelativeLocationAndRotation(DeskPanelEdge + FVector(Desk.ShiftX, Desk.PanelY, 0), FRotator(DeskPanelTilt, 0, 0));

		PanelGlows[Index] = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("PanelGlow%d"), Index));
		PanelGlows[Index]->SetupAttachment(PanelRoots[Index]);
		PanelGlows[Index]->SetRelativeLocation(GlowLocation + FVector(0, (Desk.PanelFrom + Desk.PanelTo) / 2, 0));
		PanelGlows[Index]->SetMobility(EComponentMobility::Movable);
		PanelGlows[Index]->IntensityUnits = ELightUnits::Candelas;
		PanelGlows[Index]->AttenuationRadius = GlowRadiusCm;
		PanelGlows[Index]->SetCastShadows(false);

		HatchRoots[Index] = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("Hatch%d"), Index));
		HatchRoots[Index]->SetupAttachment(StationRoots[Index]);
		HatchRoots[Index]->SetRelativeLocationAndRotation(FVector(DeskFrontX + Desk.ShiftX, Desk.HatchY, HatchZ), FacingPlayer);

		HatchSpots[Index] = CreateDefaultSubobject<UApproachSpot>(*FString::Printf(TEXT("HatchSpot%d"), Index));
		HatchSpots[Index]->SetupAttachment(HatchRoots[Index]);
		HatchSpots[Index]->Eye = HatchEyes[Index];
		HatchSpots[Index]->bElectronic = true;

		SwitchRoots[Index] = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("Switch%d"), Index));
		if (EStation(Index) == EStation::Inventory)
		{
			SwitchRoots[Index]->SetupAttachment(StationRoots[Index]);
			SwitchRoots[Index]->SetRelativeLocationAndRotation(LightSwitchCenter, FacingPlayer);
		}
		else
		{
			SwitchRoots[Index]->SetupAttachment(PanelRoots[Index]);
			SwitchRoots[Index]->SetRelativeLocation(FVector(PowerPadCenter, 0));
		}
	}

	// Подход к двери, иллюминатору и выключателю света — в осях кормового поста.
	USceneComponent* Aft = StationRoots[int32(EStation::Inventory)];
	SocketRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Socket"));
	SocketRoot->SetupAttachment(Aft);
	SocketRoot->SetRelativeLocationAndRotation(SocketCenter, FRotator(90, 0, 0));  // как у выключателя: X вверх, Z к игроку
	const auto AddSpot = [this, Aft](const TCHAR* Name, const FVector& Center, const FVector& Eye)
	{
		UApproachSpot* Spot = CreateDefaultSubobject<UApproachSpot>(Name);
		Spot->SetupAttachment(Aft);
		Spot->SetRelativeLocation(Center);
		Spot->Eye = Eye;
		return Spot;
	};
	DoorSpot = AddSpot(TEXT("DoorSpot"), DoorSpotCenter, DoorEye);
	PortholeSpot = AddSpot(TEXT("PortholeSpot"), PortholeCenter, PortholeEye);
	LightSwitchSpot = AddSpot(TEXT("LightSwitchSpot"), LightSwitchCenter, LightSwitchEye);
	LightSwitchSpot->Look = LightSwitchLook;
	LightSwitchSpot->bElectronic = true;
}

TArray<UApproachSpot*> ABridgeRoom::GetApproachSpots() const
{
	TArray<UApproachSpot*> Spots = { DoorSpot, PortholeSpot, LightSwitchSpot };
	for (const TObjectPtr<UApproachSpot>& Spot : HatchSpots)
	{
		Spots.Add(Spot);
	}
	return Spots;
}

void ABridgeRoom::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const FSurfaceList& Surfaces = Data->GetSurfaces();

	// Яркость и цвет ламп подбираются по кадру, поэтому лежат в look.json.
	const FLookData& Look = Data->GetLook();
	CabinLamp->SetLightColor(Look.LampColor);
	CabinLamp->SetIntensity(Look.LampCandelas);
	LampLevel = Look.LampCandelas;
	// Свет лампы делится на два источника: CabinLamp светит ровно во все стороны, LampPool — пятном по профилю IES
	// (набор с Fab): пульты освещены, потолок, рамы окон и верх стен темнее. Долю пятна задаёт LampPoolShare.
	// Движок с профилем сохраняет полный поток источника и в самом ярком направлении усиливает его
	// в TextureMultiplier раз, поэтому яркость пятна делится на этот множитель (PoolGain): в пике — как без профиля.
	LampPool->SetLightColor(Look.LampColor);
	if (Look.LampPoolShare > 0 && !Look.LampProfile.IsEmpty())
	{
		if (UTextureLightProfile* Profile = LoadObject<UTextureLightProfile>(nullptr, *Look.LampProfile))
		{
			LampPool->SetIESTexture(Profile);
			PoolShare = FMath::Min(Look.LampPoolShare, 1.f);
			PoolGain = FMath::Max(Profile->TextureMultiplier, 1.f);
		}
		else
		{
			UE_LOG(LogUnmoored, Warning, TEXT("Lamp profile skipped: %s was not found"), *Look.LampProfile);
		}
	}
	LampPool->SetVisibility(PoolShare > 0);
	DeckWaterLight->SetLightColor(Look.DeckLampColor);
	DeckWaterLight->SetIntensity(Look.DeckLampWaterCandelas);
	SternLamp->SetLightColor(Look.DeckLampColor);
	for (const TObjectPtr<UPointLightComponent>& Glow : PanelGlows)
	{
		Glow->SetLightColor(Look.PanelGlowColor);
		Glow->SetIntensity(Look.PanelGlowCandelas);
	}

	// Столы постов и шкафы щитков под ними.
	for (int32 Index = 0; Index < StationCount; ++Index)
	{
		AddDesk(this, StationRoots[Index], PanelRoots[Index], Desks[Index], Surfaces);
	}
	AddHatches();

	for (const FBridgePart& Part : BridgeParts)
	{
		// Деталь кабины одна (номер -1), деталь поста или панели — на каждом отмеченном посту.
		const bool bOnce = Part.Space == EPartSpace::Room;
		for (int32 Index = bOnce ? -1 : 0; Index < (bOnce ? 0 : StationCount); ++Index)
		{
			if (Index >= 0 && !(Part.Stations & (1 << Index)))
			{
				continue;
			}
			USceneComponent* Parent = Index < 0 ? RootComponent.Get() : Part.Space == EPartSpace::Panel ? PanelRoots[Index].Get() : StationRoots[Index].Get();
			UStaticMeshComponent* Shape = AddPart(this, Parent, MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), FName(FString::Printf(TEXT("%s%d"), Part.Name, Index))).ToString(), Part, Surfaces);
			if (!Shape)
			{
				continue;
			}
			if (FCString::Strcmp(Part.Name, SternBulbName) == 0)
			{
				SternBulb = Shape;
			}
			// Корму освещают свет неба над ней, фонарь над дверью и лампа кабины (канал 2): лампа светит с тенью и проходит
			// лишь в проём и иллюминатор, а подсветка панелей и отсвет окон светят без тени и иначе прошли бы сквозь кормовую стену.
			if (FCString::Strncmp(Part.Name, SternPrefix, FCString::Strlen(SternPrefix)) == 0)
			{
				Shape->SetLightingChannels(false, false, true);
			}
			// Дверь двигает сцена: запоминаем полотно и где оно стоит закрытым. Щелчок по полотну подводит камеру к двери;
			// скобу и ручку щелчок проходит насквозь — к засову и пластине стука.
			if (FCString::Strncmp(Part.Name, DoorLeafName, FCString::Strlen(DoorLeafName)) == 0)
			{
				DoorLeafParts.Add(Shape);
				DoorLeafRest.Add(Shape->GetRelativeTransform());
				DoorSpot->Parts.Add(Shape);
				if (FCString::Strcmp(Part.Name, DoorLeafName) != 0)
				{
					Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
			}
		}
	}
	AddPorthole();
	AddPendants();

	// Предметы обстановки. Модель не нашлась — предмета просто нет, в логе предупреждение.
	for (const FBridgeProp& Prop : BridgeProps)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Prop.Mesh);
		if (!Mesh)
		{
			UE_LOG(LogUnmoored, Warning, TEXT("Prop %s skipped: model %s was not found"), Prop.Name, Prop.Mesh);
			continue;
		}
		for (int32 Index = 0; Index < StationCount; ++Index)
		{
			if (Prop.Stations & (1 << Index))
			{
				UStaticMeshComponent* Model = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("%s%d"), Prop.Name, Index));
				Model->SetStaticMesh(Mesh);
				USceneComponent* Holder = StationRoots[Index];
				FVector At = Prop.Center;
				if (FCString::Strcmp(Prop.Name, TEXT("Coat")) == 0)
				{
					// Куртка висит на крючке: её качает Tick вокруг него.
					CoatPivot = NewObject<USceneComponent>(this);
					CoatPivot->SetupAttachment(Holder);
					CoatPivot->SetRelativeLocation(CoatHang);
					CoatPivot->RegisterComponent();
					Holder = CoatPivot;
					At = Prop.Center - CoatHang;
				}
				Model->SetupAttachment(Holder);
				Model->SetRelativeLocationAndRotation(At, Prop.Turn);
				Model->SetRelativeScale3D(FVector(Prop.Scale));
				Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // щелчок проходит сквозь предмет к прибору
				if (FCString::Strncmp(Prop.Name, SternPrefix, FCString::Strlen(SternPrefix)) == 0)
				{
					Model->SetLightingChannels(false, false, true);  // на корме — как её детали
				}
				Model->RegisterComponent();
			}
		}
	}

	AddTitles();
}

void ABridgeRoom::AddPendants()
{
	// Плафон над каждым постом: тяга с потолка, колпак, под ним лампочка. Тень не отбрасывают: мелкие и качаются,
	// а тень от движущегося пришлось бы пересчитывать каждый кадр.
	for (int32 Index = 0; Index < StationCount; ++Index)
	{
		USceneComponent* Pivot = NewObject<USceneComponent>(this);
		Pivot->SetupAttachment(StationRoots[Index]);
		Pivot->SetRelativeLocation(FVector(PendantTop.X, Index == int32(EStation::Inventory) ? AftPendantY : PendantTop.Y, PendantTop.Z));
		Pivot->RegisterComponent();
		UStaticMeshComponent* Parts[] = {
			AddBasicShape(this, Pivot, NAME_None, TEXT("Cylinder"), FVector(0, 0, -PendantRodCm / 2), FVector(1.2, 1.2, PendantRodCm), Iron),
			AddBasicShape(this, Pivot, NAME_None, TEXT("Cone"), FVector(0, 0, -PendantRodCm - 4), FVector(18, 18, 8), Iron),
			AddBasicShape(this, Pivot, NAME_None, TEXT("Sphere"), FVector(0, 0, -PendantRodCm - 9), FVector(9, 9, 6), Iron) };
		for (UStaticMeshComponent* Part : Parts)
		{
			if (Part)
			{
				Part->SetCastShadow(false);
			}
		}
		if (Parts[2])
		{
			LampBulbs.Add(Parts[2]);
		}
		Pendants.Add(Pivot);
	}
}

void ABridgeRoom::AddPorthole()
{
	// Фланец и втулка ходят вместе с полотном двери. Фланец ловит щелчок: квадрат вокруг него — простая коллизия.
	USceneComponent* Aft = StationRoots[int32(EStation::Inventory)];
	FPartMesh Flange;
	Flange.Add(PartShapes::Ring(PortholeRadius, FlangeRadius, FlangeHeight, 0.8));
	for (int32 Bolt = 0; Bolt < FlangeBolts; ++Bolt)
	{
		const double Angle = TWO_PI * (Bolt + 0.5) / FlangeBolts;
		Flange.Add(PartShapes::Disc(1.0, 0.6, 0.2, 0, 6), FTransform(FVector(FlangeBoltCircle * FMath::Cos(Angle), FlangeBoltCircle * FMath::Sin(Angle), FlangeHeight)));
	}
	UProceduralMeshComponent* Rim = AddPartMesh(this, Aft, PortholeCenter, Flange, Finishes::Brass);
	Rim->SetRelativeRotation(FacingPlayer);
	Rim->bUseComplexAsSimpleCollision = false;
	TArray<FVector> Box;
	for (const double Z : { 0.0, FlangeHeight })
	{
		for (const FVector2D Corner : { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) })
		{
			Box.Add(FVector(Corner * FlangeRadius, Z));
		}
	}
	Rim->AddCollisionConvexMesh(Box);
	Rim->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Rim->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PortholeSpot->Parts.Add(Rim);
	Rim->SetCastShadow(true);  // фланец закрывает углы квадратного выреза в полотне: на корму падает круглый лучик

	FPartMesh Sleeve;
	Sleeve.Add(PartShapes::Ring(PortholeRadius - 0.3, PortholeRadius + 0.7, SleeveDepth, 0));
	UProceduralMeshComponent* Tube = AddPartMesh(this, Aft, PortholeCenter + FVector(SleeveDepth - 0.1, 0, 0), Sleeve, Finishes::Black);
	Tube->SetRelativeRotation(FacingPlayer);

	for (USceneComponent* Part : { static_cast<USceneComponent*>(Rim), static_cast<USceneComponent*>(Tube) })
	{
		DoorLeafParts.Add(Part);
		DoorLeafRest.Add(Part->GetRelativeTransform());
	}
}

void ABridgeRoom::AddHatches()
{
	// Шкаф и дверца — на петлях щитка: у петель оси модели, дверца — на своей оси, которая её открывает.
	UStaticMesh* Cabinet = LoadObject<UStaticMesh>(nullptr, BreakerCabinetPath);
	UStaticMesh* Door = LoadObject<UStaticMesh>(nullptr, BreakerDoorPath);
	if (!Cabinet || !Door)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Prop BreakerCabinet skipped: model %s was not found"), BreakerCabinetPath);
	}
	for (int32 Index = 0; Index < StationCount && Cabinet && Door; ++Index)
	{
		USceneComponent* Hinge = NewObject<USceneComponent>(this);
		Hinge->SetupAttachment(HatchRoots[Index]);
		Hinge->SetRelativeLocationAndRotation(BreakerHinge, ModelToPanel);
		Hinge->RegisterComponent();
		HatchDoors[Index] = NewObject<USceneComponent>(this);
		HatchDoors[Index]->SetupAttachment(Hinge);
		HatchDoors[Index]->SetRelativeLocation(BreakerDoorOffset);
		HatchDoors[Index]->RegisterComponent();
		const TPair<UStaticMesh*, USceneComponent*> Parts[] = { { Cabinet, Hinge }, { Door, HatchDoors[Index].Get() } };
		for (const TPair<UStaticMesh*, USceneComponent*>& Part : Parts)
		{
			UStaticMeshComponent* Model = NewObject<UStaticMeshComponent>(this);
			Model->SetStaticMesh(Part.Key);
			Model->SetupAttachment(Part.Value);
			Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // щелчок ловит невидимая коробка
			Model->RegisterComponent();
			HatchSpots[Index]->Parts.Add(Model);  // обводка под курсором
		}
	}
}

void ABridgeRoom::AddTitles()
{
	// Названия постов — из labels.json, в том же порядке, что и EStation. Шильдик посередине рабочей панели.
	const FLabelData& Labels = GetGameInstance()->GetSubsystem<UGameData>()->GetLabels();
	const FString* Titles[StationCount] = { &Labels.StationRadio, &Labels.StationCourse, &Labels.StationFinds, &Labels.StationInventory };
	for (int32 Index = 0; Index < StationCount; ++Index)
	{
		const FDeskStyle& Desk = Desks[Index];
		const FVector2D On = Desk.Trim == EDeskTrim::Ledge ? TitleOnLedge : TitleOnLip;
		USceneComponent* Plate = NewObject<USceneComponent>(this);
		Plate->SetupAttachment(StationRoots[Index]);
		Plate->SetRelativeLocationAndRotation(FVector(On.X + Desk.ShiftX, Desk.PanelY + (Desk.PanelFrom + Desk.PanelTo) / 2, On.Y), FRotator(TitleTilt, 0, 0));
		Plate->RegisterComponent();
		// Шильдик — латунная пластинка с гравировкой: ширину она берёт по названию на языке игры.
		UPanelText::AddPlate(this, Plate, FVector::ZeroVector, EPlate::Title, TitleRoomCm)->SetText(*Titles[Index]);
	}
}

void ABridgeRoom::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Лампа показывает состояние: запитан ли свет на щитке и хватает ли заряда.
	// Щиток отключился на нуле заряда — свет обесточен и гаснет; при низком заряде лампа тускнеет.
	// В главном меню (вид на судно снаружи) вахты нет: горит ли свет, решает UMenuVoyage — судно гасит его, пока
	// на палубе сидит монстр.
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const UMenuVoyage* Menu = GetWorld()->GetSubsystem<UMenuVoyage>();
	const bool bMenu = Menu && Menu->IsShown();
	const bool bLowCharge = !bMenu && Ship->GetCharge() < Data->GetBalance().LowChargeWarning;
	const bool bLit = bMenu ? Menu->GetLamp() > 0.5f : Ship->IsWorking(EConsumer::Light);
	float Target = bLit ? Data->GetLook().LampCandelas * (bLowCharge ? LowChargeLampShare : 1.f) : 0.f;
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	Target *= Cutscene->GetLampShare();
	const float Speed = Target > LampLevel ? LampReturnSpeed : LampFadeSpeed;
	LampLevel = FMath::FInterpTo(LampLevel, Target, DeltaSeconds, Speed);

	// Монстр подходит или слушает — лампа садится, как при просадке напряжения: тускнеет и желтеет. Мигание — поверх.
	// Просадка идёт по настоящему времени, как цвет кадра: остановка времени ключом -AutoStop её не замораживает.
	// Ещё до прихода, пока он только идёт (UMonsterSystem::GetDread), лампа набирает долю просадки LampDreadShare.
	const FLookData& Look = Data->GetLook();
	const UMonsterSystem* Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	const bool bMonsterNear = Monster->GetState() == EMonsterState::Approach || Monster->GetState() == EMonsterState::Listen;
	const float SagGoal = bMenu ? Menu->GetSag() : (bMonsterNear ? 1.f : Look.LampDreadShare * Monster->GetDread());
	LampSag = FMath::FInterpConstantTo(LampSag, SagGoal, float(FApp::GetDeltaTime()), Look.LampSagSeconds > 0 ? 1.f / Look.LampSagSeconds : 1000.f);
	const FLinearColor LampColor = FMath::Lerp(Look.LampColor, Look.LampSagColor, LampSag);
	const float LampNow = LampLevel * FMath::Lerp(1.f, Look.LampSagShare, LampSag) * FlickerShare(bLowCharge);
	CabinLamp->SetLightColor(LampColor);
	CabinLamp->SetIntensity(LampNow * (1.f - PoolShare));
	LampPool->SetLightColor(LampColor);
	LampPool->SetIntensity(LampNow * PoolShare / PoolGain);

	// Полотно с иллюминатором поворачивается на петлях наружу, на корму; монстр рвёт дверь на себя — она подаётся наружу
	// вместе с засовом. Дверь, которая оказалась открытой (задача 34), — настежь сразу, без движения.
	const FRotator Swing(0, ShipHull::DoorOpenDegrees * (Cutscene->IsDoorAjar() ? 1.f : Cutscene->GetDoorShare()), 0);
	const FVector Shudder(ADoorBolt::GetShudderCm(*Monster), 0, 0);
	for (int32 Index = 0; Index < DoorLeafParts.Num(); ++Index)
	{
		const FTransform& Rest = DoorLeafRest[Index];
		DoorLeafParts[Index]->SetRelativeLocationAndRotation(DoorHinge + Shudder + Swing.RotateVector(Rest.GetLocation() - DoorHinge), Swing.Quaternion() * Rest.GetRotation());
	}

	// Плафоны показывают то же самое: при полном свете светятся, при тусклом — едва тлеют, без света — тёмные.
	// С лампой гаснет весь свет судна: подсветка панелей, прожектор и его свет на воде, фонарь на корме, огни бака
	// и мачты (AShipExterior берёт долю света здесь — GetShipLight).
	// Без света кабину освещает только слабый отсвет экранов и шкал (DarkGlow), за окнами — небо и море.
	const float LampShare = Look.LampCandelas > 0 ? LampNow / Look.LampCandelas : 0.f;
	for (UStaticMeshComponent* Bulb : LampBulbs)
	{
		SetBasicShapeColor(Bulb, BulbLit * LampShare);
	}

	// Подвешенное качается от качки: плафоны — во все стороны, куртка у стены — только с борта на борт. Качание задано
	// в осях кабины, а висят они на постах, повёрнутых вокруг вертикали: переводим его в оси поста.
	const float Now = GetWorld()->GetTimeSeconds();
	const auto Hang = [](USceneComponent* Pivot, const FRotator& Sway)
	{
		const FQuat Post = Pivot->GetAttachParent()->GetRelativeRotation().Quaternion();
		Pivot->SetRelativeRotation(Post.Inverse() * Sway.Quaternion() * Post);
	};
	for (USceneComponent* Pivot : Pendants)
	{
		Hang(Pivot, HangSway(Data->GetSea(), Now, PendantSwayGain, PendantLagSeconds));
	}
	if (CoatPivot)
	{
		Hang(CoatPivot, HangSway(Data->GetSea(), Now, CoatSwayGain, CoatLagSeconds, true));
	}
	ShipLight = FMath::Min(LampShare, 1.f);
	for (const TObjectPtr<UPointLightComponent>& Glow : PanelGlows)
	{
		Glow->SetIntensity(FMath::Lerp(Look.DarkGlowCandelas, Look.PanelGlowCandelas, ShipLight));
		Glow->SetLightColor(FMath::Lerp(Look.DarkGlowColor, Look.PanelGlowColor, ShipLight));
	}
	DeckWaterLight->SetIntensity(Look.DeckLampWaterCandelas * ShipLight);
	SternLamp->SetIntensity(Look.SternLampCandelas * ShipLight);
	if (SternBulb)
	{
		SetBasicShapeColor(SternBulb, ShipLight > 0.05f ? DeckLamp * ShipLight : DeckSteel);
	}

	// Небо над кормой — по фазе, как отсвет окон (ASeaView): днём серый свет, ночью почти ничего, в рассвет финала тёплый.
	if (const ABridgePawn* Eyes = Cast<ABridgePawn>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const FGradeData& Grade = Eyes->GetGrade();
		SternSky->SetLightColor(Grade.WindowColor);
		SternSky->SetIntensity(Look.SternSkyCandelas * Grade.WindowShare);
	}
}

FBox ABridgeRoom::GetDoorway() const
{
	// Оси поста «Инвентарь»: между стойками коробки (Y ±41), от порога до перемычки, от полотна до наружной стороны стены.
	return FBox(FVector(186, -41, 4), FVector(200, 41, 194)).TransformBy(StationRoots[int32(EStation::Inventory)]->GetComponentTransform());
}

float ABridgeRoom::FlickerShare(bool bLowCharge) const
{
	// Мигание — поверх плавного уровня лампы, иначе медленное возвращение света его сгладило бы.
	// Монстр приближается или сцена велит мигать (шаг Flicker) — провалы часто и глубоко, а чем монстр ближе, тем чаще
	// (промежуток тот же: не чаще трёх в секунду); низкий заряд — изредка, как перебои в проводке.
	const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	const float Now = GetWorld()->GetTimeSeconds();
	const UMenuVoyage* Menu = GetWorld()->GetSubsystem<UMenuVoyage>();
	const UMonsterSystem* Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	if (Monster->GetState() == EMonsterState::Approach)
	{
		const float Chance = FMath::Lerp(Look.FlickerMonsterChance, Look.FlickerMonsterLateChance, Monster->GetStateShare());
		return ElectricFlicker(Now, Look.FlickerSlotSeconds, Chance, Look.FlickerDepth);
	}
	if (GetWorld()->GetSubsystem<UCutsceneSystem>()->IsFlickering() || (Menu && Menu->IsShown() && Menu->IsFlickering()))
	{
		return ElectricFlicker(Now, Look.FlickerSlotSeconds, Look.FlickerMonsterChance, Look.FlickerDepth);
	}
	return bLowCharge ? ElectricFlicker(Now, Look.FlickerSlotSeconds, Look.FlickerLowChargeChance, Look.FlickerDepth) : 1.f;
}
