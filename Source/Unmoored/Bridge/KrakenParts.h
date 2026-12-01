#pragma once

#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "KrakenParts.generated.h"

class UAnimSequence;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// Тела погони и сцен: кракен, щупальце, существо, огромная ладонь. Модели кладёт в проект
// Tools/import_kraken.py, источники — в README.md. У кракена и щупальца — кожа авторов (экземпляры M_Monster с их
// картами, Tools/import_skins.py); существо и ладонь тёмные, без карт: силуэт с холодным ободком.
// Только вид: в системы ничего не пишут, коллизии нет.
// Не нашлась модель — Setup возвращает false и пишет в лог, фигура остаётся заглушкой из базовых фигур.

// Кракен — набор Kraken (PROTOFACTOR INC, Fab): покой и удар щупальцами, потом снова покой.
UCLASS()
class UKrakenBody : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	UKrakenBody();

	bool Setup();

	// Удар: кракен поднимает щупальца и бьёт (два удара сменяют друг друга).
	void Strike();

	// 1 — виден весь, 0 — растворился (сеткой точек, как монстр).
	void SetFade(float Fade);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY()
	TObjectPtr<UAnimSequence> Idle;

	UPROPERTY()
	TArray<TObjectPtr<UAnimSequence>> Strikes;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;  // по одному на слот: тело с раковиной, щупальца с клешнями

	float StrikeLeft = 0;  // сколько секунд ещё идёт удар
	int32 StrikeIndex = 0;
};

// Щупальце — Creepy Tentacle (barbodoji, Sketchfab). Анимация автора застывала в одной дуге, поэтому позу ставит код
// (как у существа): цепочку костей от основания к концу он гнёт в одной плоскости — изгиб Curl по всей длине и крюк
// Hook у конца — и пускает по ней волну (Writhe), каждое щупальце в своей фазе. Модель стоит основанием в ноль узла:
// прямое щупальце поднимается вдоль +Z узла, изгиб клонит его к +X узла (у кракена и в сценах это сторона рубки).
UCLASS()
class UTentacleBody : public UPoseableMeshComponent
{
	GENERATED_BODY()

public:
	UTentacleBody();

	// Phase — от 0 до 1, сдвиг волны; LengthCm — длина щупальца на виде; WritheRate — темп волны (1 — обычный, 0 — стоит).
	bool Setup(float Phase, float LengthCm, float WritheRate);

	// Поза: Curl — изгиб по всей длине, Hook — ещё у конца, градусы; плюс — к +X узла. Волна — поверх, Calm гасит её
	// (1 — щупальце прижато и не извивается).
	void Pose(float Curl, float Hook, float Calm = 0) { CurlDegrees = Curl; HookDegrees = Hook; CalmShare = Calm; }

	// Каждый кадр, пока видно, после Pose: гнёт кости.
	void Writhe(float DeltaSeconds);

	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

	void SetFade(float Fade);

	// Где сейчас конец щупальца (мир).
	FVector GetTipLocation() const;

	// Где будет конец при позе Curl и Hook без волны — в осях узла, на котором стоит тело. По ней кракен целит удар.
	// OutTangent — куда смотрит последняя кость (конец подходит к цели с этой стороны).
	FVector GetTipOffset(float Curl, float Hook, FVector* OutTangent = nullptr) const;

private:
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

	TArray<FName> Chain;          // кости от основания к концу: самая длинная цепочка скелета
	TArray<FVector> Offsets;      // где кость в осях родителя (из позы модели)
	TArray<FVector> Joints;       // где кости сейчас, в осях модели: по ним границы
	FTransform RootPose;          // первая кость цепочки в осях модели: она направляет щупальце
	FVector Bend = FVector::ZAxisVector;   // ось изгиба в осях кости
	FVector Side = FVector::XAxisVector;   // ось бокового покачивания
	float CurlDegrees = 0;
	float HookDegrees = 0;
	float CalmShare = 0;
	float Time = 0;
	float Phase = 0;
	float Rate = 1;
};

// Существо — модель James PS1 (EasySystemsUE, Fab): тёмное тело без глаз, один силуэт. Анимаций у модели нет:
// позу ставит код, поворачивая кости (руки опущены, плечи ссутулены, голова опущена). Raise — доля поднятой руки,
// Reach — доля руки, протянутой к игроку ладонью вниз: возьми. Та же модель — тёмный человек (Setup(false)): висит без сил —
// голова упала на грудь, руки и ноги болтаются, — а стоя (Stand) это капитан в рубке главного меню.
// Живёт оно само (Live, каждый кадр, пока видно): дышит плечами, переносит вес, медленно водит головой, иногда дёргает
// ею и замирает; с Attention смотрит на игрока. Фигуру опрокинули назад (сцена 10: герой
// выталкивает его в окно) — руки взлетают вперёд, к игроку, ноги теряют опору.
// Тело только тёмное: его освещает лишь лампа кабины (канал освещения 2, как у монстра), поэтому и на рассвете финала
// это силуэт, а не освещённая кукла.
UCLASS()
class UCreatureBody : public UPoseableMeshComponent
{
	GENERATED_BODY()

public:
	UCreatureBody();

	// bCreature — существо (живёт); false — человек (висит без сил).
	bool Setup(bool bCreature);
	// Человек не висит без сил, а стоит сам, как существо: капитан в рубке (главное меню). Зовётся после Setup(false).
	void Stand() { bLimp = false; }

	static bool HasModel();

	void Pose(float Raise, float Reach) { RaiseShare = Raise; ReachShare = Reach; }

	// Смотрит вверх (главное меню: камера высоко над ним): шея и голова запрокинуты на долю Share.
	void SetLookUp(float Share) { LookUpShare = Share; }

	// Каждый кадр, пока видно, после Pose. Attention — от 0 до 1: насколько оно смотрит на игрока.
	void Live(float DeltaSeconds, float Attention);

	void SetFade(float Fade);

	// Рассыпается (задача 33): 0 — целое, 1 — его нет. Тело распадается крупными кусками по маске шума (Crumble материала
	// M_Monster): сверху вниз, с рваной кромкой; под пол и в воду оно не уходит.
	void SetCrumble(float Share);
	// Откуда сейчас сыплется пепел (мир): кость у кромки распада и вокруг неё на ладонь.
	FVector GetAshPoint(float Share, FRandomStream& Dice);

private:
	// Поворачивает кость так, чтобы она шла от себя к дочерней кости по направлению Direction (оси модели).
	void Aim(FName Bone, FName Child, const FVector& Direction);

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

	float RaiseShare = 0;
	float ReachShare = 0;
	float LookUpShare = 0;
	float FallShare = 0;  // опрокинуто назад: руки вперёд, ноги без опоры
	bool bLimp = false;   // человек: висит без сил
	FRandomStream Random;
	float Time = 0;
	float HeadAim = 0;
	float HeadYaw = 0;
	float HeadSpeed = 0;
	float NextMoveIn = 1;
	float Twitch = 0;
	float LastAttention = 0;
};

// Огромная ладонь из воды — Rigged Lowpoly Hand (JanoschR по модели scribbletoad, Sketchfab): пальцы вверх, ладонь
// к игроку, SizeCm — длина от запястья до кончиков пальцев. nullptr — модели нет.
UStaticMeshComponent* AddKrakenHand(AActor* Owner, USceneComponent* Parent, FName Name, float SizeCm);
