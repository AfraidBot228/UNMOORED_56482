#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "GameFramework/PlayerController.h"
#include "UI/Guide.h"
#include "UI/MenuFlow.h"
#include "UI/Tutor.h"
#include "UnmooredPlayerController.generated.h"

class ABridgeRoom;
class ACabinSound;
class APanelInstrument;
class APauseDevice;
class SGuideArrow;
class SMainMenu;
class SWidget;
class UApproachSpot;
enum class EMenuSound : uint8;

// Толчки и качка кадра в сценах (UCutsceneSystem::GetShake, GetSway) — поверх взгляда пешки, как модификатор камеры:
// пешка о них не знает. Толчок — быстрая дрожь, которую сцена гасит к концу шага; качка — медленный крен и кивок.
UCLASS()
class UCabinShake : public UCameraModifier
{
	GENERATED_BODY()

public:
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
	float Time = 0;
};

// Контроллер игрока: игра проходится только мышью, поэтому курсор виден всегда.
// Левая кнопка мыши превращается в три события прибора под курсором: нажал, тянет, отпустил.
// Курсор у края кадра поворачивает взгляд: по кругу на 360 градусов и немного вверх-вниз; клавиши A, D, W, S и стрелки дублируют.
// Экраны поверх кабины тоже показывает он: провал вахты — экран смерти (ночь) или сна (день) с кнопкой «Заново»
// (SFailScreen), после последней вахты — концовку. Итог выполненной вахты — не экран, а текст большого монитора поста
// «Эфир» (ATaskMonitor); дальше — клавиша на мониторе (ContinueWatch).
// Меню ведёт автомат FMenuFlow: главное — название, кнопки и окна поверх вида на судно снаружи (SMainMenu, сцена —
// UMenuVoyage и AMenuStage), меню паузы — прибор с ЖК перед камерой (APauseDevice). Решения автомата приходят сюда:
// начать рейс или продолжить сохранённый (меню уходит в затемнение, из него выходит игра — без экрана загрузки),
// выйти, сменить настройки, язык, обучение. Рейс для «Продолжить» записывается в начале каждой вахты.
// Отклик тоже его: прибор под курсором обведён и курсор над ним — рука; щелчок по прибору, который сейчас не ответит, —
// красная вспышка обводки; прибор следующего шага пульсирует, а пост вне кадра показывает стрелка у края (UI/Guide).
// Подход камеры: щелчок по двери, иллюминатору, выключателю света, щитку под столом, монитору, записке или ящику
// «Инвентаря» (UApproachSpot) подводит к нему камеру; пока она там, щелчки — обычные, а назад ведёт полоса выхода внизу
// кадра (SExitStrip; клавиши S и «вниз» дублируют). У ящика щелчок по вещи подносит её к глазам, мышь её вертит.
// Esc — меню паузы: мир замирает сразу (единственная клавиша без двойника на мыши); в окнах меню Esc — «назад».
UCLASS()
class AUnmooredPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AUnmooredPlayerController();

	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void Tick(float DeltaSeconds) override;  // идёт и под паузой: меню

	// Главная кнопка экрана: «Заново» после провала, «В меню» на концовке; итог на мониторе — «Дальше».
	void PressScreenButton();

	// Вахта выполнена, её итог на большом мониторе ждёт клавишу «Дальше» (AMonitorButton).
	bool IsSummaryWaiting() const { return bSummaryWaiting; }
	void ContinueWatch();  // клавиша «Дальше»: сцена после вахты, потом следующая вахта или финал

	// Выбор в финале: цель (AChoiceTarget) сообщает, какую концовку показать.
	void ChooseEnding(const FString& EndingId);
	bool IsSummaryShown() const { return Screen == EScreen::Summary || bSummaryWaiting; }

	// Сколько настоящих секунд игрок ничего не делает: не нажимал приборы, кнопки экрана и не поворачивал взгляд.
	double GetIdleSeconds() const;

	// Строка обучения на экране («ЭФИР: включи приёмник…»): её же пишет большой монитор вместо подсказки. Пусто — урока нет.
	const FString& GetTutorText() const { return TutorText; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Прибор, на котором зажата левая кнопка. Он получает движение мыши, даже если курсор с него ушёл.
	UPROPERTY()
	TObjectPtr<APanelInstrument> Grabbed;

	FVector2D LastCursor = FVector2D::ZeroVector;
	FVector2D PreviousCursor = FVector2D::ZeroVector;  // курсор в прошлом кадре: сдвинулся — монстр узнаёт, где он
	double LastActionTime = 0;  // настоящее время мира, когда игрок что-то сделал

	// Звук кабины: нажатая кнопка или тумблер щёлкает.
	UPROPERTY()
	TObjectPtr<ACabinSound> Sound;

	enum class EScreen : uint8 { None, Menu, Summary, Ending, Pause };

	// Меню: главное и паузы — один автомат; что он решил и что изменилось в настройках, приходит сюда.
	FMenuFlow Flow;
	TSharedPtr<SMainMenu> MenuWidget;  // главное меню, его окна и калибровка яркости (она открывается и поверх паузы)
	TSharedPtr<SWidget> AdviceWidget;  // совет перед меню: наушники и темнота

	UPROPERTY()
	TObjectPtr<APauseDevice> Device;   // прибор меню паузы

	EMenuScreen ShownMenuScreen = EMenuScreen::Closed;  // какой экран автомата показан: по перемене — переходы
	EMenuCommand Leaving = EMenuCommand::None;          // меню уходит в затемнение: когда кадр почернеет — эта команда
	double LeavingAt = 0;
	void ShowMenu(bool bFirst);     // главное меню; bFirst — открылось само (запуск, концовка, выход из рейса), а не после смены языка
	void ShowFlow();                // виджеты меню — по автомату
	void ReadSaved();               // автомат меню — по сохранению: настройки, язык, обучение, рейс
	void OnMenuCommand(EMenuCommand Command);
	void OnMenuChanged();           // настройки, язык или обучение изменились: записать и включить
	void OnMenuSound(EMenuSound Which);
	void StartFromMenu(EMenuCommand Command);  // кадр ушёл в чёрное: меню убрано, начинается игра
	void ContinueVoyage();          // сохранённый рейс — в состояние и системы; его вахта начинается с начала
	void SaveVoyage(int32 WatchIndex);         // рейс на начало этой вахты — в сохранение
	// Язык сменили посреди вахты: он включается на границе вахт — карта открывается заново и продолжает рейс с вахты
	// WatchIndex. bSaveNow — записать рейс на её начало сейчас (иначе он уже записан). false — язык не менялся.
	bool ReopenInNewLanguage(int32 WatchIndex, bool bSaveNow);
	int32 SavedWatchStarts = 0;     // рейс записан на начало вахты с этим номером начала (UShipState::GetWatchStarts)
	FVector2D MenuCursor = FVector2D::ZeroVector;  // курсор в прошлом кадре главного меню: его скорость слышит монстр на борту

	void TogglePause();             // Esc: в игре — меню паузы, в окнах меню — «назад»
	void OpenPause();               // мир замер, прибор паузы поднимается
	void OnPauseClosed();           // прибор опустился: мир оживает
	void HideOverlays(bool bHide);  // надписи поверх кадра под паузой спрятаны: прибор — в самом кадре, под ними
	TArray<EVisibility> OverlaySeen;                     // какими они были до паузы
	float PausedFade = 0;                                // затемнение камеры до паузы: под паузой его несёт завеса в кадре
	FLinearColor PausedFadeColor = FLinearColor::Black;
	double PauseKeyAt = -1;                              // ключ -PauseAt: когда открыть паузу самому
	bool bMenuPressed = false;                           // ключ -MenuPress: кнопка главного меню уже нажата
	void ShowSummary();
	void ShowFail(bool bDark = false);  // вахта провалена: смерть или сон, «Заново» начинает её снова; bDark — кадр уже чёрный
	void ShowEnding(const FString& EndingId);
	void PlaySceneAfter();  // сцены после выполненной вахты (UGameData::GetScenesBetween); нет сцен — сразу дальше
	void PlayBetweenScene();  // следующая из BetweenScenes; кончились — следующая вахта
	TArray<FString> BetweenScenes;  // сцены между вахтами, которые ещё впереди: сумерки, сцена вахты, рассвет
	bool bBetweenQueued = false;    // «Дальше» нажата, а событие конца вахты ещё идёт: сцены начнутся после него
	void HideScreen();
	void QuitGame();
	void OnSceneFinished();  // сцена между вахтами кончилась: следующая вахта

	// Пробуждение — открывающая сцена (Opening в cutscenes.json) после «Новая игра»; первая вахта — когда она
	// кончится. При повторной игре с выключенным обучением её пропускает щелчок (подпись в углу кадра).
	void PlayOpening();
	bool CanSkipOpening() const;
	void SkipOpening();
	bool bOpening = false;        // идёт пробуждение
	double OpeningStartedAt = 0;  // настоящее время его начала: второй щелчок по «Новая игра» сцену не пропускает
	TSharedPtr<class SEyelids> Lids;  // веки сцены и подпись пропуска

	// Субтитр внизу кадра: реплики сцен.
	TSharedPtr<class SSubtitle> Subtitle;
	FString ShownLine;

	// Слова выбора в финале у его целей: «Остаться» у руки существа, «Уйти» у двери.
	TSharedPtr<class SChoiceWords> Choice;

	// Знаки замирания над низом кадра и круги от курсора, пока монстр рядом.
	TSharedPtr<class SStillSigns> Still;
	TSharedPtr<class SSkillCheck> Ring;  // кольцо скилл-чека у двери
	bool bClicked = false;  // в этом кадре щёлкнули по прибору: от курсора пойдёт широкий круг

	// Подпись под курсором: прибор или вещь в ящике «Инвентаря».
	TSharedPtr<class STipLabel> Tips;

	UPROPERTY()
	TObjectPtr<class AInventoryBox> Inventory;

	// Титр начала вахты в углу кадра: показывается, когда началась вахта (и та же заново).
	TSharedPtr<class SWatchCard> Card;
	int32 ShownWatchStarts = 0;
	float ShownFade = 0;  // насколько кадр залит белым сценой

	// Экран поверх кабины (провал вахты или концовка), пока он на экране.
	TSharedPtr<SWidget> ScreenWidget;
	EScreen Screen = EScreen::None;
	bool bSummaryWaiting = false;
	bool bTimeUpScene = false;  // идёт сцена «ночь кончилась временем»: по её концу — экран гибели

	// Обучение (UI/Tutor): шаг урока — строкой над кадром (STutorLine), его прибор — подсказкой. Сделанный шаг
	// запоминается, отмечается галочкой и тихим звуком; застрял — строка повторяется. Выключено в меню — молчит.
	void ShowTutor();
	FTutorMoment MakeTutorMoment() const;
	int32 FindFreeCourse() const;   // первая точка, курс которой можно выбрать; -1 — ни одной
	bool IsInstallPending() const;  // есть поднятая, но не установленная деталь
	TSharedPtr<class STutorLine> TutorLine;
	TSet<ETutorStep> Learned;                         // шаги, которые игрок сделал или дочитал за эту игру
	ETutorStep TutorShown = ETutorStep::None;         // шаг на экране
	ETutorStep TutorLineShown = ETutorStep::None;     // чья строка на экране: шаг или Power / Broken вместо него
	bool bTutorVisible = false;                       // строка видна: шаг ведёт подсказку
	float TutorShownSeconds = 0;                      // сколько настоящих секунд шаг виден: пояснение дочитывается
	double TutorDoneUntil = -1000;                    // до этого времени держится отметка сделанного шага
	double TutorRepeatedAt = 0;                       // строка печаталась (или повторялась) в это время
	FString TutorText;

	// Отклик: обводка прибора под курсором и прибора подсказки, форма курсора, стрелка к посту, вспышка ошибки.
	void ShowFeedback();

	// Дверь открыта (задача 34): сцены узнают отсюда, в кадре ли проём двери и стоит ли игрок там, откуда её не видно.
	// Заметили её — это сразу в рейсе (bDoorSeen): ни «Продолжить», ни повтор ночи её больше не покажут.
	void TellDoorView();
	bool bDoorSeenSaved = false;

	// Обучение: край кадра светится со стороны угрозы, которую слышно, но не видно (монстр, удар, всплеск).
	void ShowThreat(float DeltaTime);
	TSharedPtr<class SEdgeGlow> Glow;
	float GlowShare = 0;   // насколько горит: проявляется и гаснет плавно
	int32 GlowSide = 0;    // у какого края: гаснет там же, где горело
	APanelInstrument* FindGuideInstrument(const FGuide& Guide) const;

	UPROPERTY()
	TObjectPtr<APanelInstrument> HoverShown;  // обведён как прибор под курсором

	UPROPERTY()
	TObjectPtr<APanelInstrument> GuideShown;  // обведён как подсказка

	FGuide ShownGuide;

	// Финал: пока открыт выбор, обе цели пульсируют подсказкой (тело существа обводит фигура сцены).
	UPROPERTY()
	TArray<TObjectPtr<APanelInstrument>> ChoiceShown;
	TSharedPtr<SGuideArrow> Arrow;

	// Точки подхода: у кабины и у актора под курсором. Предмет под курсором, к которому можно подойти, обведён.
	UPROPERTY()
	TObjectPtr<ABridgeRoom> Room;

	UPROPERTY()
	TObjectPtr<UApproachSpot> SpotShown;

	UApproachSpot* FindSpot(const FHitResult& Hit) const;
	void ShowSpot(UApproachSpot* Spot);

	// Полоса выхода внизу кадра, пока камера у предмета. Шаг назад: вещь из ящика — на место, иначе камера — в центр.
	TSharedPtr<class SExitStrip> Exit;
	bool IsOverExit() const;
	bool IsFaceHeld() const;  // монстр идёт с рукой или тянет её к лицу (камера в центре), или герой оглядывается на ушедшего: к предметам не подойти
	void StepBack();
	bool bTurning = false;  // вещь из ящика вертят мышью
	bool bLookHold = false; // после шага назад взгляд стоит, пока курсор не ушёл с края кадра и клавиши отпущены
	double ErrorTime = -1000;  // настоящее время щелчка по прибору, который не ответил
	FVector2D LookPush = FVector2D::ZeroVector;  // скорость поворота взгляда сейчас: догоняет нажим за LookEaseSeconds
};
