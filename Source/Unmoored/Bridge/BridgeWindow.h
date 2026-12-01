#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BridgeWindow.generated.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UShipState;
class UUpgradeSystem;
class UWatchDirector;

// Окно рубки на стене одного поста: три стекла в стальных рамах. Углы проёма скруглены, рама выпуклая, по ней болты.
// Сетку рам и стёкол строит код (как воду в AOcean). Стекло — полупрозрачный материал M_Glass: на нём всегда грязь и соль,
// гуще у рамы и в углах; в тумане стекло запотевает, по нему стекают капли; на ходу летят брызги, после остановки
// стекло медленно сохнет. Все переходы плавные, без вспышек: рейтинг 12+. Числа вида — в look.json (Glass...).
// На переднем окне (bWiper) снаружи по щётке на каждом стекле: они видны, когда установлен очиститель, и по кнопке
// проходят по стёклам туда и обратно — конденсат и брызги сходят, грязь и соль бледнеют и за GlassResoilSeconds возвращаются.
// Только показывает состояние: читает UShipState, UWatchDirector::IsMoving и UUpgradeSystem::GetWipeShare и ничего в них не пишет.
// Режим игры ставит по одному такому актору за каждое окно и поворачивает его к стене поста, как ASeaView.
UCLASS()
class ABridgeWindow : public AActor
{
	GENERATED_BODY()

public:
	ABridgeWindow();

	// Окно со щётками очистителя. Режим игры задаёт его до BeginPlay.
	bool bWiper = false;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	// Рамы и болты (краска со скана, как у стоек окна).
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProceduralMeshComponent> FrameMesh;

	// Стёкла: свой компонент, потому что у них свой канал освещения.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProceduralMeshComponent> GlassMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GlassPaint;

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<UUpgradeSystem> Upgrades;

	// Оси щёток, по одной на стекло: поворот оси ведёт щётку по дуге.
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> WiperPivots;

	float FogShare = 0;    // от 0 до 1: насколько стекло запотело и покрылось каплями в тумане
	float SprayShare = 0;  // от 0 до 1: насколько его забрызгало на ходу
	FLinearColor SkyColorShown = FLinearColor::Black;  // небо, которым стекло подсвечено снаружи сейчас
	float WipedShare = 0;  // от 0 до 1: насколько стекло чище после очистителя (1 — только что протёрто)
};
