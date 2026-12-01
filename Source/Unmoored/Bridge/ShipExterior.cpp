#include "Bridge/ShipExterior.h"

#include "Bridge/BridgeRoom.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/Ocean.h"
#include "Bridge/ShipHull.h"
#include "Bridge/StageParticles.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Instruments/InstrumentParts.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"

namespace
{
	// Всё — в осях кабины (X — к носу, Y — вправо, Z — вверх; см), по плану Bridge/ShipHull.
	// Из рубки глаз (150 см над полом) видит бак через переднее окно от X 220 (ниже — подоконник) до форштевня и вверх
	// до кромки окна — на мачте это около 240 см; у бортов — верх фальшборта и то, что над ним, от X -212 до 212.

	// Бак: палуба — плита по линии ShipHull::BowHalfWidth от стены рубки до форштевня, борт под ней уходит в воду.
	const int32 BowSegments = 40;           // отрезков линии бака от борта до борта
	const FVector2D DeckFanCenter(380, 0);  // палуба собирается веером из этой точки
	const double HullBottomZ = -230;
	const double HullTuckCm = 30;           // у воды нос уже, чем у палубы: развал

	// Леера по краю бака вместо фальшборта: стойки, верхний поручень — труба, средний — трос, по кромке — низкая планка.
	// Глухой фальшборт закрыл бы из рубки воду впереди дальше, чем на 30 м, — там вещи в море из сцен.
	const double EdgeInsetCm = 7;
	const int32 Stanchions = 21;
	const double StanchionRadius = 2;
	const double TopRailZ = 188;
	const double MidRailZ = 142;
	const double TopRailRadius = 2.2;
	const double WireRadius = 0.8;
	const double ToeRailZ = 97;
	const double ToeRailRadius = 2.5;

	// Брашпиль посреди бака: станина, две щеки, вал поперёк судна, звёздочки под цепь, турачки по концам, редуктор
	// с мотором посередине, штурвальчики тормозов на щеках. Перед рубкой (X до 340) палуба свободна: туда кладёт
	// щупальце кракен в погоне.
	const double WindlassX = 395;
	const double ShaftZ = 132;
	const double GypsyY = 30;
	const double GypsyRadius = 19;
	const double GypsyWidth = 11;
	const double CheekY = 55;
	const double WarpingY = 80;

	// Якорная цепь правого борта (левого — зеркально): из цепной трубы вверх, через звёздочку, вниз на палубу, через
	// стопор — в клюз. Звенья через LinkCm, каждое следующее повёрнуто на четверть оборота.
	const FVector ChainPath[] = {
		FVector(352, 30, 96), FVector(356, 30, 112), FVector(366, 30, 136), FVector(380, 30, 149), FVector(395, 30, 152),
		FVector(410, 30, 148), FVector(428, 31, 128), FVector(446, 34, 100), FVector(470, 40, 98), FVector(500, 48, 98),
		FVector(522, 55, 96) };
	const double LinkCm = 6.5;
	const FVector ChainStopper(470, 40, 99);
	const FVector HawsePipe(522, 55, 95);
	const FVector SpurlingPipe(352, 30, 95);

	// Мачта перед брашпилем. Из рубки её видно до верхней кромки окна — выше крыша, туда уходят ванты, штаг и антенны.
	// На ней: рея с фалами, отражателем радара и антеннами, два белых огня (буксир с возом), палубный огонь, колокол.
	const FVector MastFoot(470, 0, ShipHull::BowDeckZ);
	const double MastTopZ = 700;
	const double MastRadius = 7;
	const double StayFromZ = 560;   // откуда идут ванты и штаг
	const double YardZ = 230;
	const double YardHalf = 65;
	// Огни — ниже реи: из рубки поверх брашпиля мачта видна примерно от 155 см, а у верхней кромки окна в первые вахты
	// висит строка подсказки.
	const FVector MastLightAt[] = { FVector(458, 0, 166), FVector(458, 0, 182) };  // низ каждого огня: на кормовой стороне мачты, к рубке
	const FVector DeckLampAt(484, 0, 199);    // палубный огонь смотрит вниз
	const FVector BellAt(466, -19, 150);      // низ колокола: сбоку мачты, огни не заслоняет

	// Кнехты, грибок и гусак вентиляции, люк форпика, лужи на палубе, огни бортов, круг на леерах, бухта каната.
	const FVector BittsAt(485, 135, ShipHull::BowDeckZ);   // и зеркально на левом борту
	const FVector MushroomVent(440, 125, ShipHull::BowDeckZ);
	const FVector GooseneckVent(425, -125, ShipHull::BowDeckZ);
	const FVector HatchCenter(345, 125, ShipHull::BowDeckZ);
	const FVector LockerCenter(250, 130, ShipHull::BowDeckZ);    // рундук с замком: справа, слева через бак ложится щупальце кракена
	const FVector PuddleAt[] = { FVector(330, -40, 0), FVector(362, 62, 0), FVector(452, -72, 0), FVector(512, 18, 0), FVector(300, -150, 0) };
	const double PuddleRadius[] = { 26, 17, 22, 30, 15 };
	const FVector SideLightAt(432, 212, 152);  // правый, зелёный; левый — красный, зеркально
	const FVector LifebuoyAt(345, 250, 148);
	const FRotator LifebuoyTurn(0, -18, 80);   // круг лежит в своей плоскости XY: на ребро вдоль лееров
	const FVector RopeCoilAt(290, 200, 107);   // ноль модели — в середине бухты высотой 24 см
	const TCHAR* LifebuoyPath = TEXT("/Game/Fab/Megascans_Lifebuoy/Lifebuoy_vkoqbcrfa_Mid");
	const TCHAR* RopeCoilPath = TEXT("/Game/Fab/Megascans_Rope_Coil/Rope_Coil_vcsoddfs_Mid");
	// Швартовный конец от правого кнехта по палубе к бухте.
	const FVector MooringLine[] = { FVector(485, 122, 112), FVector(472, 118, 99), FVector(420, 135, 97.5), FVector(360, 158, 97.5), FVector(318, 178, 101) };

	// У бортов рубки (фальшборт — Bridge/ShipHull): снаружи покрышки-кранцы на канатах через планширь, на левом изнутри —
	// спасательный круг, на обоих — антенны на планшире. Посередине борта (|X| до 150) пусто: там через фальшборт лезут
	// монстр ночи (AMonsterFigure, X ±95) и монстры сцен (толпа и приход — до X ±125, тело шире на 25 см), а на правом
	// борту — шлюпбалка лебёдки.
	const double TyreX[] = { 185, -200 };
	const double AntennaX = 205;
	const FVector SideLifebuoyAt(-185, -274, 92);
	const double TyreRadius = 22;      // от оси до середины резины
	const double TyreThickness = 8;
	const double TyreZ = 100;

	// Корма за рубкой (план — Bridge/ShipHull): палуба со скруглёнными углами, под ней борт, по кромке — ватервейс
	// (низкая планка) и леера: стойки, поручень и два прутка под ним. Глухой фальшборт вдоль рубки кончается скосом.
	// Сквозь леера с воды видно палубу и того, кто на ней стоит или сидит (вид главного меню), а из иллюминатора
	// двери — кильватерный след. Стойки стоят в стороне от мест, где через поручень лезут фигуры: X -440 у левого
	// борта (меню), Y -120, -51 и 25 на транце (сцены).
	const int32 AftCornerSteps = 10;
	const FVector2D AftDeckCenter(-540, 0);
	const double AftToeCm = 12;
	const double AftToeRadius = 4.6;
	const double AftTopRailRadius = 2.4;
	const double AftMidRailRadius = 1.1;
	const double AftMidRails[] = { 0.36, 0.68 };       // прутки: доли высоты от ватервейса до поручня
	const double AftStanchionRadius = 2;
	const double AftStanchionX[] = { -300, -390, -490, -590, -690 };
	const double AftCornerStanchions[] = { 1.0 / 3, 2.0 / 3, 1.0 };  // доли дуги угла от борта к транцу
	const double RakeCm = 80;                           // скос фальшборта: на столько к корме он сходит к ватервейсу
	// Буксирные дуги — трубы поперёк палубы от борта до борта: стойки до HoopLegZ, выше — половина эллипса с вершиной
	// HoopTopZ. Под ними фигуры проходят в рост (у |Y| 130 — 2,3 м), буксирный трос скользит поверх. По вершинам дуги
	// связывает труба вдоль судна. Труба толстая, как у настоящих буксирных арок (13 см): по ней ходит трос под нагрузкой.
	const double HoopX[] = { -560, -740 };
	const double HoopFootY = 262;
	const double HoopLegZ = 120;
	const double HoopTopZ = 250;
	const double HoopRadius = 6.5;
	const int32 HoopSteps = 18;
	const double HoopTieRadius = 4.5;
	// Лужи на палубе кормы: середина и радиус; соседние сливаются в одну неровную.
	const FVector AftPuddles[] = { FVector(-285, 95, 30), FVector(-306, 130, 18), FVector(-385, -20, 26), FVector(-412, 2, 16),
		FVector(-505, 110, 34), FVector(-542, 132, 20), FVector(-655, 40, 28), FVector(-700, 190, 22), FVector(-790, -60, 30),
		FVector(-816, -34, 18), FVector(-600, -222, 20), FVector(-470, -235, 16) };
	// Оборудование кормы — как на портовом буксире 60–80-х (места — ShipHull::SternGear). У стены рубки буксирный гак
	// на тумбе; у бортов кнехты; у правого борта шпиль: швартов заведён на кнехт, взят шлагами на барабан шпиля, ходовой
	// конец уложен бухтой ближе к рубке; у левого — люк с задрайками и штурвалом, у лееров левой раковины — прожектор
	// на стойке; грибок вентиляции — у правого борта ближе к рубке; за леерами раковин покрышки на цепях. Настил — стальные листы: продольные швы поясов и поперечные стыки вразбежку;
	// у оборудования и у ватервейса ржавые пятна. Середина палубы (|Y| до 85) и транец при Y от -155 до 60 пусты: там
	// ходят и лезут через поручень фигуры. Из иллюминатора двери видно конус в 23° вокруг оси судна: вещи одного борта
	// стоят на разной глубине (ближняя ниже в кадре), чтобы не сливаться в одно пятно.
	const double SeamY[] = { -210, -70, 70, 210 };
	const double SeamWidthCm = 3.5;
	const double SeamHeightCm = 0.5;
	struct FButt
	{
		double X;
		double FromY;
		double ToY;
	};
	const FButt Butts[] = { { -420, -70, 70 }, { -700, -70, 70 }, { -300, 70, 210 }, { -560, 70, 210 }, { -820, 70, 210 },
		{ -300, -210, -70 }, { -560, -210, -70 }, { -820, -210, -70 }, { -440, 210, 279 }, { -700, 210, 279 }, { -440, -279, -210 }, { -700, -279, -210 } };
	// Ржавые пятна: середина и радиус; у каждого сбоку два пятна поменьше (RustBlots: сдвиг и размер в долях радиуса) —
	// пятно выходит неровным.
	const FVector RustBlots[] = { FVector(0, 0, 1), FVector(0.6, 0.35, 0.6), FVector(-0.45, 0.55, 0.5) };
	const FVector RustStains[] = { FVector(-748, 236, 16), FVector(-790, 196, 12), FVector(-752, -238, 15), FVector(-792, -198, 12),
		FVector(-722, 128, 18), FVector(-768, 112, 12), FVector(-704, 84, 11), FVector(-722, -94, 16), FVector(-626, -172, 14),
		FVector(-616, -158, 9), FVector(-520, 258, 16), FVector(-540, 248, 10), FVector(-640, -256, 18), FVector(-852, 28, 18),
		FVector(-858, 6, 11), FVector(-850, -84, 14), FVector(-350, -108, 18), FVector(-372, -98, 11), FVector(-486, 218, 14),
		FVector(-572, 246, 12), FVector(-742, -250, 11), FVector(-480, 52, 12), FVector(-604, 64, 9), FVector(-826, -214, 11) };
	const FVector2D HawserCoilAt(-660, 112);   // бухта швартова: ниже щиколотки, через неё переступают
	const double HawserRadius = 2.8;
	const double CoilInnerCm = 14;
	const int32 CoilTurns = 5;
	const int32 CoilSteps = 18;                // отрезков на виток
	const double CoilEndDegrees = 120;         // где кончается наружный виток: отсюда трос уходит к шпилю по касательной
	const double CapstanWaistCm = 17;          // барабан шпиля там, где лежат шлаги
	const int32 CapstanWrapSteps = 33;         // почти два шлага: трос сходит с барабана по касательной к кнехту
	const double QuarterTyreDegrees = 60;      // покрышка висит у стойки лееров на этой доле дуги угла, от борта к транцу
	const double QuarterTyreZ = 38;
	// Палубный фонарь — прожектор на короткой стойке у лееров левой раковины: середина его стекла и точка, в которую он
	// смотрит, — крышка люка. Из двери рубки это контровой свет: мокрая крышка люка и настил вокруг блестят. Луч узкий:
	// пути фигур (ось судна, диагональ с правого борта, транец) остаются в стороне от него — тех, кто идёт по корме,
	// прожектор не высвечивает. Светит только на детали кормы (канал освещения 2), без тени; до рубки свет не достаёт.
	const FVector SternLampHead(-835, -222, 118);
	const FVector SternLampAimAt(-650, -150, 30);
	const float SternLightRadiusCm = 420.f;
	const float SternLightConeDegrees = 30.f;
	const float SternLightInnerConeDegrees = 14.f;
	// Фонарь в клетке на кронштейне у фальшборта (правый борт; левый — зеркально): светит на планширь и покрышку рядом.
	// Радиус света меньше, чем до стены рубки, — в рубку он не попадает.
	const FVector SideLampAt(165, 266, 106);   // низ фонаря
	const float SideLampRadiusCm = 70.f;

