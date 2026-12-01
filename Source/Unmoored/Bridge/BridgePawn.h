#pragma once

#include "CoreMinimal.h"
#include "Bridge/Station.h"
#include "Data/GameData.h"
#include "GameFramework/Pawn.h"
#include "BridgePawn.generated.h"

class ACabinSound;
class AMonsterFigure;
class AWhaleChase;
class UApproachSpot;
class UCameraComponent;
class UMaterialInstanceDynamic;

// Игрок в кабине: камера от первого лица стоит в центре и поворачивается на месте.
// Влево и вправо — на полный круг, вверх и вниз — немного. С места пешка не сходит; к двери, выключателю
// и щиткам под столами камера сама подходит по щелчку (Approach) и сама возвращается (Return).
UCLASS()
class ABridgePawn : public APawn
{
	GENERATED_BODY()

public:
	ABridgePawn();

	// Подход камеры к предмету: камера плавно переезжает к точке обзора Spot и смотрит на предмет, поворот у края кадра
	// стоит. Путь проверяется: если на нём стол или стена, камера встаёт перед ними. Return — плавно назад в центр,
	// к прежнему взгляду. Пока идёт сцена между вахтами, камера в центре.
	void Approach(UApproachSpot* Spot);
	void Return();
	UApproachSpot* GetApproach() const { return Spot; }  // к чему подошла (или подходит) камера; nullptr — она в центре

	// Повернуть взгляд за кадр. Push.X — от -1 (влево) до 1 (вправо), Push.Y — от -1 (вниз) до 1 (вверх);
	// 1 — полная скорость из balance.json (TurnDegreesPerSecond и TiltDegreesPerSecond).
	void Look(FVector2D Push, float DeltaSeconds);

	// Встать лицом к посту сразу: начало игры и ключи запуска.
	void FaceStation(EStation NewStation);

	// Обучение (задача 39): монстр, уходя, закинул руку на поручень — герой сам оглядывается туда, где он был, и возвращает
	// взгляд. Пока оглядывается, поворот у края кадра и подход к предметам стоят (контроллер игрока).
	bool IsLookingBack() const { return LookBackTime >= 0; }
	// Доля пути взгляда к цели через Time секунд: плавно туда за TurnSeconds, HoldSeconds там, плавно обратно; потом 0.
	static float GetLookBackShare(float Time, float TurnSeconds, float HoldSeconds);

	// Рука монстра (задача 48): пока он идёт с рукой и тянет её, глаза сами тянутся к нему, но взгляд — у игрока: повернул
	// сам (край кадра, клавиши) — до конца прихода не тянет, и шумное можно выключить. Не поворачивал — приход кончился,
	// взгляд плавно возвращается туда, где был. Step — шаг за DeltaSeconds; true — взгляд сейчас ведёт рука, а не игрок.
	struct FHandGaze
	{
		bool bPulled = false;  // в этот приход взгляд к нему тянуло (или он ещё возвращается)
		bool bTaken = false;   // игрок повернул сам
		float FromYaw = 0;
		float FromPitch = 0;
		bool Step(bool bHand, float MonsterYaw, float DeltaSeconds, float& Yaw, float& Pitch);
	};

	EStation GetStation() const;  // пост, к которому игрок сейчас ближе всего повёрнут
	float GetYaw() const;  // куда смотрит камера; пока она подходит к предмету — туда, куда она повёрнута на самом деле
	float GetPitch() const { return Pitch; }
	FVector GetEyeCenter() const;  // где глаза, когда камера в центре кабины (мир): к ним тянется рука монстра

	virtual void Tick(float DeltaSeconds) override;

	// Вид снаружи (главное меню): камера стоит не в рубке, а там, где сказано (мир), с этим углом обзора; кадр темнее
	// на ExposureDrop ступеней. Пока он включён, взгляд, подход к предметам и живая камера стоят. Ставит его сцена меню
	// (AMenuStage) каждый кадр; EndOutsideView возвращает камеру в центр рубки.
	void SetOutsideView(const FTransform& View, float FovDegrees, float ExposureDrop);
	void EndOutsideView();
	bool IsOutside() const { return bOutside; }

	// Меню паузы (APauseDevice). Мир стоит, и пешка с ним: пока прибор паузы поднят, кадр правит он и зовёт это каждый
	// кадр. Up — насколько прибор поднят (0..1): на эту долю убраны дрожь страха и линза удушья (ЖК должен читаться),
	// а в мутном кадре (пробуждение) резкость переходит на прибор — FocusCm от глаз. Серость расходится от прибора
	// волной по замершему миру (материал M_PauseGrey): Center — где прибор в кадре (UV), Radius — докуда она дошла
	// (в высотах кадра), Amount — её сила. Veil — чем закрыт мир вместо затемнения камеры и век сцены (цвет, в альфе —
	// доля): затемнение камеры закрыло бы и прибор. Всё по нулям — пауза снята, кадр снова ведёт Tick.
	void ShowPause(float Up, const FVector2D& Center, float Radius, float Amount, const FLinearColor& Veil, float FocusCm);

	// Фильтр PSX из настроек — сразу: его зовёт и Tick, и контроллер игрока под паузой, когда Tick стоит.
	void ApplySettings();

	// На сколько ступеней кадр сейчас светлее или темнее (день, ночь, туман): прибор паузы светит себе с поправкой
	// на это и выглядит одинаково в любую вахту.
	float GetExposureBias() const;

