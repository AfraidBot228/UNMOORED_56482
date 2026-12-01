#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Components/SkeletalMeshComponent.h"
#include "MonsterBody.generated.h"

class UAnimSequence;
class UMaterialInstanceDynamic;

// Ладонь на опоре: куда её положить (точка в осях модели) и насколько (0 — рука как в анимации, 1 — ладонь на точке).
struct FMonsterHand
{
	FVector Target = FVector::ZeroVector;
	float Weight = 0;
};

// Что тело делает в этот кадр. Пишет UMonsterBody, читает анимация.
struct FMonsterPose
{
	float Forward = 0;    // доля шага вперёд, 0 — стоит
	float Backward = 0;   // доля шага назад (отступает, не поворачиваясь спиной)
	float StepRate = 1;   // скорость шага: под скорость движения фигуры, чтобы ноги не скользили
	float HeadYaw = 0;    // поворот головы относительно тела, градусы
	float HeadRoll = 0;   // голова склонена набок — прислушивается, градусы
	float Lean = 0;       // наклон вперёд, градусы
	float HeadPitch = 0;  // голова опущена: смотрит вниз, на игрока, градусы
	FMonsterHand Hands[2];  // левая и правая: на фальшборте, когда перелезает, правая — на стекле, когда слушает
	float SideLean = 0;   // перенос веса: верх тела клонится вбок, градусы
	float Twist = 0;      // плечи вздрагивают поворотом, градусы
	float Phase = 0;      // сдвиг фазы анимаций от 0 до 1: фигуры толпы не двигаются в такт
	float IdleRate = 1;
};

// Анимация монстра без Blueprint: поза покоя, шаг вперёд и шаг назад смешиваются по долям, потом кодом
// поворачивается и склоняется голова, наклоняется, клонится вбок и вздрагивает спина, а руки тянутся к опоре
// (IK двух костей: ладонь на точке, локоть вниз и в сторону). Смешивание считает движок в своём потоке анимации (FMonsterAnimProxy).
UCLASS(Transient, NotBlueprintable)
class UMonsterAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UAnimSequence> Idle;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Walk;

	UPROPERTY()
	TObjectPtr<UAnimSequence> WalkBack;

	FMonsterPose Pose;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};

