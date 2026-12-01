#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "MenuVoyage.generated.h"

// Камера главного меню смотрит в осях моря в одну сторону — на луну (чуть правее): судно идёт силуэтом на лунной
// дорожке. Туда же «верхом» повёрнуты подписи карты на воде. Градусы от оси пути.
inline float GetMenuViewYaw(const FSeaData& Sea)
{
	return Sea.MoonAzimuthDegrees - 2.f;
}

// Что происходит с судном в главном меню.
enum class EMenuPhase : uint8
{
	Sailing,   // идёт по курсу (или стоит, дрейфует, ходит по кругу — как велит этап)
	Dread,     // лампа садится и мигает: он близко
	Stopping,  // двигатель глохнет, свет гаснет
	Hush,      // темно и тихо, курс впереди стёрт
	Aboard,    // он на борту: взбирается, сидит, слушает, уходит
	After,     // он ушёл в воду: тишина
	Starting,  // свет загорается, двигатель заводится, курс рисуется снова
};

// Вещь в море у курса.
struct FMenuProp
{
	int32 Cell = 0;                       // отрезок пути: по нему вид узнаёт вещь от кадра к кадру
	FString Kind;                         // имя вещи (USeaProp); MenuPropIds::Creature — само существо
	FVector2D Sea = FVector2D::ZeroVector;  // где стоит, оси моря (см): X — вдоль пути, Y — вправо от него
	float Yaw = 0;                        // как повёрнута, градусы в осях моря
	bool bCreature = false;               // за этим буем прячется существо
};

namespace MenuPropIds
{
	inline const FString Creature = TEXT("creature");  // существо стоит на воде (середина круга после «Бесконечности»)
	inline const FString Buoy = TEXT("buoy");
	inline const FString Trawler = TEXT("trawler");
	inline const FString Lantern = TEXT("lantern");
}

// Монстр на борту: где узел его фигуры (оси кабины, см), куда он повёрнут и насколько слушает игрока.
struct FMenuFigure
{
	bool bShown = false;
	FVector Place = FVector::ZeroVector;
	float Yaw = 0;        // куда смотрит, пока не слышит игрока: градусы в осях кабины
	float Attention = 0;  // 0 — ищет звук головой, 1 — слушает мышь игрока: голова рывком к нему
	float Turn = 0;       // 0 — сидит лицом к рубке, 1 — встал и развернулся к игроку всем телом
	float Lean = 0;       // сутулится (сидя): от 0 до 1
};

