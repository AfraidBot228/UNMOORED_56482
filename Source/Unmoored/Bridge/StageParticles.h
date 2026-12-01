#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "StageParticles.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// Частицы сцен и погони: искры (sparks), пыль с потолка (dust), капли с потолка (drips), брызги за бортом (spray), всплеск
// (plunge) и пепел рассыпающегося существа (ash).
// Систем частиц Niagara в проекте нет (из набора NiagaraExamples взяты только карточки тумана), поэтому частицы считает
// код: каждая — крошечный куб, все частицы одного вида — один UInstancedStaticMeshComponent (один вызов отрисовки).
// Частица вылетает со своей скоростью, падает и к концу жизни уменьшается до нуля. Брызги ещё поднимают облачко водяной
// пыли — карточки тумана M_FogBankCard из NiagaraExamples, которые растут и тают.
// Только вид: в системы ничего не пишет, коллизии и теней нет. Точки — в осях компонента (центр кабины, X — к носу).
UCLASS()
class UStageParticles : public USceneComponent
{
	GENERATED_BODY()

public:
	UStageParticles();

	// Создаёт детали: зовётся один раз после RegisterComponent.
	void Setup();

	// Сыпать частицы вида Kind в точке Where весь этот кадр; Rate — густота, 1 — обычная. Неизвестный вид — ничего.
	// Scale — во сколько раз крупнее и размашистее (то, что далеко, иначе не разглядеть).
	void Emit(const FString& Kind, const FVector& Where, float Rate, float DeltaSeconds, float Scale = 1);

	// Разом выбросить Count частиц (удар).
	void Burst(const FString& Kind, const FVector& Where, int32 Count);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FParticle
	{
		FVector Place;
		FVector Velocity;
		float Age = 0;
		float Life = 1;
		float Size = 1;
		float Scale = 1;
		bool bOutside = false;        // вылетела снаружи рубки
		FQuat Turn = FQuat::Identity; // пепел: как повёрнут при вылете и вокруг чего кувыркается
		FVector SpinAxis = FVector::UpVector;
	};

	struct FMist
	{
		float Age = -1;  // меньше нуля — карточка свободна
		FVector Place;
	};

	void Spawn(int32 Kind, const FVector& Where, float Scale = 1);
	void StartMist(const FVector& Where);

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;  // по виду

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> MistCards;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MistPaints;

	TArray<TArray<FParticle>> Particles;  // по виду
	TArray<float> Owed;                   // по виду: сколько частиц накопилось вылететь (дробная часть с прошлого кадра)
	TArray<FMist> Mists;
	TArray<bool> WasAlive;                // по виду: были ли частицы в прошлом кадре (иначе обновлять нечего)
	FRandomStream Random;
};