	// Брызги у форштевня на ходу (частицы «spray», Bridge/StageParticles): нос изредка зарывается в волну (раз в BowSpraySeconds),
	// то с левой, то с правой скулы, и вода взлетает над баком.
	const FVector BowSprayAt(570, 70, 40);   // вода бьёт в развал скулы и взлетает выше кромки бака
	const float BowSpraySeconds = 11.f;
	const float BowSprayShare = 0.08f;   // доля периода, пока летит вода
	const float BowSprayRate = 0.4f;      // реже облачко водяной пыли: оно не должно заслонять море впереди

	// Цвета деталей без скана и огней. Яркий цвет в M_Shape светится сам.
	const FFinish WetRubber{ FLinearColor(0.012f, 0.012f, 0.013f), 0.3f };
	const FFinish WetChain{ FLinearColor(0.045f, 0.030f, 0.020f), 0.35f };
	const FFinish WetRope{ FLinearColor(0.070f, 0.055f, 0.040f), 0.55f };
	const FFinish Wire{ FLinearColor(0.060f, 0.062f, 0.065f), 0.3f };
	const FFinish Puddle{ FLinearColor(0.006f, 0.007f, 0.008f), 0.03f };
	const FFinish AftPuddle{ FLinearColor(0.030f, 0.034f, 0.038f), 0.12f };  // на корме светлее: днём чёрный диск читался дырой в палубе
	const FFinish RustStain{ FLinearColor(0.040f, 0.024f, 0.016f), 0.8f };
	const FFinish WetBrass{ FLinearColor(0.26f, 0.17f, 0.06f), 0.25f };
	const FFinish LampGlass{ FLinearColor(0.03f, 0.03f, 0.03f), 0.2f };  // огонь не горит
	const FLinearColor MastLightColor(0.75f, 0.65f, 0.47f);  // приглушён: огонь прямо по курсу, не слепит
	const FLinearColor DeckLampColor(1.0f, 0.72f, 0.42f);  // и фонарей у бортов
	const FLinearColor PortColor(1.0f, 0.06f, 0.03f);
	const FLinearColor StarboardColor(0.08f, 1.0f, 0.42f);

	// Огни горят, пока темно (дневной свет ниже DarkBelowDaylight) или туман; зажигаются и гаснут за LightsSwitchSeconds.
	const float DarkBelowDaylight = 0.5f;
	const float LightsSwitchSeconds = 1.5f;
	const float NavGlowRadiusCm = 160.f;
	const float DeckLightConeDegrees = 60.f;
	const float DeckLightInnerConeDegrees = 30.f;
	const float DeckLightRadiusCm = 250.f;

	// Прожекторы освещения палубы — снаружи над окнами рубки (оси поста: X — за окно), у кромки крыши: светят от рубки
	// вперёд и вниз — на бак и на палубы у бортов. Нижний край конуса смотрит отвесно вниз, перед стеной: в рубку свет
	// не попадает, тень не нужна. Из рубки их не видно — только освещённую палубу.
	const EStation FloodStations[] = { EStation::Radio, EStation::Course, EStation::Finds };
	const FVector FloodAt(212, 0, 232);
	const float FloodPitch[] = { -20.f, -30.f, -20.f };   // у бортов — пологий и широкий: палуба у борта узкая и длинная
	const float FloodConeDegrees[] = { 70.f, 60.f, 70.f };  // нижний край конуса — отвесно вниз (-90°)
	const float FloodInnerConeDegrees = 25.f;
	const float FloodRadiusCm[] = { 300.f, 450.f, 300.f };  // до форштевня и до края окна вдоль борта: меньше — дешевле
	const float FloodFogGlow = 0.3f;  // в тумане светят на палубу, а не стеной света: ореол в тумане — у палубного огня

	// Живой фон. Ветер — доля, 1 — свежий: направление — AOcean::GetWindCm (туда же сносит туман и обломки); ночью свежее,
	// днём слабее, в тумане почти штиль; порывы — два медленных синуса; на ходу к нему добавляется встречный.
	const float WindNight = 1.f;
	const float WindDay = 0.55f;
	const float WindFog = 0.3f;
	const float WindUnderway = 0.7f;
	const float WindGust = 0.25f;
	const float UnderwayRampSeconds = 4.f;
	// Флаг на правом ноке реи: шкаторина по фалу — отвесно вниз от FlagTop, полотнище выцветшее, край рваный (доля длины
	// по строкам точек сверху вниз). Волна бежит от фала к краю, тем выше и чаще, чем сильнее ветер; слабый ветер —
	// флаг обвисает до FlagDroopDegrees. Фал на левом ноке провисает и выгибается по ветру, по нему бежит рябь.
	const FVector FlagTop(472, 50, 222);
	const double FlagHoistCm = 26;
	const double FlagFlyCm = 40;
	const int32 FlagColumns = 10;
	const double FlagRagged[] = { 1.0, 0.84, 0.95, 0.76, 0.9, 0.82 };
	const double FlagWaveCm = 5;
	const double FlagWaveLengthCm = 30;
	const double FlagWaveRadiansPerSecond = 8;  // при ветре 1
	const double FlagDroopDegrees = 65;
	const FFinish FlagCloth{ FLinearColor(0.2f, 0.035f, 0.025f), 0.85f };
	const FVector HalyardFrom(472, -57, 228);
	const FVector HalyardTo(472, -9, 186);
	const double HalyardPushCm = 5;
	const double HalyardSagCm = 2;

	// Треугольник лицевой, если со стороны нормали его вершины идут по часовой стрелке (оси движка левые), — как в FPartMesh.
	void AddTriangle(FPartMesh& Mesh, int32 A, int32 B, int32 C)
	{
		const FVector Cross = FVector::CrossProduct(Mesh.Vertices[B] - Mesh.Vertices[A], Mesh.Vertices[C] - Mesh.Vertices[A]);
		const bool bFlip = FVector::DotProduct(Cross, Mesh.Normals[A] + Mesh.Normals[B] + Mesh.Normals[C]) > 0;
		Mesh.Triangles.Append({ A, bFlip ? C : B, bFlip ? B : C });
	}