	// Цвета обводки приборов (материал M_Highlight) по числам трафарета EHighlight: Press, Locked, Guide. Все чёрные — обводки нет.
	void SetHighlightColors(const FLinearColor& Press, const FLinearColor& Locked, const FLinearColor& Guide);

	// Цвет кадра сейчас: фаза вахты, рассвет финала и палата. По нему же светят окна (ASeaView).
	const FGradeData& GetGrade() const { return Grade; }

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	float Yaw = 0;    // куда повёрнут игрок, в градусах, как у GetStationYaw
	float Pitch = 0;  // наклон взгляда, в градусах: меньше нуля — вниз
	float AppliedZoom = 1;  // угол обзора, который поставила сцена (доля обычного): камера меняется только по перемене

	bool bOutside = false;      // вид снаружи: камеру ставит сцена главного меню
	FTransform OutsideView;
	float OutsideExposure = 0;  // на столько ступеней кадр темнее, пока вид снаружи
	int32 PsxBlendable = INDEX_NONE;  // проход PSX: его вес — настройка «Фильтр PSX»

	// Обводка приборов: постобработка M_Highlight, вес 0 — проход не считается.
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HighlightPaint;
	int32 HighlightBlendable = INDEX_NONE;

	// Удары кракена в погоне (только чтение): выросло число — толчок камеры.
	UPROPERTY()
	TObjectPtr<AWhaleChase> Chase;
	int32 StrikesSeen = 0;
	float JoltStart = -1;      // время мира, когда толчок начался; меньше нуля — толчка не было
	float BreathShare = 1;     // насколько игрок дышит: задержал дыхание — 0, камера замирает
	FVector2D HeadShown = FVector2D::ZeroVector;  // голова отклонилась от руки монстра, см: X — вправо, Y — вверх

	// Страх и нехватка воздуха в кадре: материалы набора с Fab (Hallucination и Distortion), вес 0 — проход не считается.
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> FearPaint;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StiflePaint;
	int32 FearBlendable = INDEX_NONE;
	int32 StifleBlendable = INDEX_NONE;
	void PaintScare(float Calm);  // страх и удушье — в кадр; Calm — на какую долю их убрала пауза

	// Серость меню паузы (M_PauseGrey): пока паузы нет, вес прохода — ноль.
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> PausePaint;
	int32 PauseBlendable = INDEX_NONE;
	float PauseWarmSeconds = 1.5f;  // столько с начала игры проход серости считается вхолостую (см. BeginPlay)
	float Fear = 0;            // страх сейчас, от 0 до 1: плавно догоняет FearTarget (Bridge/PhaseLight)
	float Stifle = 0;          // нехватка воздуха сейчас, от 0 до 1: плавно догоняет потраченный запас, пока игрок не дышит
	float ForcedFear = -1;     // ключи запуска -Fear и -NoAir: кадр с этим страхом и с этой нехваткой воздуха; меньше нуля — ключа нет
	float ForcedStifle = -1;
	TWeakObjectPtr<ACabinSound> CabinSound;  // своё сердце: кадр бьётся в такт его ударам (GetHeartPulse)
	TWeakObjectPtr<AMonsterFigure> NightFigure;  // он здесь — кадр темнее; закинул руку на поручень — сброс и (обучение) взгляд к нему
	float Dim = 0;             // кадр затемнён, пока он здесь: от 0 до 1 (DimExposure, DimVignette)
	int32 LetGosSeen = 0;
	float LookBackTime = -1;   // секунд с начала оглядывания; меньше нуля — не оглядывается
	float LookBackTurnSeconds = 0;
	float LookBackFromYaw = 0;
	float LookBackFromPitch = 0;
	float LookBackToYaw = 0;
	void LookBack(bool bFree);  // bFree — взгляд никто не ведёт: ни сцена, ни рука монстра
	FHandGaze HandGaze;

	float FogShare = 0;        // туман и погоня в цвете кадра: плавно догоняют вахту
	float ChaseShare = 0;
	FGradeData Grade;          // цвет кадра: вахта, поверх неё рассвет и палата
	bool bGradeStarted = false;
	bool bPushed = false;      // глаза ставила сцена (и могла подать их вперёд по взгляду): отпустит взгляд — камера встанет в центр

	// Подход камеры: откуда она едет (в осях пешки), куда (точка обзора в мире) и сколько пути пройдено, от 0 до 1.
	UPROPERTY()
	TObjectPtr<UApproachSpot> Spot;
	FTransform MoveFrom;
	FVector SpotEye = FVector::ZeroVector;
	FQuat SpotView = FQuat::Identity;
	float MoveShare = 1;

	void ApplyView();
	void MoveToSpot();                    // камера едет к точке подхода или обратно в центр
	void StartMove();                     // запомнить, откуда камера поедет
	void SnapHome();                      // сразу в центр: сцена или ключ запуска ставят взгляд сами
	FTransform GetHomeView() const;       // камера в центре: высота глаз и наклон взгляда, в осях пешки
	void MoveCamera(float DeltaSeconds);  // дыхание, качка и толчок — добавкой поверх взгляда
	void GradeFrame();                    // цвет кадра по фазе игры (look.json, Grade...)
	void ScareFrame();                    // страх и нехватка воздуха в кадре (look.json, Fear... и BreathDistortion)
};
