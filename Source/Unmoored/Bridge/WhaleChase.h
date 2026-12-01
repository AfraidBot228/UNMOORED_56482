#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "GameFramework/Actor.h"
#include "Watch/WatchDirector.h"
#include "WhaleChase.generated.h"

class UCutsceneSystem;
class UKrakenBody;
class UTentacleBody;
class UShipState;
class UStageParticles;
class UWatchDirector;

// Поза щупальца кракена: высота основания, куда смотрит и насколько наклонён узел (плюс — к рубке), изгиб, крюк у конца
// и покой (1 — волна не бежит: щупальце прижато).
struct FTentaclePose
{
	float Base = 0;
	float Yaw = 0;
	float Lean = 0;
	float Curl = 0;
	float Hook = 0;
	float Calm = 0;
};

// Кракен, который идёт следом в последнюю ночь (в коде — «кит», Whale*: так погоня названа в данных и системах).
// Игрок заперт в рубке и видит его только из окон: за кормой справа в мгле — тело кракена, чем меньше расстояние
// (UWatchDirector::GetWhaleGap), тем он ближе; у бортов из воды поднимаются и извиваются щупальца.
// Удары — по расписанию вахты (UWatchDirector::GetNextStrikeIn): поломка (Breaks) — щупальце у левого борта бьёт по
// корпусу (брызги, с потолка кабины — пыль и капли); хватка (Grips) — щупальце у бака прижимает бак
// к воде: сжатие давит, ослабление приподнимает конец, рывок двигателя сдвигает хватку, вырвалось — сползает за борт.
// Удар читается заранее: это щупальце поднимается из воды выше всех, выпрямляется и отклоняется назад — замах, и удар
// приходится ровно на время по расписанию. Чем ближе кракен, тем выше щупальца у бортов и тем чаще они хлещут.
// Ниоткуда они не появляются: в начале погони тело и щупальца поднимаются из глубины, после удара щупальце сползает
// в воду и снова поднимается. Тело медленно водит головой, щупальца иногда резко хлещут, не доставая до рубки.
// Ночь пройдена — кракен отстаёт, щупальца отпускают судно и сползают в воду, а в сцене после ночи (рассвет финала)
// тело уходит в глубину оттуда, где было. Только показывает, ничего не пишет.
UCLASS()
class AWhaleChase : public AActor
{
	GENERATED_BODY()

public:
	AWhaleChase();

	virtual void Tick(float DeltaSeconds) override;

	// Удары для звука и отклика (только чтение): сколько их было с начала игры. Удар случился — число выросло.
	int32 GetStrikeCount() const { return StrikeCount; }
	// Откуда его слышно: тело — зов; последний удар — у стены рубки, куда пришлось щупальце.
	FVector GetBodyPoint() const;
	FVector GetStrikePoint() const;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UCutsceneSystem> Cutscene;

	UPROPERTY()
	TObjectPtr<UStageParticles> Particles;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Body;

	UPROPERTY()
	TObjectPtr<UKrakenBody> Kraken;

	// Узлы щупалец: основание у воды, ось Z — вдоль щупальца. Тот же порядок, что Rests в WhaleChase.cpp.
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Tentacles;

	// Тела щупалец (в том же порядке); модели нет — пусто.
	UPROPERTY()
	TArray<TObjectPtr<UTentacleBody>> Bodies;

	bool WasBroken[ConsumerCount] = {};
	int32 StrikeCount = 0;
	float StrikeTime = -1;  // секунд с последнего удара; меньше нуля — удара в эту погоню не было
	float DebugGap = -1;    // ключ -WhaleGap: показать кракена на этом расстоянии
	float ChaseSeconds = 0; // сколько идёт погоня (для подъёма из глубины); 0 — не идёт
	float AfterSeconds = 0; // сколько прошло с конца пройденной ночи: кракен отстаёт, щупальца сползают в воду
	float LastDistance = 0; // где было тело, когда ночь кончилась
	bool bWindup = false;   // замах перед поломкой по расписанию начался
	bool bStrikeWound = false;  // последний удар был с замахом
	EKrakenStrike StrikeKind = EKrakenStrike::Hull;  // каким был последний удар
	bool bWasGripped = false;
	float GripLetGo = 0;        // секунд, как щупальце отпустило бак; 0 — держит или давно отпустило
	float GripSlip = 0;         // на сколько рывков съехала хватка (плавно)
	FTentaclePose GripAim;      // поза хватки, нацеленная в начале
	FTentaclePose GripPose;     // поза хватки сейчас: к ней щупальце подтягивается плавно
	TArray<float> LastLash; // по щупальцу: когда оно хлестнуло (ChaseSeconds)
	float NextLash = 0;
	int32 SeenStarts = -1;  // вахта, для которой идёт погоня (UShipState::GetWatchStarts)
	FRandomStream Random;
};