	// Флаг: шкаторина — отвесно вниз от нуля сетки, полотнище уходит по Along. Поперёк полотнища бежит волна высотой
	// Wave: у фала её нет, к краю — во всю. Обе стороны — свои треугольники: материал односторонний.
	void BuildFlag(FPartMesh& Mesh, const FVector& Along, double Wave, double Phase)
	{
		const FVector Across = FVector::CrossProduct(Along, FVector::UpVector).GetSafeNormal();
		const int32 Rows = UE_ARRAY_COUNT(FlagRagged);
		for (const double Face : { 1.0, -1.0 })
		{
			const int32 First = Mesh.Vertices.Num();
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				const double Length = FlagFlyCm * FlagRagged[Row];
				for (int32 Column = 0; Column <= FlagColumns; ++Column)
				{
					const double Share = double(Column) / FlagColumns;
					const double Angle = TWO_PI * Share * Length / FlagWaveLengthCm - Phase + 0.6 * Row / (Rows - 1);
					const double Slope = Wave * (FMath::Sin(Angle) / Length + Share * TWO_PI / FlagWaveLengthCm * FMath::Cos(Angle));
					Mesh.Vertices.Add(Along * Share * Length - FVector(0, 0, FlagHoistCm * Row / (Rows - 1)) + Across * Wave * Share * FMath::Sin(Angle));
					Mesh.Normals.Add((Across - Along * Slope).GetSafeNormal() * Face);
				}
			}
			for (int32 Row = 0; Row + 1 < Rows; ++Row)
			{
				for (int32 Column = 0; Column < FlagColumns; ++Column)
				{
					const int32 A = First + Row * (FlagColumns + 1) + Column;
					const int32 Below = A + FlagColumns + 1;
					AddTriangle(Mesh, A, A + 1, Below + 1);
					AddTriangle(Mesh, A, Below + 1, Below);
				}
			}
		}
	}

	// Провисший конец от From до To: середина провисает на SagCm и выгибается на Push; рябь Ripple (доля выгиба) бежит вдоль.
	TArray<FVector> SlackLine(const FVector& From, const FVector& To, const FVector& Push, double SagCm, double Ripple, double Phase)
	{
		TArray<FVector> Path;
		const int32 Points = 9;
		for (int32 Index = 0; Index < Points; ++Index)
		{
			const double Share = double(Index) / (Points - 1);
			const double Belly = 4 * Share * (1 - Share);  // на концах — 0, посередине — 1
			Path.Add(FMath::Lerp(From, To, Share) + (Push * (1 + Ripple * FMath::Sin(Phase - 9 * Share)) - FVector(0, 0, SagCm)) * Belly);
		}
		return Path;
	}

	// Труба вдоль ломаной: в каждой точке — кольцо из Sides вершин поперёк пути, соседние кольца соединены гранями.
	// Сечение переносится от точки к точке без поворота вокруг пути, поэтому труба не перекручивается на изгибах.
	// Так сделаны поручни, тросы, снасти, канаты и гусак вентиляции. Концы открыты: у тонких труб их не видно.
	void AddTube(FPartMesh& Mesh, TArrayView<const FVector> Path, double Radius, int32 Sides)
	{
		const int32 First = Mesh.Vertices.Num();
		FVector Side = FVector::CrossProduct(Path[1] - Path[0], FVector::UpVector);
		Side = Side.IsNearlyZero() ? FVector::RightVector : Side.GetSafeNormal();
		for (int32 Index = 0; Index < Path.Num(); ++Index)
		{
			const FVector Along = (Path[FMath::Min(Index + 1, Path.Num() - 1)] - Path[FMath::Max(Index - 1, 0)]).GetSafeNormal();
			Side = (Side - Along * FVector::DotProduct(Side, Along)).GetSafeNormal();
			const FVector Up = FVector::CrossProduct(Side, Along);
			for (int32 Corner = 0; Corner < Sides; ++Corner)
			{
				const double Angle = TWO_PI * (Corner + 0.5) / Sides;
				const FVector Out = Side * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
				Mesh.Vertices.Add(Path[Index] + Out * Radius);
				Mesh.Normals.Add(Out);
			}
		}
		for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
		{
			for (int32 Corner = 0; Corner < Sides; ++Corner)
			{
				const int32 A = First + Index * Sides + Corner;
				const int32 B = First + Index * Sides + (Corner + 1) % Sides;
				AddTriangle(Mesh, A, B, B + Sides);
				AddTriangle(Mesh, A, B + Sides, A + Sides);
			}
		}
	}

	// Тело вращения формы Shape с осью вдоль Axis; начало формы — в From.
	void AddTurned(FPartMesh& Mesh, const FPartShape& Shape, const FVector& From, const FVector& Axis)
	{
		Mesh.Add(Shape, FTransform(FRotationMatrix::MakeFromZ(Axis).Rotator(), From));
	}

	// Пруток или труба от A до B.
	void AddRod(FPartMesh& Mesh, const FVector& A, const FVector& B, double Radius, int32 Sides = 8)
	{
		AddTurned(Mesh, PartShapes::Disc(Radius, FVector::Dist(A, B), 0, 0, Sides), A, B - A);
	}

	// Коробка: середина, размер, поворот вокруг вертикали. Углы чуть скруглены.
	void AddBox(FPartMesh& Mesh, const FVector& Center, const FVector& Size, double Yaw = 0)
	{
		Mesh.Add(PartShapes::Plate(FVector2D(Size.X, Size.Y), Size.Z, 0.6, 0.3), FTransform(FRotator(0, Yaw, 0), Center - FVector(0, 0, Size.Z / 2)));
	}

	// Покрышка-кранец: тор вокруг оси Axis с серединой в Center.
	void AddTyre(FPartMesh& Mesh, const FVector& Center, const FVector& Axis)
	{
		FPartShape Shape;
		Shape.Sides = 20;
		for (int32 Step = 0; Step <= 10; ++Step)
		{
			const double Angle = -HALF_PI + TWO_PI * Step / 10;  // снизу наружу, вверх, к оси и снова вниз
			Shape.Profile.Add({ TyreRadius + TyreThickness * FMath::Cos(Angle), TyreThickness * FMath::Sin(Angle) });
		}
		AddTurned(Mesh, Shape, Center, Axis);
	}

	// Цепь вдоль ломаной: звенья — вытянутые кольца, через одно повёрнутые вокруг цепи на четверть оборота.
	void AddChain(FPartMesh& Mesh, TArrayView<const FVector> Path)
	{
		FPartShape Link = PartShapes::Ring(1.5, 3.2, 1.3, 0);
		Link.Sides = 8;
		int32 Count = 0;
		for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
		{
			const FVector Span = Path[Index + 1] - Path[Index];
			const FVector Along = Span.GetSafeNormal();
			FVector Flat = FVector::CrossProduct(Along, FVector::CrossProduct(FVector::UpVector, Along)).GetSafeNormal();
			Flat = Flat.IsNearlyZero() ? FVector::ForwardVector : Flat;  // цепь вертикально: «плашмя» — к носу
			const FVector Across = FVector::CrossProduct(Along, Flat);
			const int32 Links = FMath::Max(1, FMath::RoundToInt(Span.Size() / LinkCm));
			for (int32 Step = 0; Step < Links; ++Step, ++Count)
			{
				const FVector Axis = Count % 2 ? Across : Flat;
				const FRotator Turn = FRotationMatrix::MakeFromZX(Axis, Along).Rotator();
				const FVector At = Path[Index] + Span * (Step + 0.5) / Links - Axis * 0.65;
				Mesh.Add(Link, FTransform(Turn, At, FVector(1.45, 1, 1)));  // звено длиннее, чем шире
			}
		}
	}

	// Точка на линии бака: Angle от -90° (левый борт у рубки) через 0 (форштевень) до 90° (правый борт); Inset — внутрь.
	FVector2D BowEdge(double Angle, double Inset)
	{
		const double Length = ShipHull::StemCm - ShipHull::BowCm;
		const FVector2D Point(ShipHull::BowCm + Length * FMath::Cos(Angle), ShipHull::SideCm * FMath::Sin(Angle));
		const FVector2D Out = FVector2D(FMath::Cos(Angle) / Length, FMath::Sin(Angle) / ShipHull::SideCm).GetSafeNormal();
		return Point - Out * Inset;
	}

	double EdgeAngle(int32 Step, int32 Steps)
	{
		return -HALF_PI + PI * Step / Steps;
	}

	// Ломаная вдоль линии бака на высоте Z.
	TArray<FVector> AlongBow(double Inset, double Z)
	{
		TArray<FVector> Path;
		for (int32 Step = 0; Step <= BowSegments; ++Step)
		{
			Path.Add(FVector(BowEdge(EdgeAngle(Step, BowSegments), Inset), Z));
		}
		return Path;
	}

	FVector Mirror(const FVector& Point)
	{
		return FVector(Point.X, -Point.Y, Point.Z);
	}

	// Где на этом Y кончается палуба кормы: транец, а за его прямой частью — дуга угла (план — Bridge/ShipHull).
	double AftEdgeX(double Y)
	{
		const double Beyond = FMath::Abs(Y) - ShipHull::SternCorner().Y;
		const double Radius = ShipHull::SternRoundCm - ShipHull::BulwarkHalfCm;
		return Beyond <= 0 ? ShipHull::SternCm + ShipHull::BulwarkHalfCm : ShipHull::SternCorner().X - FMath::Sqrt(FMath::Max(Radius * Radius - Beyond * Beyond, 0.0));
	}
}

