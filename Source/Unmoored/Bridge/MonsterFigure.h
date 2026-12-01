#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Monster/MonsterSystem.h"
#include "MonsterFigure.generated.h"

class UCrawlerBody;
class UMonsterBody;
class UMonsterSystem;
class UWatchDirector;
class UShipState;
class UStageParticles;
class UStaticMeshComponent;

// Путь фигуры снаружи (тест Unmoored.Monster.Outside): до финальной стадии он в кабину не входит.
enum class EMonsterPath : uint8
{
	Window,    // к боковому окну: из воды через фальшборт сбоку от окна и по палубе
	Door,      // ломиться в дверь (приход DoorVisit): через кормовой фальшборт и по корме
	Porthole,  // слушать у двери (сзади окна нет): через леера за углом рубки и вдоль кормовой стены, лицом к иллюминатору
};

// Фигура монстра — модель Whisper (UMonsterBody). Только показывает UMonsterSystem: где он и в каком состоянии.
// Ниоткуда он не появляется. Снаружи — из воды: лезет по борту сбоку от окна (ладони на планшире фальшборта),
// переступает на палубу, идёт вдоль неё к окну, слушает, положив ладонь на стекло и наклоняясь к нему, а уходит тем же
// путём — через фальшборт, повисает на руках и отпускает его, в воду (всплеск). Сзади окна нет: там он слушает у двери,
// заглядывая в иллюминатор (ладонь — на полотне под ним). К двери (приход DoorVisit) он лезет через
// кормовой фальшборт, идёт по корме и колотит в дверь, стоя за ней: его видно только в иллюминатор. В кабине с потолка у поста капает,
// натекает чёрная лужа, и он поднимается из неё согнувшись; уходя, опускается в неё, и лужа сохнет. Пока он слушает,
// голова ищет звук, а чем больше шум (UMonsterSystem::GetNoise), тем вернее она повёрнута к игроку и тем ниже он
// наклоняется. Стоя, он живёт: переносит вес, дёргает головой и замирает (UMonsterBody). Резко — только голова и плечи:
// к игроку он не бросается, вспышек нет. В приход с рукой (HandVisit) он делает шаг от лужи к игроку и медленно тянет
// правую руку к лицу — туда, куда она метит (UMonsterSystem::GetAim). Вахта кончилась при нём — уходит, как всегда
// (подходил — тем же путём назад); засов не выдержал — пропадает за дверью: входит фигура сцены.
// С финальной стадии (ночи 4–5, UWatchDirector::IsMonsterFinal) приходит ползун (UCrawlerBody) — тем же путём, на четырёх лапах.
UCLASS()
class AMonsterFigure : public AActor
{
	GENERATED_BODY()

public:
	AMonsterFigure();

	virtual void Tick(float DeltaSeconds) override;

	// Сколько раз он входил в воду и выходил из неё: выросло — всплеск (звук — ACabinSound).
	int32 GetSplashCount() const { return SplashCount; }
	// Откуда его слышно (дыхание, шаги, пузыри, всплеск): голова фигуры; без модели — где стоит заглушка.
	FVector GetSoundPoint() const;
	// Финальная стадия: приходит ползун. Его шаги — по лапам: сколько раз лапа встала (выросло — шаг), где и какая.
	bool IsCrawler() const { return bFinal; }
	int32 GetSteps() const;
	FVector GetLastStep() const;
	bool IsLastStepHind() const;

	// Для чувств игрока он ещё здесь (задача 39): подходит, стоит или уходит, но ещё не закинул руку на поручень (в кабине —
	// не ушёл в лужу с головой). Закинул — сброс: сердце успокаивается, кадр светлеет, музыка возвращается (ACabinSound, ABridgePawn).
	bool IsNear() const;
	// Сколько раз, уходя, он закинул руку на поручень (в кабине — ушёл в лужу): выросло — в обучении герой оглядывается.
	int32 GetLetGoCount() const { return LetGoCount; }
	float GetYaw() const { return Yaw; }  // у какого окна или поста был последний приход: направление от игрока, градусы

	// Путь снаружи (для Tick и теста): какой у прихода, сколько длится подход или уход и где по нему узел фигуры в момент
	// Time — в осях кабины; последняя точка подхода — там, где он слушает. Yaw — где он (UMonsterSystem::GetYaw), Along —
	// с какой стороны лезет, ±1 (ломясь в дверь — всегда с одной).
	static EMonsterPath ChoosePath(EMonsterVisit Kind, bool bInside, float Yaw);
	static float GetPathSeconds(EMonsterPath Path, bool bLeave);
	static FVector GetPathPlace(EMonsterPath Path, float Yaw, float Along, bool bLeave, float Time);
	// Уходя, он подходит к поручню и закидывает на него правую руку — над тем местом, где перелезет (ShipHull::NearestRail):
	// к GetRailSeconds ухода ладонь легла (GetRailPalm, в осях кабины). false — поручня нет.
	static float GetRailSeconds(EMonsterPath Path);
	static bool GetRailPalm(EMonsterPath Path, float Yaw, float Along, FVector& OutPalm);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UMonsterSystem> Monster;

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	// Двигается вместе со всеми частями фигуры.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Figure;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UMonsterBody> Body;

	// Финальная стадия — ползун; виден тот, кто приходит в эту ночь.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCrawlerBody> FinalBody;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	bool bFinalReady = false;  // модель ползуна в проекте есть
	bool bFinal = false;       // сейчас — он
	UMonsterBody* GetBody() const;

	// Чёрная лужа на полу кабины, из которой он поднимается.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Puddle;

	// Капли с потолка над лужей и брызги там, где он выходит из воды.
	UPROPERTY()
	TObjectPtr<UStageParticles> Particles;

	enum class EPhase : uint8 { Hidden, Arrive, Stay, Leave, Retreat };
	EPhase Phase = EPhase::Hidden;
	float Time = 0;          // секунд от начала подхода или ухода
	float Yaw = 0;           // у какого окна или поста этот приход
	bool bInside = false;
	EMonsterVisit Kind = EMonsterVisit::Calm;  // этот приход: к двери он идёт по корме, с рукой — шагает ближе
	float Along = -1;        // с какой стороны от окна (к двери — с какого борта) он лезет через фальшборт: по очереди
	float Pool = 0;          // лужа в кабине: от 0 до 1
	float LastZ = 0;
	float SplashLeft = 0;    // ещё столько секунд брызги там, где он вошёл в воду или вышел из неё
	float WetLeft = 0;       // ещё столько секунд с него капает
	bool bOut = false;       // последний раз вылез из воды (иначе — упал в неё)
	int32 SplashCount = 0;
	int32 LetGoCount = 0;
	bool bLetGo = false;     // сброс в этот приход уже был: для чувств игрока он ушёл
	int32 WatchSeen = -1;    // вахта (UShipState::GetWatchStarts), при которой он пришёл
	float GetLetGoSeconds() const;  // секунд ухода до сброса: рука на поручне, в кабине — голова ушла в лужу
};
