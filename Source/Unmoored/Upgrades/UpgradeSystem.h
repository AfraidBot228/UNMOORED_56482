#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "UpgradeSystem.generated.h"

// Идентификатор очистителя: та же строка стоит в upgrades.json (Id).
namespace UpgradeIds
{
	inline const FString Wiper = TEXT("wiper");  // очиститель: щётки на переднем окне, только для вида
}

class UShipState;

// Очиститель стёкол поста «Курс» и установка деталей.
// Очиститель — кнопка, щётки один раз проходят по стёклам переднего окна. Только для вида: заряд не тратит.
// Установка — поднятую деталь (FindIds) вставляют в гнездо у двери (AUpgradeSocket); вошла — установлена в UShipState
// и дальше работает всегда (её эффект применяют системы, которым он нужен).
UCLASS()
class UUpgradeSystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void Setup(UShipState* InShip, const FBalanceData& InBalance, const TArray<FUpgradeData>& InUpgrades);

	// Ввод
	void UseWiper();                       // кнопка очистителя: щётки один раз проходят по стёклам туда и обратно
	void Install(const FString& FindId);   // деталь вошла в гнездо у двери

	// Один шаг времени. В игре его делает Tick, в тесте — сам тест.
	void Advance(float DeltaSeconds);

	// Чтение
	bool CanUseWiper() const;    // щётки стоят
	float GetWipeShare() const;  // доля прохода щёток: 0 — только что нажали, 1 — стоят
	float GetWiperAngle() const; // где щётки: 0 — стоянка слева, 180 — у правой кромки

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override { Advance(DeltaTime); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UUpgradeSystem, STATGROUP_Tickables); }

private:
	const FUpgradeData* FindUpgrade(const FString& UpgradeId) const;

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	FBalanceData Balance;
	TArray<FUpgradeData> Upgrades;
	float WipeLeft = 0;  // секунд до конца прохода щёток
};