AShipExterior::AShipExterior()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Ship"));

	// Палубный огонь на мачте светит прямо вниз: конус ложится на бак и не достаёт до рубки, поэтому тень ему не нужна.
	DeckLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("DeckLight"));
	DeckLight->SetupAttachment(RootComponent);
	DeckLight->SetRelativeLocationAndRotation(DeckLampAt - FVector(0, 0, 2), FRotator(-90, 0, 0));
	DeckLight->SetMobility(EComponentMobility::Movable);
	DeckLight->IntensityUnits = ELightUnits::Candelas;
	DeckLight->AttenuationRadius = DeckLightRadiusCm;
	DeckLight->OuterConeAngle = DeckLightConeDegrees;
	DeckLight->InnerConeAngle = DeckLightInnerConeDegrees;
	DeckLight->SetCastShadows(false);

	for (int32 Index = 0; Index < int32(UE_ARRAY_COUNT(Floods)); ++Index)
	{
		const float Yaw = GetStationYaw(FloodStations[Index]);
		USpotLightComponent* Flood = CreateDefaultSubobject<USpotLightComponent>(*FString::Printf(TEXT("Flood%d"), Index));
		Flood->SetupAttachment(RootComponent);
		Flood->SetRelativeLocationAndRotation(FRotator(0, Yaw, 0).RotateVector(FloodAt), FRotator(FloodPitch[Index], Yaw, 0));
		Flood->SetMobility(EComponentMobility::Movable);
		Flood->IntensityUnits = ELightUnits::Candelas;
		Flood->AttenuationRadius = FloodRadiusCm[Index];
		Flood->OuterConeAngle = FloodConeDegrees[Index];
		Flood->InnerConeAngle = FloodInnerConeDegrees;
		Flood->SetCastShadows(false);
		Flood->VolumetricScatteringIntensity = FloodFogGlow;
		Floods[Index] = Flood;
	}

	// Отсвет огней бортов: маленький радиус — до рубки он не достаёт.
	const auto AddGlow = [this](const TCHAR* Name, const FVector& At, const FLinearColor& Color)
	{
		UPointLightComponent* Glow = CreateDefaultSubobject<UPointLightComponent>(Name);
		Glow->SetupAttachment(RootComponent);
		Glow->SetRelativeLocation(At);
		Glow->SetMobility(EComponentMobility::Movable);
		Glow->IntensityUnits = ELightUnits::Candelas;
		Glow->AttenuationRadius = NavGlowRadiusCm;
		Glow->SetLightColor(Color);
		Glow->SetCastShadows(false);
		return Glow;
	};
	SternLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("SternLight"));
	SternLight->SetupAttachment(RootComponent);
	SternLight->SetRelativeLocationAndRotation(SternLampHead, (SternLampAimAt - SternLampHead).Rotation());
	SternLight->SetMobility(EComponentMobility::Movable);
	SternLight->IntensityUnits = ELightUnits::Candelas;
	SternLight->AttenuationRadius = SternLightRadiusCm;
	SternLight->OuterConeAngle = SternLightConeDegrees;
	SternLight->InnerConeAngle = SternLightInnerConeDegrees;
	SternLight->SetCastShadows(false);
	SternLight->LightingChannels.bChannel0 = false;
	SternLight->LightingChannels.bChannel2 = true;

	PortGlow = AddGlow(TEXT("PortGlow"), Mirror(SideLightAt) + FVector(4, 6, 6), PortColor);
	StarboardGlow = AddGlow(TEXT("StarboardGlow"), SideLightAt + FVector(4, -6, 6), StarboardColor);
	SideGlows[0] = AddGlow(TEXT("PortLampGlow"), Mirror(SideLampAt) + FVector(0, 4, 8), DeckLampColor);
	SideGlows[1] = AddGlow(TEXT("StarboardLampGlow"), SideLampAt + FVector(0, -4, 8), DeckLampColor);
	for (const TObjectPtr<UPointLightComponent>& Glow : SideGlows)
	{
		Glow->AttenuationRadius = SideLampRadiusCm;
	}
}

void AShipExterior::BeginPlay()
{
	Super::BeginPlay();
	DeckLight->SetLightColor(GetGameInstance()->GetSubsystem<UGameData>()->GetLook().DeckLampColor);
	SternLight->SetLightColor(GetGameInstance()->GetSubsystem<UGameData>()->GetLook().DeckLampColor);
	for (const TObjectPtr<USpotLightComponent>& Flood : Floods)
	{
		Flood->SetLightColor(GetGameInstance()->GetSubsystem<UGameData>()->GetLook().DeckLampColor);
	}
	AddForecastle();
	AddMast();
	AddSides();
	AddStern();
	AddSternGear();
	Particles = NewObject<UStageParticles>(this, TEXT("Particles"));
	Particles->SetupAttachment(RootComponent);
	Particles->RegisterComponent();
	Particles->Setup();
}

void AShipExterior::AddForecastle()
{
	const FSurfaceList& Surfaces = GetGameInstance()->GetSubsystem<UGameData>()->GetSurfaces();
	const double DeckZ = ShipHull::BowDeckZ;

	// Палуба бака веером из середины: от стены рубки (перед ней — от X 200) вдоль линии бака вокруг форштевня.
	TArray<FVector2D> Outline = { FVector2D(ShipHull::CabinCm, -ShipHull::CabinCm), FVector2D(ShipHull::BowCm, -ShipHull::CabinCm) };
	for (int32 Step = 0; Step <= BowSegments; ++Step)
	{
		Outline.Add(BowEdge(EdgeAngle(Step, BowSegments), 0));
	}
	Outline.Append({ FVector2D(ShipHull::BowCm, ShipHull::CabinCm), FVector2D(ShipHull::CabinCm, ShipHull::CabinCm) });
	FPartMesh Deck;
	Deck.Vertices.Add(FVector(DeckFanCenter, DeckZ));
	Deck.Normals.Add(FVector::UpVector);
	for (const FVector2D& Point : Outline)
	{
		Deck.Vertices.Add(FVector(Point, DeckZ));
		Deck.Normals.Add(FVector::UpVector);
	}
	for (int32 Index = 1; Index <= Outline.Num(); ++Index)
	{
		AddTriangle(Deck, 0, Index, Index % Outline.Num() + 1);
	}
	ApplySurface(AddPartMesh(this, RootComponent, FVector::ZeroVector, Deck, LampGlass), TEXT("BowDeck"), Surfaces);

	// Борт бака: от кромки палубы под воду, у воды уже — нос с развалом.
	FPartMesh Hull;
	for (int32 Step = 0; Step <= BowSegments; ++Step)
	{
		const double Angle = EdgeAngle(Step, BowSegments);
		const FVector2D Out = BowEdge(Angle, 0) - BowEdge(Angle, 1);
		for (const FVector& Point : { FVector(BowEdge(Angle, 0), DeckZ), FVector(BowEdge(Angle, HullTuckCm), HullBottomZ) })
		{
			Hull.Vertices.Add(Point);
			Hull.Normals.Add(FVector(Out, 0.15).GetSafeNormal());
		}
	}
	for (int32 Step = 0; Step < BowSegments; ++Step)
	{
		AddTriangle(Hull, 2 * Step, 2 * Step + 1, 2 * Step + 3);
		AddTriangle(Hull, 2 * Step, 2 * Step + 3, 2 * Step + 2);
	}
	ApplySurface(AddPartMesh(this, RootComponent, FVector::ZeroVector, Hull, LampGlass), TEXT("BowHull"), Surfaces);

	// Ржавое железо бака: планка по кромке, леера, брашпиль, стопоры, клюзы и цепные трубы, кнехты, люк.
	FPartMesh Iron;
	AddTube(Iron, AlongBow(3, ToeRailZ), ToeRailRadius, 6);
	AddTube(Iron, AlongBow(EdgeInsetCm, TopRailZ), TopRailRadius, 8);
	for (int32 Step = 0; Step < Stanchions; ++Step)
	{
		const FVector2D At = BowEdge(EdgeAngle(Step, Stanchions - 1), EdgeInsetCm);
		AddRod(Iron, FVector(At, DeckZ), FVector(At, TopRailZ), StanchionRadius, 6);
	}
	AddBox(Iron, FVector(WindlassX, 0, DeckZ + 4), FVector(64, 150, 8));  // станина
	for (const double Side : { -1.0, 1.0 })
	{
		AddBox(Iron, FVector(WindlassX, Side * CheekY, DeckZ + 26), FVector(46, 10, 44));   // щека
		AddBox(Iron, FVector(WindlassX, Side * CheekY, ShaftZ + 4), FVector(18, 14, 12));   // подшипник вала
		FPartShape Gypsy = PartShapes::Disc(GypsyRadius, GypsyWidth, 1.5, 0, 7);           // семь граней — гнёзда под звенья
		AddTurned(Iron, Gypsy, FVector(WindlassX, Side * (GypsyY - GypsyWidth / 2), ShaftZ), FVector(0, Side, 0));
		FPartShape Warping;
		Warping.Sides = 16;
		Warping.Profile = { { 0, 0 }, { 16, 0 }, { 16, 2.5 }, { 12, 6 }, { 11.5, 16 }, { 12.5, 20 }, { 16, 22 }, { 16, 24 }, { 0, 24 } };
		AddTurned(Iron, Warping, FVector(WindlassX, Side * WarpingY, ShaftZ), FVector(0, Side, 0));  // турачка
		AddRod(Iron, FVector(WindlassX + 7, Side * CheekY, DeckZ + 48), FVector(WindlassX + 7, Side * CheekY, DeckZ + 64), 1.2, 6);
		FPartShape Wheel = PartShapes::Ring(8.2, 9.6, 1.4, 0);  // штурвальчик тормоза
		Wheel.Sides = 16;
		AddTurned(Iron, Wheel, FVector(WindlassX + 7, Side * CheekY, DeckZ + 64), FVector::UpVector);
		AddRod(Iron, FVector(WindlassX + 7, Side * (CheekY - 9), DeckZ + 65), FVector(WindlassX + 7, Side * (CheekY + 9), DeckZ + 65), 0.7, 4);

		const auto Here = [Side](const FVector& Point) { return Side > 0 ? Point : Mirror(Point); };
		AddBox(Iron, Here(ChainStopper), FVector(26, 14, 8), Side * 8);
		AddRod(Iron, Here(ChainStopper + FVector(0, 7, 4)), Here(ChainStopper + FVector(8, 13, 17)), 1.3, 6);  // рукоять стопора
		FPartShape Hawse = PartShapes::Ring(8.5, 13, 4, 1);
		Hawse.Sides = 16;
		AddTurned(Iron, Hawse, Here(HawsePipe), FVector::UpVector);
		FPartShape Spurling = PartShapes::Ring(6, 10, 8, 1);
		Spurling.Sides = 16;
		AddTurned(Iron, Spurling, Here(SpurlingPipe), FVector::UpVector);

		// Кнехт: плита и две тумбы с шляпками.
		const FVector Bitts = Here(BittsAt);
		AddBox(Iron, Bitts + FVector(0, 0, 1), FVector(22, 54, 2));
		for (const double Post : { -14.0, 14.0 })
		{
			AddTurned(Iron, PartShapes::Disc(7.5, 30, 0, 0, 12), Bitts + FVector(0, Post, 2), FVector::UpVector);
			AddTurned(Iron, PartShapes::Disc(9.5, 3, 0.8, 0, 12), Bitts + FVector(0, Post, 32), FVector::UpVector);
		}
	}
	AddRod(Iron, FVector(WindlassX, -WarpingY, ShaftZ), FVector(WindlassX, WarpingY, ShaftZ), 4, 10);  // вал
	ApplySurface(AddPartMesh(this, RootComponent, FVector::ZeroVector, Iron, LampGlass), TEXT("DeckIron"), Surfaces);

	// Крашеное: редуктор и мотор брашпиля, грибок и гусак вентиляции, рундук, люк форпика с задрайками.
	FPartMesh Paint;
	AddBox(Paint, FVector(WindlassX, 0, DeckZ + 23), FVector(34, 30, 30));
	AddRod(Paint, FVector(WindlassX, -15, DeckZ + 46), FVector(WindlassX, 15, DeckZ + 46), 8, 12);  // мотор поперёк судна
	AddTurned(Paint, PartShapes::Disc(7, 45, 0, 0, 12), MushroomVent, FVector::UpVector);
	FPartShape Mushroom;
	Mushroom.Sides = 16;
	Mushroom.Profile = { { 0, 0 }, { 15, 0 }, { 15, 2 }, { 12, 6 }, { 0, 8 } };
	AddTurned(Paint, Mushroom, MushroomVent + FVector(0, 0, 45), FVector::UpVector);
	AddTurned(Paint, PartShapes::Disc(10, 3, 0.5, 0, 12), GooseneckVent, FVector::UpVector);
	const FVector Gooseneck[] = { GooseneckVent, GooseneckVent + FVector(0, 0, 38), GooseneckVent + FVector(1, 0, 46),
		GooseneckVent + FVector(6, 0, 53), GooseneckVent + FVector(14, 0, 55), GooseneckVent + FVector(21, 0, 51), GooseneckVent + FVector(24, 0, 42) };
	AddTube(Paint, Gooseneck, 7, 12);
	AddBox(Paint, LockerCenter + FVector(0, 0, 17), FVector(42, 62, 34));
	AddBox(Paint, LockerCenter + FVector(0, 0, 35), FVector(46, 66, 3));    // крышка
	AddBox(Paint, LockerCenter + FVector(-23, 0, 27), FVector(2, 7, 8));    // накладка замка
	AddBox(Paint, HatchCenter + FVector(0, 0, 5), FVector(56, 48, 10));
	AddBox(Paint, HatchCenter + FVector(0, 0, 11), FVector(50, 42, 2));
	for (const FVector Dog : { FVector(-29, -14, 0), FVector(-29, 14, 0), FVector(29, -14, 0), FVector(29, 14, 0) })
	{
		AddRod(Paint, HatchCenter + Dog + FVector(0, 0, 4), HatchCenter + Dog + FVector(FMath::Sign(Dog.X) * 4, 0, 11), 1.1, 6);
	}
	ApplySurface(AddPartMesh(this, RootComponent, FVector::ZeroVector, Paint, LampGlass), TEXT("DeckPaint"), Surfaces);

	// Якорные цепи, тросы лееров, швартовный конец, лужи.
	FPartMesh Chains;
	AddChain(Chains, ChainPath);
	TArray<FVector> Port;
	for (const FVector& Point : ChainPath)
	{
		Port.Add(Mirror(Point));
	}
	AddChain(Chains, Port);
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Chains, WetChain);

	FPartMesh Wires;
	AddTube(Wires, AlongBow(EdgeInsetCm, MidRailZ), WireRadius, 4);
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Wires, Wire);

	FPartMesh Rope;
	AddTube(Rope, MooringLine, 1.6, 6);
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Rope, WetRope);

	FPartMesh Puddles;
	for (int32 Index = 0; Index < int32(UE_ARRAY_COUNT(PuddleAt)); ++Index)
	{
		AddTurned(Puddles, PartShapes::Disc(PuddleRadius[Index], 0.2, 0, 0, 14), PuddleAt[Index] + FVector(0, 0, DeckZ), FVector::UpVector);
	}
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Puddles, Puddle);

	// Огни бортов на стойках лееров: корпус и стекло. Стекло светится, пока огни горят (Tick).
	FPartMesh Housings;
	for (const double Side : { -1.0, 1.0 })
	{
		const FVector At = Side > 0 ? SideLightAt : Mirror(SideLightAt);
		AddRod(Housings, FVector(At.X, At.Y, ShipHull::BowDeckZ), At, 1.5, 6);  // стойка огня
		AddTurned(Housings, PartShapes::Disc(4.5, 2, 0.4, 0, 12), At, FVector::UpVector);
		AddTurned(Housings, PartShapes::Disc(4.5, 2, 0.4, 0.6, 12), At + FVector(0, 0, 10), FVector::UpVector);
		UProceduralMeshComponent* Glass = AddPart(this, RootComponent, At + FVector(0, 0, 2), PartShapes::Disc(3.8, 8, 0, 0, 12), LampGlass);
		Lamps.Add(Glass);
		LampColors.Add(Side > 0 ? StarboardColor : PortColor);
	}
	ApplySurface(AddPartMesh(this, RootComponent, FVector::ZeroVector, Housings, LampGlass), TEXT("DeckIron"), Surfaces);

	// Спасательный круг на леерах правого борта и бухта каната — модели Megascans (как на корме). Нет модели — их нет.
	AddModel(LifebuoyPath, LifebuoyAt, LifebuoyTurn);
	AddModel(RopeCoilPath, RopeCoilAt, FRotator(0, 25, 0));
}

