#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Bridge/CrawlerGait.h"
#include "Bridge/MonsterBody.h"
#include "CrawlerBody.generated.h"

class UMaterialInstanceDynamic;

// Поза ползуна в этот кадр: всё — в осях модели (компонента). Пишет UCrawlerBody, читает анимация.
struct FCrawlerPose
{
	bool bValid = false;
	FVector Pelvis = FVector::ZeroVector;       // где таз
	FQuat Torso = FQuat::Identity;              // поворот корпуса от покоя: наклон, крен, на дыбы
	float Bend = 0;                             // спина горбится: градусы на каждый позвонок
	FVector Look = FVector::ZeroVector;         // куда смотрит голова (точка)
	float LookWeight = 0;
	float HeadRoll = 0;                         // голова склонена набок, градусы
	float Jaw = 0;                              // пасть раскрыта сверх покоя, градусы
	FVector Paws[CrawlerGait::LimbCount];       // где ладони и стопы (точка опоры)
	FVector Forward = FVector::XAxisVector;     // куда смотрит тело (по земле)
	FVector Up = FVector::ZAxisVector;
	float Reach = 0;                            // правая рука тянется к точке Touch: доля
	FVector ReachPoint = FVector::ZeroVector;
};

// Анимация ползуна без клипов: от позы покоя скелета код ставит таз, гнёт спину, поворачивает голову и челюсть,
// а лапы ведёт IK двух костей к точкам опоры (кисть и стопа держат свой наклон к земле). Считается в потоке анимации.
UCLASS(Transient, NotBlueprintable)
class UCrawlerAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	FCrawlerPose Pose;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};

// Ползун — монстр финальной стадии (ночи 4–5, задача 29): модель пользователя (Codex, Tools/import_crawler.py) — низкий,
// костлявый, с длинными руками, когтями и пастью. Ходит не как человек: на четырёх лапах, низко (Bridge/CrawlerGait):
// лапа стоит на палубе, полу или фальшборте и не скользит, тело ушло — переступает; остановился — замер, лапы на месте.
// Длинная правая рука ставит локоть высоко, как паук. Слушая, встаёт на дыбы и тянет голову к игроку; пасть дышит и
// раскрывается на внимание. Изредка весь застывает на долю секунды и рывком догоняет — будто пропадают кадры.
// Для фигур — тот же монстр (UMonsterBody): его ставят и ведут теми же вызовами. Только вид: в системы ничего не пишет.
UCLASS()
class UCrawlerBody : public UMonsterBody
{
	GENERATED_BODY()

public:
	virtual bool Setup(int32 Variant, bool bShade = false) override;
	virtual void Follow(float DeltaSeconds, float Attention, float Lean, float Fade) override;
	virtual void Touch(const FVector& Point, float Weight) override;
	virtual void Forget() override;
	virtual void Anchor() override;
	virtual void SetAim(float InStandYaw, float InLookYaw) override;
	virtual void SetGlow(float Share) override;

	// Шаги для звука: сколько раз лапа встала на опору (выросло — шаг) и где встала последняя.
	int32 GetSteps() const { return Gait.Plants; }
	FVector GetLastStep() const { return Gait.LastPlant; }
	bool IsLastStepHind() const { return Gait.LastLimb >= CrawlerGait::LeftFoot; }  // встала задняя лапа: шаг тяжелее

private:
	UPROPERTY()
	TObjectPtr<UCrawlerAnim> Crawl;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Skin;

	FCrawlerGait Gait;
	FRandomStream Random;

	// Покой скелета (оси модели): куда смотрит тело, где земля, таз, плечи и бёдра; длины лап.
	FVector RestForward = FVector::XAxisVector;
	FVector RestRight = FVector::YAxisVector;
	float RestGround = 0;
	FVector RestPelvis = FVector::ZeroVector;
	FVector RestRoots[CrawlerGait::LimbCount];
	float Reach[CrawlerGait::LimbCount] = {};
	float MeshYaw = 0;

	bool bTracking = false;
	FVector LastPlace = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	float Facing = 0;
	float StandYaw = 0;
	float LookYaw = 0;
	float Rear = 0;          // встал на дыбы: от 0 до 1
	float Gape = 0;          // пасть: от 0 до 1
	float Breath = 0;
	float LastAttention = 0;
	float Startle = 0;       // вздрогнул: от 1 к 0
	float HeadRoll = 0;
	float RollTarget = 0;
	float RollBias = 0;      // свой наклон головы набок и корпуса — у каждого в толпе свой
	float PitchBias = 0;
	float NextRollIn = 0;
	float Hold = 0;          // застыл: сколько ещё
	float NextHoldIn = 0;
	FVector HeldPlace = FVector::ZeroVector;
	FRotator HeldRotation = FRotator::ZeroRotator;
	FVector TouchPoint = FVector::ZeroVector;
	float TouchWeight = 0;
	float Glow = 1;
	float FullGlow = 0;
	float LastFade = -1;
};
