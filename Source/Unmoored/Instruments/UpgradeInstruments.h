#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "UpgradeInstruments.generated.h"

class UApproachSpot;
class UPanelText;
class UProceduralMeshComponent;
class UShipState;
class UUpgradeSystem;

// Кнопка очистителя стёкол на посту «Курс». Янтарная — щётки стоят, можно нажать; зелёная — щётки идут.
UCLASS()
class AWiperButton : public APanelInstrument
{
	GENERATED_BODY()

public:
	AWiperButton();

	virtual void Pressed() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UUpgradeSystem> Upgrades;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Button;  // колпачок кнопки
};

// Гнездо для деталей — щиток на кормовой стене справа от двери (ABridgeRoom::GetSocketRoot; оси — как у панели:
// X вверх, Y вправо, Z к игроку). Деталь, которая меняет ночь (FindIds), берут в ящике «Инвентаря» и уносят в руке
// (AInventoryBox); щелчок по гнезду подводит к нему камеру, деталь входит в устье и растворяется (AInventoryBox::Plug),
// донце гнезда тлеет, загорается её лампа — деталь установлена и работает всегда; камера сама возвращается. Ламп шесть,
// по одной на деталь в порядке upgrades.json (кроме очистителя): тёмная — не поднята, янтарная — поднята и ждёт,
// зелёная — установлена.
UCLASS()
class AUpgradeSocket : public APanelInstrument
{
	GENERATED_BODY()

public:
	AUpgradeSocket();

	virtual bool IsElectronic() const override { return false; }  // латунь и железо: подписи — «Лоцией»
	virtual void Tick(float DeltaSeconds) override;

	UApproachSpot* GetSpot() const { return Spot; }

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<class AInventoryBox> Box;

	UPROPERTY()
	TObjectPtr<UApproachSpot> Spot;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Glow;  // донце устья: тлеет, пока деталь входит

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Lamps;

	TArray<FString> Parts;  // FindId детали каждой лампы
	float GlowShare = 0;
	float ReturnLeft = 0;   // деталь вошла: столько секунд настоящего времени камера ещё у гнезда
	int32 PlugsSeen = 0;
};
