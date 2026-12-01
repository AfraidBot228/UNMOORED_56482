#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PortholeGlimpse.generated.h"

class ABridgeRoom;
class UCrawlerBody;
class UMonsterBody;
class UStaticMeshComponent;

// То, что ночью мелькает в иллюминаторе двери, пока камера у выключателя света, у двери или у самого иллюминатора: фигура
// выходит из-за угла рубки, идёт через корму и перешагивает кормовой фальшборт в воду, или тем же путём проплывает огонёк фонаря. Что именно — поле Porthole вахты в watches.json
// (PortholeIds), раз за вахту, и только пока монстра нет рядом. Без скримера: фигура далеко за стеклом, идёт мимо,
// не оборачивается и звука не даёт. Только вид: в состояние ничего не пишет, коллизии нет.
// Оси актора — оси поста «Инвентарь» (режим игры ставит его повёрнутым к корме).
// В финальной стадии (UWatchDirector::IsMonsterFinal) идёт ползун (UCrawlerBody) — и посреди кормы замирает,
// повернувшись к иллюминатору, а потом идёт дальше.
UCLASS()
class APortholeGlimpse : public AActor
{
	GENERATED_BODY()

public:
	APortholeGlimpse();

	// Режим игры задаёт это до BeginPlay: по точкам подхода кабины видно, у выключателя или у иллюминатора ли камера.
	UPROPERTY()
	TObjectPtr<ABridgeRoom> Room;

	float GetShare() const { return Share; }  // сколько пути прошла фигура: 0 — не идёт
	FVector GetWalkerLocation() const;       // где она сейчас, в мире: кадры проверки ловят её в иллюминаторе

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> Walker;

	UPROPERTY()
	TObjectPtr<UMonsterBody> Body;

	UPROPERTY()
	TObjectPtr<UCrawlerBody> FinalBody;

	bool bFinalReady = false;
	bool bFinal = false;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Lantern;

	FString Kind;              // что идёт сейчас: PortholeIds; пусто — ничего
	int32 PlayedWatch = -1;    // в какой вахте (UShipState::GetWatchStarts) уже показано
	double StartedAt = 0;
	float Share = 0;
};