void AShipExterior::AddMast()
{
	const FSurfaceList& Surfaces = GetGameInstance()->GetSubsystem<UGameData>()->GetSurfaces();
	const FVector Top(MastFoot.X, 0, MastTopZ);

	// Мачта, стакан у палубы, рея с укосинами, кронштейны огней.
	FPartMesh Iron;
	AddRod(Iron, MastFoot, Top, MastRadius, 12);
	AddTurned(Iron, PartShapes::Disc(11, 10, 1, 0, 12), MastFoot, FVector::UpVector);
	AddRod(Iron, FVector(MastFoot.X, -YardHalf, YardZ), FVector(MastFoot.X, YardHalf, YardZ), 2.5, 8);
	for (const double Side : { -1.0, 1.0 })
	{
		AddRod(Iron, FVector(MastFoot.X, Side * 6, YardZ - 16), FVector(MastFoot.X, Side * 40, YardZ - 1), 1.2, 6);
		// Штыревая антенна на конце реи уходит вверх, за кромку окна; отражатель радара висит под левым концом.
		AddTurned(Iron, PartShapes::Disc(1.8, 10, 0.3, 0, 8), FVector(MastFoot.X, Side * (YardHalf - 3), YardZ + 2), FVector::UpVector);
		AddRod(Iron, FVector(MastFoot.X, Side * (YardHalf - 3), YardZ + 12), FVector(MastFoot.X, Side * (YardHalf - 3), MastTopZ), 0.6, 4);
	}
	const FVector Reflector(MastFoot.X, -52, YardZ - 16);
	for (const FVector Axis : { FVector::UpVector, FVector::ForwardVector, FVector::RightVector })
	{
		AddTurned(Iron, PartShapes::Disc(9, 0.6, 0, 0, 4), Reflector - Axis * 0.3, Axis);
	}
	for (const FVector& Light : MastLightAt)
	{
		AddBox(Iron, FVector((MastFoot.X + Light.X) / 2 - 2, 0, Light.Z + 1), FVector(MastFoot.X - Light.X, 4, 2));
		AddTurned(Iron, PartShapes::Disc(4.5, 2, 0.4, 0, 12), Light, FVector::UpVector);
		AddTurned(Iron, PartShapes::Disc(4.5, 2, 0.4, 0.6, 12), Light + FVector(0, 0, 10), FVector::UpVector);
	}
	// Палубный огонь — отражатель раструбом вниз на кронштейне.
	AddBox(Iron, FVector((MastFoot.X + DeckLampAt.X) / 2 + 2, 0, DeckLampAt.Z + 11), FVector(DeckLampAt.X - MastFoot.X, 4, 2));
	FPartShape Hood;
	Hood.Sides = 14;
	Hood.Profile = { { 8, 0 }, { 8, 2 }, { 6, 7 }, { 3, 10 }, { 0, 11 } };
	AddTurned(Iron, Hood, DeckLampAt, FVector::UpVector);
	// Кронштейн колокола.
	AddBox(Iron, FVector(MastFoot.X - 2, BellAt.Y / 2, BellAt.Z + 18), FVector(3, -BellAt.Y, 3));
	ApplySurface(AddPartMesh(this, RootComponent, FVector::ZeroVector, Iron, LampGlass), TEXT("DeckIron"), Surfaces);

	// Огни мачты и палубного огня: стёкла светятся, пока огни горят.
	for (const FVector& Light : MastLightAt)
	{
		Lamps.Add(AddPart(this, RootComponent, Light + FVector(0, 0, 2), PartShapes::Disc(3.8, 8, 0, 0, 12), LampGlass));
		LampColors.Add(MastLightColor);
	}
	Lamps.Add(AddPart(this, RootComponent, DeckLampAt - FVector(0, 0, 0.5), PartShapes::Disc(6.5, 1, 0, 0, 14), LampGlass));
	LampColors.Add(DeckLampColor);

	// Колокол: латунь, сверху ушко; шнур от языка — ниже, со снастями.
	FPartShape Bell;
	Bell.Sides = 16;
	Bell.Profile = { { 0, 0 }, { 9, 0 }, { 8.6, 1 }, { 7, 4 }, { 5.6, 9 }, { 5.2, 13 }, { 4, 15 }, { 0, 15.5 } };
	FPartMesh Brass;
	Brass.Add(Bell, FTransform(BellAt));
	Brass.Add(PartShapes::Ball(1.6), FTransform(BellAt + FVector(0, 0, 15)));
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Brass, WetBrass);

	// Снасти уходят вверх за кромку окна: ванты к бортам бака, штаг к форштевню, фалы с реи к мачте; шнур колокола.
	// Правый фал идёт вдоль шкаторины флага, левый провисает и выгибается по ветру (ShowWind).
	FPartMesh Rigging;
	const FVector Stay(MastFoot.X, 0, StayFromZ);
	for (const double Side : { -1.0, 1.0 })
	{
		const FVector Chainplate(FVector(BowEdge(Side * 0.75, 4), ShipHull::BowDeckZ + 2));
		AddTube(Rigging, { Stay, Chainplate + FVector(0, 0, 16) }, 0.6, 4);
		AddRod(Rigging, Chainplate, Chainplate + FVector(0, 0, 16), 1.3, 6);  // талреп
	}
	AddTube(Rigging, { Mirror(HalyardFrom), FlagTop, FlagTop - FVector(0, 0, FlagHoistCm), Mirror(HalyardTo) }, 0.45, 4);
	AddTube(Rigging, { Stay, FVector(ShipHull::StemCm - 8, 0, ShipHull::BowDeckZ + 6) }, 0.6, 4);
	AddTube(Rigging, { FVector(MastFoot.X, Reflector.Y, YardZ - 2), Reflector + FVector(0, 0, 9) }, 0.4, 4);  // отражатель на штерте
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Rigging, Wire);
	FPartMesh Line;
	AddTube(Line, SlackLine(HalyardFrom, HalyardTo, FVector::ZeroVector, HalyardSagCm, 0, 0), 0.45, 4);
	Halyard = AddPartMesh(this, RootComponent, FVector::ZeroVector, Line, Wire);
	FPartMesh Cloth;
	BuildFlag(Cloth, FVector::RightVector, 0, 0);
	Flag = AddPartMesh(this, RootComponent, FlagTop, Cloth, FlagCloth);
	FPartMesh Lanyard;
	AddTube(Lanyard, { BellAt + FVector(0, 0, 3), BellAt + FVector(-2, 0, -14), BellAt + FVector(-6, 0, -22) }, 0.5, 4);
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Lanyard, WetRope);
}

