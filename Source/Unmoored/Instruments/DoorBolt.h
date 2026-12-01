#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "DoorBolt.generated.h"

class UCutsceneSystem;
class UMonsterSystem;
class UStaticMeshComponent;

// Засов двери на кормовой стене — брусок в двух скобах на косяках поперёк полотна. Дверь открывается наружу, и держит её
// засов через скобу на самом полотне (ABridgeRoom): брусок проходит сквозь неё. Отъезжает влево, от петель: его двигает сцена
// (UCutsceneSystem::GetBoltShare) и монстр, который рвёт дверь на себя (UMonsterSystem::GetBoltShare): каждый рывок — скилл-чек
// (задача 42), промах выбивает засов на деление, Great задвигает его до упора. Руками его не тянут: игрок жмёт левую кнопку
// мыши, где бы ни был курсор. Брусок сам ловит щелчок: пластина стука (ADoorKnocker) стоит за ним, не пересекаясь.
UCLASS()
class ADoorBolt : public APanelInstrument
{
	GENERATED_BODY()

public:
	ADoorBolt();

	virtual bool IsElectronic() const override { return false; }
	virtual void Tick(float DeltaSeconds) override;

	// На сколько сантиметров дверь сейчас подалась наружу от рывка или пока он тянет её перед ним: столько же сдвигает
	// полотно ABridgeRoom.
	static float GetShudderCm(const UMonsterSystem& Monster);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UMonsterSystem> Monster;

	UPROPERTY()
	TObjectPtr<UCutsceneSystem> Cutscene;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Bar;
};
