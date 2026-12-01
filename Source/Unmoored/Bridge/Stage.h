#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Stage.generated.h"

class AOcean;
class UCrawlerBody;
class UCutsceneSystem;
class UWatchDirector;
class UMonsterBody;
class UStageParticles;
struct FStageFigure;

// Фигуры сцен: монстры, существо, человек, кракен, щупальце, огромная рука, отпечаток ладони на стекле,
// вещи в море (буй, сигнальный огонь, судно-призрак с прожектором — Bridge/StageProps) — и частицы сцен (Bridge/StageParticles).
// Монстры и толпа — модель Whisper (UMonsterBody); кракен, щупальце, существо, человек и рука — модели из Bridge/KrakenParts;
// остальное — базовые фигуры. Все существа — тёмные силуэты без деталей (12+).
// Фигура стоит по направлению от игрока, смотрит на него и наклоняется на Pitch шага. Монстр в кабине поднимается из чёрной
// лужи и уходит в неё; у фальшборта тело само кладёт руки на планширь (UMonsterBody). В финале, пока открыт выбор,
// тело существа обведено пульсом подсказки: его рука — одна из двух целей. За бортом существа качаются на волне (AOcean):
// монстр в воде по грудь, существо стоит на ней, кракен, щупальце и рука растут из неё; отпечаток ладони проступает по Value
// своего шага. Существо рассыпается (Crumble фигуры, задача 33): тело распадается по маске, пепел сыплется с кромки и его
// сносит ветром (Bridge/StageParticles) — так и в сценах, и днём на палубе (последняя фигура UCutsceneSystem).
// В финальной стадии (ночи 4–5 и сцены этих ночей, UWatchDirector::IsMonsterFinal) монстр и толпа — ползуны (UCrawlerBody).
// Только показывает UCutsceneSystem: какие фигуры видны и где. Все фигуры создаются при запуске и прячутся:
// посреди игры новая деталь появилась бы с задержкой.
UCLASS()
class AStage : public AActor
{
	GENERATED_BODY()

public:
	AStage();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UCutsceneSystem> Cutscene;

	// Море: монстр в воде по грудь держится на волне (высота поверхности — AOcean::GetWaterZ).
	UPROPERTY()
	TObjectPtr<AOcean> Ocean;

	// По узлу на фигуру, в том же порядке, что UCutsceneSystem::GetFigures.
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Figures;

	// Тело-модель фигуры (UMonsterBody, UKrakenBody, UTentacleBody, UCreatureBody), у остальных — пусто. Тот же порядок.
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Bodies;

	// У монстра и толпы — ещё ползун финальной стадии (у остальных пусто); виден один из двух.
	UPROPERTY()
	TArray<TObjectPtr<UCrawlerBody>> FinalBodies;
	TArray<bool> FinalShown;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	// Фигуры, которые двигают руку существа: arm поднимает её, reach протягивает к игроку. INDEX_NONE — нет такой.
	int32 CreatureIndex = INDEX_NONE;
	int32 ArmIndex = INDEX_NONE;
	int32 ReachIndex = INDEX_NONE;

	FRandomStream AshRandom{ 33 };  // откуда сыплется пепел

	TArray<float> ShownSeconds;  // сколько фигура видна подряд

	// Монстр сцены в кабине поднимается из чёрной лужи и в неё уходит (как ночью, AMonsterFigure): лужа у каждой фигуры
	// с телом монстра, в том же порядке; у остальных — пусто. Растёт, пока он под полом, стоит, пока он на её месте, сохнет после.
	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> Puddles;
	TArray<float> PuddleShares;
	TArray<FVector> PuddleCenters;

	UPROPERTY()
	TObjectPtr<UStageParticles> Particles;

	bool bGuideShown = false;  // тело существа сейчас обведено подсказкой выбора
};