void AShipExterior::AddSides()
{
	const FSurfaceList& Surfaces = GetGameInstance()->GetSubsystem<UGameData>()->GetSurfaces();
	const double Cap = ShipHull::SideRailZ + 4;  // верх планширя
	const double Outer = ShipHull::SideCm + ShipHull::BulwarkHalfCm;
	const double Inner = ShipHull::SideCm - ShipHull::BulwarkHalfCm;

	FPartMesh Iron;
	FPartMesh Rubber;
	FPartMesh Ropes;
	for (const double Side : { -1.0, 1.0 })
	{
		// Покрышки снаружи; канат через покрышку, поверх неё и через планширь вниз, к палубе.
		for (const double X : TyreX)
		{
			const double Y = Side * (Outer + TyreThickness + 1);
			AddTyre(Rubber, FVector(X, Y, TyreZ), FVector(0, 1, 0));
			const double Hole = TyreZ + TyreRadius - TyreThickness - 1;  // верх дырки
			const FVector Hang[] = { FVector(X, Y + Side * (TyreThickness + 2), Hole), FVector(X, Y, TyreZ + TyreRadius + TyreThickness + 1.5),
				FVector(X, Side * (Outer + 2), Cap + 4), FVector(X, Side * ShipHull::SideCm, Cap + 1.5), FVector(X, Side * (Inner - 2), Cap - 2),
				FVector(X, Side * (Inner - 3), 40) };
			AddTube(Ropes, Hang, 1.3, 6);
		}
		// Фонарь в клетке на кронштейне: основание, стекло, прутья клетки, колпак.
		const FVector Lamp = Side > 0 ? SideLampAt : Mirror(SideLampAt);
		AddBox(Iron, FVector(Lamp.X, Side * (Inner - 6), Lamp.Z - 1), FVector(4, 13, 2));
		AddTurned(Iron, PartShapes::Disc(5, 2, 0.4, 0, 12), Lamp, FVector::UpVector);
		for (int32 Bar = 0; Bar < 4; ++Bar)
		{
			const FVector Out = FRotator(0, 45 + 90 * Bar, 0).Vector() * 4.8;
			AddRod(Iron, Lamp + Out + FVector(0, 0, 2), Lamp + Out + FVector(0, 0, 11), 0.4, 4);
		}
		AddTurned(Iron, PartShapes::Disc(5.4, 2, 0.5, 1, 12), Lamp + FVector(0, 0, 11), FVector::UpVector);
		Lamps.Add(AddPart(this, RootComponent, Lamp + FVector(0, 0, 2), PartShapes::Disc(3.6, 9, 0, 0.8, 12), LampGlass));
		LampColors.Add(DeckLampColor);

		// Антенна на планшире у переднего края окна: основание и штырь вверх, за кромку окна.
		AddTurned(Iron, PartShapes::Disc(3, 12, 0.5, 0, 10), FVector(AntennaX, Side * ShipHull::SideCm, Cap), FVector::UpVector);
		AddRod(Iron, FVector(AntennaX, Side * ShipHull::SideCm, Cap + 12), FVector(AntennaX, Side * ShipHull::SideCm, MastTopZ), 0.7, 4);
	}
	ApplySurface(AddPartMesh(this, RootComponent, FVector::ZeroVector, Iron, LampGlass), TEXT("DeckIron"), Surfaces);
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Rubber, WetRubber);
	AddPartMesh(this, RootComponent, FVector::ZeroVector, Ropes, WetRope);

	// Спасательный круг на левом фальшборте изнутри.
	AddModel(LifebuoyPath, SideLifebuoyAt, FRotator(0, 0, 90));
}

UProceduralMeshComponent* AShipExterior::AddAftPart(const FPartMesh& Mesh, const TCHAR* Surface, const FFinish& Finish)
{
	// Детали кормы — в канале освещения 2, как у ABridgeRoom: их освещают свет неба над кормой, фонарь над дверью,
	// палубный фонарь у раковины и лампа кабины сквозь проём и иллюминатор (в главном меню — ещё луна).
	UProceduralMeshComponent* Part = AddPartMesh(this, RootComponent, FVector::ZeroVector, Mesh, Finish);
	Part->SetLightingChannels(false, false, true);
	if (Surface)
	{
		ApplySurface(Part, Surface, GetGameInstance()->GetSubsystem<UGameData>()->GetSurfaces());
	}
	return Part;
}

void AShipExterior::AddStern()
{
	// Куда от кромки вода: поперёк соседних точек линии (линия идёт от левого борта через транец к правому).
	const auto Outward = [](const TArray<FVector2D>& Line, int32 Index)
	{
		const FVector2D Along = (Line[FMath::Min(Index + 1, Line.Num() - 1)] - Line[FMath::Max(Index - 1, 0)]).GetSafeNormal();
		return FVector(-Along.Y, Along.X, 0);
	};
	const double Half = ShipHull::BulwarkHalfCm;

	// Палуба: веером из середины, от кормовой стены рубки по кромке.
	const TArray<FVector2D> DeckEdge = ShipHull::SternEdge(-ShipHull::CabinCm, Half, AftCornerSteps);
	FPartMesh Deck;
	Deck.Vertices.Add(FVector(AftDeckCenter, ShipHull::DeckZ));
	Deck.Normals.Add(FVector::UpVector);
	for (const FVector2D& Point : DeckEdge)
	{
		Deck.Vertices.Add(FVector(Point, ShipHull::DeckZ));
		Deck.Normals.Add(FVector::UpVector);
	}
	for (int32 Index = 1; Index <= DeckEdge.Num(); ++Index)
	{
		AddTriangle(Deck, 0, Index, Index % DeckEdge.Num() + 1);
	}
	AddAftPart(Deck, TEXT("SternDeck"), LampGlass);

	// Борт: снаружи — от дна до верха ватервейса, изнутри — ватервейс над палубой.
	FPartMesh Hull;
	const auto AddWall = [&Hull, &Outward](const TArray<FVector2D>& Line, double TopZ, double BottomZ, double Facing)
	{
		const int32 First = Hull.Vertices.Num();
		for (int32 Index = 0; Index < Line.Num(); ++Index)
		{
			for (const double Z : { TopZ, BottomZ })
			{
				Hull.Vertices.Add(FVector(Line[Index], Z));
				Hull.Normals.Add(Outward(Line, Index) * Facing);
			}
		}
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			AddTriangle(Hull, First + 2 * Index, First + 2 * Index + 1, First + 2 * Index + 3);
			AddTriangle(Hull, First + 2 * Index, First + 2 * Index + 3, First + 2 * Index + 2);
		}
	};
	AddWall(ShipHull::SternEdge(ShipHull::AftCm, -Half, AftCornerSteps), AftToeCm, HullBottomZ, 1);
	AddWall(ShipHull::SternEdge(ShipHull::AftCm, Half, AftCornerSteps), AftToeCm, ShipHull::DeckZ, -1);
	// Скос, которым кончается глухой фальшборт вдоль рубки: треугольная плита от планширя вниз к ватервейсу.
	for (const double Side : { -1.0, 1.0 })
	{
		const FVector Top(ShipHull::AftCm, Side * ShipHull::SideCm, ShipHull::SideRailZ);
		const FVector Foot(ShipHull::AftCm, Side * ShipHull::SideCm, AftToeCm);
		const FVector Aft(ShipHull::AftCm - RakeCm, Side * ShipHull::SideCm, AftToeCm);
		for (const double Face : { -1.0, 1.0 })
		{
			const int32 First = Hull.Vertices.Num();
			for (const FVector& Point : { Top, Foot, Aft })
			{
				Hull.Vertices.Add(Point + FVector(0, Face * Half, 0));
				Hull.Normals.Add(FVector(0, Face, 0));
			}
			AddTriangle(Hull, First, First + 1, First + 2);
		}
	}
	AddAftPart(Hull, TEXT("SternBulwark"), LampGlass);

	// Леера: ватервейс и поручень вдоль кромки, прутки между ними, стойки; поручень сходит по скосу фальшборта.
	const TArray<FVector2D> Line = ShipHull::SternEdge(ShipHull::AftCm, 0, AftCornerSteps);
	TArray<FVector> TopRail;
	TArray<FVector> ToeRail;
	for (const FVector2D& Point : Line)
	{
		TopRail.Add(FVector(Point, ShipHull::RailZ(FVector(Point, 0))));
		ToeRail.Add(FVector(Point, AftToeCm - 1.5));
	}
	FPartMesh Iron;
	AddTube(Iron, TopRail, AftTopRailRadius, 8);
	AddTube(Iron, ToeRail, AftToeRadius, 8);
	for (const double Share : AftMidRails)
	{
		TArray<FVector> MidRail;
		for (int32 Index = 0; Index < Line.Num(); ++Index)
		{
			MidRail.Add(FMath::Lerp(ToeRail[Index], TopRail[Index], Share));
		}
		AddTube(Iron, MidRail, AftMidRailRadius, 5);
	}
	const auto AddStanchion = [&Iron](const FVector2D& At)
	{
		AddRod(Iron, FVector(At, ShipHull::DeckZ), FVector(At, ShipHull::RailZ(FVector(At, 0))), AftStanchionRadius, 6);
	};
	for (const double Side : { -1.0, 1.0 })
	{
		for (const double X : AftStanchionX)
		{
			AddStanchion(FVector2D(X, Side * ShipHull::SideCm));
		}
		for (const double Share : AftCornerStanchions)
		{
			const double Turn = HALF_PI * Share;
			AddStanchion(FVector2D(ShipHull::SternCorner().X - ShipHull::SternRoundCm * FMath::Sin(Turn),
				Side * (ShipHull::SternCorner().Y + ShipHull::SternRoundCm * FMath::Cos(Turn))));
		}
		AddRod(Iron, FVector(ShipHull::AftCm, Side * ShipHull::SideCm, ShipHull::SideRailZ + 2), FVector(ShipHull::AftCm - RakeCm, Side * ShipHull::SideCm, AftToeCm), 3.6, 8);
	}
	AddAftPart(Iron, TEXT("SternRailCap"), LampGlass);

	// Буксирные дуги с подпятниками и трубы, которые их связывают.
	FPartMesh Arch;
	for (const double X : HoopX)
	{
		TArray<FVector> Hoop = { FVector(X, -HoopFootY, ShipHull::DeckZ) };
		for (int32 Step = 0; Step <= HoopSteps; ++Step)
		{
			const double Angle = PI * Step / HoopSteps;
			Hoop.Add(FVector(X, -HoopFootY * FMath::Cos(Angle), HoopLegZ + (HoopTopZ - HoopLegZ) * FMath::Sin(Angle)));
		}
		Hoop.Add(FVector(X, HoopFootY, ShipHull::DeckZ));
		AddTube(Arch, Hoop, HoopRadius, 10);
		for (const double Side : { -1.0, 1.0 })
		{
			AddTurned(Arch, PartShapes::Disc(13, 3, 0.8, 0, 12), FVector(X, Side * HoopFootY, ShipHull::DeckZ), FVector::UpVector);
		}
	}
	AddRod(Arch, FVector(HoopX[0], 0, HoopTopZ), FVector(HoopX[1], 0, HoopTopZ), HoopTieRadius, 8);
	AddAftPart(Arch, TEXT("SternArch"), LampGlass);

	// Лужи.
	FPartMesh Puddles;
	for (const FVector& Each : AftPuddles)
	{
		AddTurned(Puddles, PartShapes::Disc(Each.Z, 0.2, 0, 0, 16), FVector(Each.X, Each.Y, ShipHull::DeckZ), FVector::UpVector);
	}
	AddAftPart(Puddles, nullptr, AftPuddle);
}