// Главное меню — вид на буксир снаружи: он идёт по курсу, нарисованному на воде, мимо буёв, свай и обломков; иногда
// из воды на борт взбирается монстр, стоит у борта и садится на палубу — тогда судно встаёт и гасит свет, как гасит
// его игрок ночью, а когда он уходит, заводится и идёт дальше. Пока он на борту, он слышит мышь: поведёшь курсор или
// щёлкнешь — повернёт голову к игроку, а слыша долго — встанет лицом к нему и просидит дольше; замрёшь — уйдёт. Чем дальше рейс, тем хуже погода, больше обломков и чаще он приходит;
// после концовки меню другое (этапы — menu.json).
//
// Подсистема мира, как системы игры: знает только данные, логика идёт через Advance — тест прогоняет её без мира.
// Это не состояние игры: в UShipState она ничего не пишет. Море (AOcean), свет (ABridgeRoom), звук (ACabinSound)
// и сцена меню с камерой (AMenuStage) только показывают то, что здесь посчитано.
//
// Судно стоит в начале координат мира, как в игре, а «плывёт» мир: у моря есть курс и путь судна по двум осям.
// Оси моря: X — вдоль пути, Y — вправо от него; курс — отклонение от оси X двумя синусоидами (GetCourseSide).
UCLASS()
class UMenuVoyage : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// ViewYaw — куда смотрит камера меню, градусы в осях моря (GetMenuViewYaw): от него считается, как судно встаёт
	// на время прихода монстра.
	void Setup(const FMenuData& InMenu, float InViewYaw = 0);

	// Меню открыто: судно в пути на этапе Stage. Seed — какие вещи встретятся (от запуска к запуску разные).
	void Show(int32 Stage, int32 Seed);
	void Hide();
	void ForceCreature() { bForceCreature = true; }  // кадры проверки: существо — за каждым буем
	bool IsShown() const { return bShown; }
	// Вид на судно закрыт чёрным экраном (калибровка яркости, совет): рейс стоит. Иначе первый приход монстра шёл бы,
	// пока его не видно, и меню открывалось бы посреди него, без общего плана с картой.
	void SetCovered(bool bNow) { bCovered = bNow; }

	// Ввод: мышь и щелчки слышит тот, кто сидит на борту. Speed — скорость курсора в ширинах кадра в секунду.
	void HearMouse(float Speed);
	void HearClick();

	// Один шаг времени. В игре его делает Tick, в тесте — сам тест.
	void Advance(float DeltaSeconds);

	// Какой этап у меню с таким прогрессом: после концовки без нового рейса — её этап, иначе — этап рейса по вахте.
	static int32 ChooseStage(const FMenuData& Menu, bool bVoyage, int32 WatchIndex, const FString& LastEnding);
	// Курс: отклонение пути от оси X на расстоянии Along от начала, см, и его наклон (тангенс курса судна).
	static float GetCourseSide(const FMenuData& Menu, float Along);
	static float GetCourseSlope(const FMenuData& Menu, float Along);

	// Чтение
	const FMenuStageData& GetStage() const { return Menu.Stages[Stage]; }
	EMenuPhase GetPhase() const { return Phase; }
	float GetSeconds() const { return Time; }                    // сколько меню открыто
	FVector2D GetShipSea() const { return ShipSea; }             // где судно, оси моря
	float GetHeading() const { return Heading; }                 // куда смотрит нос, градусы в осях моря
	float GetUnderway() const { return Underway; }               // ход: 0 — стоит, 1 — полный
	bool IsCourseShown() const;                                  // курс нарисован на воде
	bool IsChartShown() const { return GetStage().Ship != MenuShipIds::Moored; }  // у причала карта сложена: вода без неё
	bool IsLoop() const { return GetStage().Ship == MenuShipIds::Loop; }
	FVector2D GetLoopCenter() const { return FVector2D(0, Menu.LoopRadiusCm); }
	float GetCourseAhead() const { return CourseAhead; }         // на столько сантиметров вперёд нарисован курс
	float GetLamp() const;                                       // свет судна: 1 — горит, 0 — погашен
	float GetSag() const { return Sag; }                         // лампа села: от 0 до 1
	bool IsFlickering() const { return Phase == EMenuPhase::Dread || Phase == EMenuPhase::Stopping; }
	bool IsEngineOn() const;
	bool IsMusicOn() const { return Phase == EMenuPhase::Sailing; }
	float GetDread() const { return Dread; }                     // камера вглядывается: от 0 до 1
	float GetSwing() const { return Swing; }                     // судно без хода развернуло бортом к луне: от 0 до 1
	const TArray<FMenuProp>& GetProps() const { return Props; }
	FMenuFigure GetFigure() const;
	int32 GetSplashCount() const { return Splashes; }            // он вышел из воды или ушёл в неё: выросло — всплеск
	int32 GetStartCount() const { return Starts; }               // двигатель завёлся: выросло — стартер
	bool IsFigureWet() const;                                    // он только что из воды: с него капает

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override { Advance(DeltaTime); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UMenuVoyage, STATGROUP_Tickables); }

private:
	void StartPhase(EMenuPhase NewPhase);
	void MoveShip(float DeltaSeconds);
	void FillSea();                       // вещи впереди появляются, позади — убираются
	bool IsStarboardClear() const;        // у правого борта нет вещей: ближнему плану монстра ничто не помешает
	bool MakeProp(int32 Cell, FMenuProp& OutProp) const;
	float Chance(int32 Cell, int32 Salt) const;  // случайное число от 0 до 1 для отрезка пути: одно и то же при том же Seed

	FMenuData Menu;
	int32 Stage = 0;
	int32 Seed = 0;
	bool bShown = false;
	bool bCovered = false;
	bool bForceCreature = false;

	float Time = 0;
	EMenuPhase Phase = EMenuPhase::Sailing;
	float PhaseTime = 0;
	float NextBoardIn = 0;      // секунд хода до следующего прихода; меньше нуля — не придёт
	float Along = 0;            // путь судна вдоль оси X моря; на круге — пройденная дуга
	FVector2D ShipSea = FVector2D::ZeroVector;
	float Heading = 0;
	float Underway = 0;
	float CourseAhead = 0;
	float Sag = 0;
	float Dread = 0;
	float Swing = 0;       // судно без хода развернуло бортом к луне: от 0 до 1
	float ViewYaw = 0;     // куда смотрит камера меню, градусы в осях моря
	TArray<FMenuProp> Props;
	int32 FilledFrom = 0;       // отрезки пути, для которых вещи уже решены: от этого...
	int32 FilledTo = -1;        // ...до этого

	// Он на борту
	bool bLeaving = false;
	float LeaveTime = 0;        // секунд с начала ухода
	float SitTime = 0;          // сколько сидит
	float QuietTime = 0;        // сколько секунд подряд тихо
	float LoudTime = 0;         // сколько секунд подряд слышно игрока
	float MouseLoud = 0;        // мышь: от 0 до 1
	float ClickLeft = 0;        // секунд, пока он слушает последний щелчок
	float Attention = 0;
	float Turn = 0;
	int32 Splashes = 0;
	int32 Starts = 0;
	bool bWasInWater = true;
	bool bEngineWas = false;
};