// Тело монстра — модель Whisper (Leks, Fab) с кожей автора (экземпляр M_Monster с его картами) и человеческими глазами:
// две маленькие карточки с фото глаза в глубине глазниц, на кости головы. Глаза светятся сами, и постобработка PSX
// и «страх» их не трогают.
// Его ставит на место фигура (AMonsterFigure, AStage или APortholeGlimpse), а тело само решает, как оно двигается: по тому,
// куда и как быстро его переставили, — шаг вперёд с поворотом по ходу или короткий шаг назад лицом к игроку (дольше —
// разворачивается); стоит — поворачивается к игроку, голова ищет звук. Шаг идёт со скоростью узла: ноги не скользят.
// Опору тело находит само по плану судна (Bridge/ShipHull): у фальшборта — висит на борту или переступает через него,
// ладони на планшире, корпус наклонён к нему; ниже палубы (из воды, из лужи в кабине) — поднимается согнувшись;
// в кабине потолок низкий — сутулится и смотрит на игрока сверху вниз. Стоя, он живёт: переносит вес с ноги на ногу, то медленно поворачивает голову, то резко дёргает ею
// и замирает, склонив голову набок, — прислушивается. Внезапный шум (Attention резко вырос) — голова рывком к игроку.
// Рывок — только голова и плечи, на месте: к игроку он не бросается (12+). Чем больше Attention, тем вернее голова
// смотрит на игрока и тем ниже наклон.
// Только вид: в системы ничего не пишет, коллизии нет. Финальная стадия (ночи 4–5) — ползун, другое тело с теми же
// вызовами (Bridge/CrawlerBody): фигура ведёт то тело, которое сейчас видно.
UCLASS()
class UMonsterBody : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	UMonsterBody();

	// Модель, материал и анимации. Variant — номер фигуры в толпе: своя поза покоя, фаза и темп. false — модели в проекте нет.
	// bShade — тень: почти чёрное тело без кожи и глаз (фигура shade… в сценах).
	virtual bool Setup(int32 Variant, bool bShade = false);

	// Каждый кадр, после того как фигуру поставили. Attention и Lean — от 0 до 1; Fade — 1 виден весь, 0 растворился.
	virtual void Follow(float DeltaSeconds, float Attention, float Lean, float Fade);

	// Правая ладонь на точку (мир): стекло окна, пока он слушает снаружи. Weight от 0 до 1; звать каждый кадр перед Follow.
	virtual void Touch(const FVector& Point, float Weight);

	// Фигура спрятана: следующий показ начнётся с покоя, без шага от прежнего места.
	virtual void Forget() { bTracking = false; }

	// Узел переставили, но это не шаг: фигура стоит в воде, а вода уходит назад мимо судна (главное меню).
	// Зовётся перед Follow.
	virtual void Anchor();

	// Куда тело повёрнуто, пока стоит, и откуда оно слышит игрока — градусы от оси X узла. Обычно оба нуля: игрок там,
	// куда смотрит узел. В главном меню монстр сидит лицом к рубке (узел смотрит на неё), а игрок — камера — у него
	// за плечом: голова рывком поворачивается туда (InLookYaw), тело разворачивается следом (InStandYaw).
	virtual void SetAim(float InStandYaw, float InLookYaw);

	// Насколько светится кожа: 1 — как обычно (BodyAmbient). В погасшей кабине сцена её притушает: остаются силуэт и глаза.
	virtual void SetGlow(float Share);

private:
	UPROPERTY()
	TObjectPtr<UMonsterAnim> Anim;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Material;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> EyeMaterial;
	float Glow = 1;
	float FullAmbient = 0;  // свечение кожи при Glow 1: у тени — ноль

	bool bTracking = false;
	FVector LastPlace = FVector::ZeroVector;
	float Speed = 0;
	float Facing = 0;       // куда повёрнуто тело от направления на игрока, градусы
	float Forward = 0;
	float Backward = 0;
	float HeadYaw = 0;
	float Lean = 0;
	float Hunch = 0;            // согнулся, перелезая через фальшборт или поднимаясь снизу: от 0 до 1
	float Grip = 0;             // руки на фальшборте: от 0 до 1
	FVector RailPoint = FVector::ZeroVector;     // точка планширя напротив узла, где лежат ладони
	FVector RailOutward = FVector::ForwardVector;  // куда от неё вода
	float BackwardSeconds = 0;  // сколько он уже отступает шагом назад
	float LastFade = -1;
	FVector TouchPoint = FVector::ZeroVector;
	float TouchWeight = 0;
	float LeftSide = 1;         // знак X левого плеча в осях модели: какую ладонь класть на какую точку
	float StandYaw = 0;         // куда тело повёрнуто, пока стоит: градусы от оси X узла (SetAim)
	float LookYaw = 0;          // откуда оно слышит игрока: туда поворачивается голова

	// Жизнь на месте: куда голова смотрит сама, когда следующее движение, сколько ещё прислушивается.
	FRandomStream Random;
	float HeadAim = 0;
	float HeadSpeed = 0;        // как быстро голова сейчас поворачивается, градусы в секунду: при рывке — быстро
	float NextMoveIn = 0;
	float ListenLeft = 0;
	float HeadRoll = 0;
	float RollTarget = 0;
	float Twitch = 0;           // от 1 к 0: плечи вздрогнули
	float TwitchSign = 1;
	float SwayTime = 0;
	float LastAttention = 0;
	float IdleRate = 1;         // темп позы покоя этой фигуры (у толпы разный)
};