void AShipExterior::AddSternGear()
{
	using namespace ShipHull;
	const FVector Up = FVector::UpVector;

	// Швы настила: продольные — от стены рубки до кромки кормы, поперечные стыки — вразбежку по поясам листов.
	FPartMesh Seams;
	for (const double Y : SeamY)
	{
		const double Edge = AftEdgeX(Y);
		AddBox(Seams, FVector((Edge - CabinCm) / 2, Y, SeamHeightCm / 2), FVector(-CabinCm - Edge, SeamWidthCm, SeamHeightCm));
	}
	for (const FButt& Butt : Butts)
	{
		AddBox(Seams, FVector(Butt.X, (Butt.FromY + Butt.ToY) / 2, SeamHeightCm / 2), FVector(SeamWidthCm, Butt.ToY - Butt.FromY, SeamHeightCm));
	}
	AddAftPart(Seams, TEXT("SternSeam"), LampGlass);

	// Ржавые пятна на настиле: у оборудования, у ватервейса, под стойками дуг.
	FPartMesh Stains;
	for (const FVector& Each : RustStains)
	{
		for (const FVector& Blot : RustBlots)
		{
			AddTurned(Stains, PartShapes::Disc(Each.Z * Blot.Z, 0.12, 0, 0, 12), FVector(Each.X + Each.Z * Blot.X, Each.Y + Each.Z * Blot.Y, DeckZ), Up);
		}
	}
	AddAftPart(Stains, nullptr, RustStain);

	FPartMesh Iron;
	// Кнехты у бортов: плита, две тумбы со шляпками, сквозь каждую — палец.
	for (const double Side : { -1.0, 1.0 })
	{
		const FVector Bitts(SternBittsAt.X, Side * SternBittsAt.Y, DeckZ);
		AddBox(Iron, Bitts + FVector(0, 0, 1.5), FVector(40, 2 * BittsPostCm + 48, 3));
		for (const double Post : { -1.0, 1.0 })
		{
			const FVector Foot = Bitts + FVector(0, Post * BittsPostCm, 3);
			AddTurned(Iron, PartShapes::Disc(11, 46, 1.5, 0, 14), Foot, Up);
			AddTurned(Iron, PartShapes::Disc(14.5, 5, 1.2, 0.8, 14), Foot + FVector(0, 0, 46), Up);
			AddRod(Iron, Foot + FVector(-20, 0, 34), Foot + FVector(20, 0, 34), 2.4, 8);
		}
	}
	// Шпиль: плита, гранёный барабан с перехватом (грани — вельпсы), головка.
	const FVector Capstan(CapstanAt, DeckZ);
	AddBox(Iron, Capstan + FVector(0, 0, 1.5), FVector(74, 74, 3));
	FPartShape Barrel;
	Barrel.Sides = 12;
	Barrel.Profile = { { 0, 0 }, { 30, 0 }, { 30, 3 }, { 25, 5 }, { 23, 11 }, { 17, 27 }, { 16, 37 }, { 18, 48 }, { 24, 58 }, { 27, 60 }, { 27, 66 }, { 22, 70 }, { 0, 72 } };
	AddTurned(Iron, Barrel, Capstan + FVector(0, 0, 3), Up);
	// Буксирный гак: тумба с фланцем, на ней вертлюг и пружинный амортизатор; гак смотрит в корму и лежит на опоре,
	// зев закрыт защёлкой, рычаг отдачи торчит вверх.
	const FVector Hook(TowHookAt, DeckZ);
	FPartShape Pedestal;
	Pedestal.Sides = 16;
	Pedestal.Profile = { { 0, 0 }, { 27, 0 }, { 27, 3 }, { 20, 4 }, { 17, 10 }, { 13, 64 }, { 16, 68 }, { 16, 84 }, { 12, 88 }, { 0, 88 } };
	AddTurned(Iron, Pedestal, Hook, Up);
	AddBox(Iron, Hook + FVector(-4, 0, 95), FVector(30, 15, 14));
	AddRod(Iron, Hook + FVector(-16, 0, 95), Hook + FVector(-50, 0, 95), 6.5, 12);
	AddTurned(Iron, PartShapes::Disc(8, 3, 0.6, 0, 12), Hook + FVector(-50, 0, 95), FVector::BackwardVector);
	const FVector Bend[] = { Hook + FVector(-50, 0, 95), Hook + FVector(-62, 0, 95), Hook + FVector(-73, 0, 91), Hook + FVector(-79, 0, 82),
		Hook + FVector(-78, 0, 72), Hook + FVector(-71, 0, 65), Hook + FVector(-61, 0, 63), Hook + FVector(-53, 0, 67), Hook + FVector(-50, 0, 75) };
	AddTube(Iron, Bend, 4.2, 8);
	Iron.Add(PartShapes::Ball(4.2), FTransform(Hook + FVector(-50, 0, 71)));       // носок гака
	AddRod(Iron, Hook + FVector(-55, 0, 92), Hook + FVector(-51, 0, 78), 1.5, 6);   // защёлка
	AddRod(Iron, Hook + FVector(-62, 0, 0), Hook + FVector(-62, 0, 59), 3, 8);      // опора
	AddTurned(Iron, PartShapes::Disc(9, 2, 0.5, 0, 10), Hook + FVector(-62, 0, 0), Up);
	AddRod(Iron, Hook + FVector(4, 0, 100), Hook + FVector(20, 0, 122), 1.6, 6);    // рычаг отдачи
	Iron.Add(PartShapes::Ball(3), FTransform(Hook + FVector(20, 0, 119)));
	// Палубный фонарь: стойка у лееров левой раковины, на ней вилка и корпус прожектора — донце сзади, обод вокруг стекла.
	const FVector Post(SternLampPostAt, DeckZ);
	const FVector Beam = (SternLampAimAt - SternLampHead).GetSafeNormal();
	AddTurned(Iron, PartShapes::Disc(6.5, 2.5, 0.6, 0, 10), Post, Up);
	AddRod(Iron, Post, Post + FVector(0, 0, SternLampHead.Z - 12), 2.6, 8);
	AddBox(Iron, Post + FVector(0, 0, SternLampHead.Z - 10), FVector(7, 20, 4));
	FPartShape Drum;
	Drum.Sides = 14;
	Drum.Profile = { { 0, 0 }, { 5.5, 0 }, { 8, 3 }, { 8, 11 }, { 6.8, 11 }, { 6.8, 9.5 }, { 0, 9.5 } };
	AddTurned(Iron, Drum, SternLampHead - Beam * 10, Beam);
	AddAftPart(Iron, TEXT("SternGear"), LampGlass);
	// Стекло прожектора светится, пока огни горят (ShowLights).
	UProceduralMeshComponent* Glass = AddPart(this, RootComponent, SternLampHead - Beam * 0.6, PartShapes::Disc(6.6, 1.2, 0, 0.6, 14), LampGlass);
	Glass->SetRelativeRotation(FRotationMatrix::MakeFromZ(Beam).Rotator());
	Lamps.Add(Glass);
	LampColors.Add(DeckLampColor);

	// Крашеное: люк и грибок вентиляции.
	FPartMesh Paint;
	// Люк: комингс, крышка со скруглёнными углами, петли к рубке, с трёх других сторон — задрайки, посередине штурвал.
	const FVector Hatch(SternHatchAt, DeckZ);
	Paint.Add(PartShapes::Plate(FVector2D(80, 80), 24, 8, 0.5), FTransform(Hatch));
	Paint.Add(PartShapes::Plate(FVector2D(90, 90), 6, 12, 2), FTransform(Hatch + FVector(0, 0, 24)));
	for (const FVector2D Side : { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) })
	{
		const FVector Out(Side, 0);
		const FVector Along(-Side.Y, Side.X, 0);
		for (const double Shift : { -22.0, 22.0 })
		{
			const FVector At = Hatch + Out * 45 + Along * Shift;
			if (Side.X > 0)
			{
				Paint.Add(PartShapes::Plate(FVector2D(7, 9), 7, 1.5, 0.5), FTransform(At + FVector(0, 0, 24.5)));  // петля
				continue;
			}
			AddRod(Paint, At + FVector(0, 0, 32), At - Out * 3 + FVector(0, 0, 13), 1.3, 6);
			AddTurned(Paint, PartShapes::Disc(2.8, 2, 0.4, 0, 6), At + FVector(0, 0, 30), Up);  // барашек задрайки
		}
	}
	AddTurned(Paint, PartShapes::Disc(3.5, 6, 0.5, 0, 10), Hatch + FVector(0, 0, 30), Up);
	FPartShape Wheel = PartShapes::Ring(11.5, 13.5, 2.2, 0.6);
	Wheel.Sides = 16;
	AddTurned(Paint, Wheel, Hatch + FVector(0, 0, 35), Up);
	for (const double Spoke : { 0.0, 60.0, 120.0 })
	{
		const FVector Reach = FRotator(0, Spoke, 0).Vector() * 12.5;
		AddRod(Paint, Hatch - Reach + FVector(0, 0, 36), Hatch + Reach + FVector(0, 0, 36), 0.9, 5);
	}
	// Грибок вентиляции у правого борта: фланец, труба, шляпка.
	const FVector Vent(SternVentAt, DeckZ);
	AddTurned(Paint, PartShapes::Disc(13, 3, 0.6, 0, 12), Vent, Up);
	AddTurned(Paint, PartShapes::Disc(9, 62, 0, 0, 12), Vent, Up);
	FPartShape Cap;
	Cap.Sides = 16;
	Cap.Profile = { { 0, 0 }, { 20, 0 }, { 20, 3 }, { 15, 9 }, { 0, 12 } };
	AddTurned(Paint, Cap, Vent + FVector(0, 0, 62), Up);
	AddAftPart(Paint, TEXT("SternPaint"), LampGlass);

	// Швартов правого борта — один трос: бухта в два слоя на палубе, от неё по касательной на шпиль, шлаги вверх
	// по барабану, с барабана — на кнехт, там шлаги вокруг обеих тумб.
	FPartMesh Rope;
	const auto Spiral = [](double Inner, int32 Turns, double Z)
	{
		TArray<FVector> Lay;
		for (int32 Step = 0; Step <= Turns * CoilSteps; ++Step)
		{
			const double Angle = FMath::DegreesToRadians(CoilEndDegrees) + TWO_PI * Step / CoilSteps;
			const double Radius = Inner + 2.05 * HawserRadius * Step / CoilSteps;
			Lay.Add(FVector(HawserCoilAt.X + Radius * FMath::Cos(Angle), HawserCoilAt.Y + Radius * FMath::Sin(Angle), Z));
		}
		return Lay;
	};
	TArray<FVector> Lead = Spiral(CoilInnerCm, CoilTurns, DeckZ + HawserRadius);
	const double Wrap = CapstanWaistCm + HawserRadius;
	const FVector First = Capstan + FVector(0, Wrap, 34);
	Lead.Add(FMath::Lerp(FVector(Lead.Last()), First, 0.5) - FVector(0, 0, 3));   // трос чуть провис
	for (int32 Step = 0; Step <= CapstanWrapSteps; ++Step)
	{
		const double Angle = HALF_PI + TWO_PI * Step / CoilSteps;
		Lead.Add(Capstan + FVector(Wrap * FMath::Cos(Angle), Wrap * FMath::Sin(Angle), First.Z + 2.05 * HawserRadius * Step / CoilSteps));
	}
	const FVector Bitts(SternBittsAt, DeckZ);
	const double Loop = 11 + HawserRadius;   // тумба кнехта и трос на ней
	const FVector Near = Bitts - FVector(0, BittsPostCm, 0);
	const FVector Belay = Near + (Capstan - Near).GetSafeNormal2D() * Loop + FVector(0, 0, 23.2);   // на ближней тумбе, у верхнего шлага
	Lead.Add(FMath::Lerp(FVector(Lead.Last()), Belay, 0.5) - FVector(0, 0, 5));
	Lead.Add(Belay);
	AddTube(Rope, Lead, HawserRadius, 6);
	AddTube(Rope, Spiral(CoilInnerCm + 6, CoilTurns - 3, DeckZ + 2.7 * HawserRadius), HawserRadius, 6);
	for (const double Z : { 12.0, 17.6, 23.2 })
	{
		TArray<FVector> Turn;
		for (const double End : { 1.0, -1.0 })
		{
			// Вдоль тумб со стороны End и полукругом вокруг дальней тумбы.
			for (int32 Step = 0; Step <= 8; ++Step)
			{
				const double Angle = PI * Step / 8;
				Turn.Add(Bitts + FVector(End * Loop * FMath::Cos(Angle), End * (BittsPostCm + Loop * FMath::Sin(Angle)), Z));
			}
		}
		Turn.Add(FVector(Turn[0]));
		AddTube(Rope, Turn, HawserRadius, 6);
	}
	AddAftPart(Rope, nullptr, WetRope);

	// Покрышки-кранцы за леерами раковин: висят на цепях по обе стороны стойки.
	FPartMesh Rubber;
	FPartMesh Chains;
	for (const double Side : { -1.0, 1.0 })
	{
		const double Turn = FMath::DegreesToRadians(QuarterTyreDegrees);
		const FVector Out(-FMath::Sin(Turn), Side * FMath::Cos(Turn), 0);
		const FVector Along(-Out.Y, Out.X, 0);
		const FVector Rail(SternCorner().X + SternRoundCm * Out.X, Side * SternCorner().Y + SternRoundCm * Out.Y, 0);
		const FVector Tyre = Rail + Out * (TyreThickness + AftTopRailRadius + 2) + FVector(0, 0, QuarterTyreZ);
		AddTyre(Rubber, Tyre, Out);
		for (const double Leg : { -1.0, 1.0 })
		{
			AddChain(Chains, { Rail + Along * Leg * 15 + FVector(0, 0, RailZ(Rail)), Tyre + Along * Leg * 9 + FVector(0, 0, TyreRadius + TyreThickness - 1) });
		}
	}
	AddAftPart(Rubber, nullptr, WetRubber);
	AddAftPart(Chains, nullptr, WetChain);
}

void AShipExterior::AddModel(const TCHAR* Path, const FVector& At, const FRotator& Turn)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
	if (!Mesh)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Prop %s skipped: model was not found"), Path);
		return;
	}
	UStaticMeshComponent* Model = NewObject<UStaticMeshComponent>(this);
	Model->SetStaticMesh(Mesh);
	Model->SetupAttachment(RootComponent);
	Model->SetRelativeLocationAndRotation(At, Turn);
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Model->SetCastShadow(false);
	Model->RegisterComponent();
}

void AShipExterior::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Огни горят в темноте и в тумане, днём — нет; зажигаются и гаснут за LightsSwitchSeconds настоящего времени.
	// Свет судна погас или мигает (ABridgeRoom) — они с ним.
	const UShipState* Ship = GetWorld()->GetSubsystem<UShipState>();
	const float Daylight = GetWorld()->GetSubsystem<UCutsceneSystem>()->GetDaylight();
	const bool bDark = Daylight < DarkBelowDaylight || Ship->IsFog();
	LightsOn = FMath::FInterpConstantTo(LightsOn, bDark ? 1.f : 0.f, float(FApp::GetDeltaTime()), 1.f / LightsSwitchSeconds);
	// Свет и стёкла меняются только при перемене: каждый вызов заново передаёт их движку для отрисовки.
	const float Share = LightsOn * (Room ? Room->GetShipLight() : 1.f);
	if (Share != AppliedShare)
	{
		ShowLights(Share);
		AppliedShare = Share;
	}

	// На ходу нос зарывается в волну: брызги то у левой, то у правой скулы.
	const float Now = GetWorld()->GetTimeSeconds();
	if (Ship->IsUnderway())
	{
		const float Beat = Now / BowSpraySeconds;
		if (FMath::Frac(Beat) < BowSprayShare)
		{
			const float Side = int32(Beat) % 2 ? 1.f : -1.f;
			Particles->Emit(TEXT("spray"), FVector(BowSprayAt.X, Side * BowSprayAt.Y, BowSprayAt.Z), BowSprayRate, DeltaSeconds);
		}
	}

	// Ветер: ночью свежее, днём слабее, в тумане почти штиль, порывами; на ходу к нему добавляется встречный.
	UnderwayShare = FMath::FInterpConstantTo(UnderwayShare, Ship->IsUnderway() ? 1.f : 0.f, DeltaSeconds, 1.f / UnderwayRampSeconds);
	const float Gust = 1.f + WindGust * (0.65f * FMath::Sin(2.f * PI * Now / 7.3f) + 0.35f * FMath::Sin(2.f * PI * Now / 2.9f + 0.7f));
	const float Strength = FMath::Lerp(WindNight, WindDay, Daylight) * (Ship->IsFog() ? WindFog : 1.f) * Gust;
	ShowWind(AOcean::GetWindCm().GetSafeNormal2D() * Strength - FVector(WindUnderway * UnderwayShare, 0, 0), DeltaSeconds);
}

void AShipExterior::ShowWind(const FVector& Air, float DeltaSeconds)
{
	// Флаг полощется: волна от фала к краю, тем выше и чаще, чем сильнее ветер; слабый — обвисает. Фал выгибается по ветру.
	const float Wind = FMath::Min(float(Air.Size()), 1.5f);
	FlagPhase = FMath::Fmod(FlagPhase + DeltaSeconds * FlagWaveRadiansPerSecond * (0.4 + Wind), 1000 * TWO_PI);
	const double Droop = FMath::DegreesToRadians(FlagDroopDegrees * FMath::Clamp(1.f - Wind, 0.f, 1.f));
	const FVector Flat = Air.IsNearlyZero() ? FVector::BackwardVector : Air.GetSafeNormal2D();
	FPartMesh Cloth;
	BuildFlag(Cloth, Flat * FMath::Cos(Droop) - FVector::UpVector * FMath::Sin(Droop), FlagWaveCm * Wind, FlagPhase);
	Flag->UpdateMeshSection(0, Cloth.Vertices, Cloth.Normals, {}, {}, {});
	FPartMesh Line;
	AddTube(Line, SlackLine(HalyardFrom, HalyardTo, Air * HalyardPushCm, HalyardSagCm, 0.3, FlagPhase), 0.45, 4);
	Halyard->UpdateMeshSection(0, Line.Vertices, Line.Normals, {}, {}, {});
}

void AShipExterior::ShowLights(float Share)
{
	const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	DeckLight->SetIntensity(Look.DeckLampCandelas * Share);
	for (const TObjectPtr<USpotLightComponent>& Flood : Floods)
	{
		Flood->SetIntensity(Look.FloodCandelas * Share);
	}
	PortGlow->SetIntensity(Look.NavGlowCandelas * Share);
	StarboardGlow->SetIntensity(Look.NavGlowCandelas * Share);
	for (const TObjectPtr<UPointLightComponent>& Glow : SideGlows)
	{
		Glow->SetIntensity(Look.SideLampCandelas * Share);
	}
	SternLight->SetIntensity(Look.SternPostCandelas * Share);
	for (int32 Index = 0; Index < Lamps.Num(); ++Index)
	{
		SetBasicShapeColor(Lamps[Index], Share > 0.05f ? LampColors[Index] * Share : LampGlass.Color);
	}
}
