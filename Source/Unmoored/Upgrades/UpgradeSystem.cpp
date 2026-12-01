#include "Upgrades/UpgradeSystem.h"

#include "Ship/ShipState.h"

void UUpgradeSystem::Setup(UShipState* InShip, const FBalanceData& InBalance, const TArray<FUpgradeData>& InUpgrades)
{
	Ship = InShip;
	Balance = InBalance;
	Upgrades = InUpgrades;
}

void UUpgradeSystem::Install(const FString& FindId)
{
	if (Ship)
	{
		Ship->Install(FindId);
	}
}

const FUpgradeData* UUpgradeSystem::FindUpgrade(const FString& UpgradeId) const
{
	return Upgrades.FindByPredicate([&UpgradeId](const FUpgradeData& Upgrade) { return Upgrade.Id == UpgradeId; });
}

bool UUpgradeSystem::CanUseWiper() const
{
	return FindUpgrade(UpgradeIds::Wiper) && WipeLeft <= 0;
}

void UUpgradeSystem::UseWiper()
{
	if (!CanUseWiper())
	{
		return;
	}
	// Проход щёток длится CooldownSeconds; пока они идут, новое нажатие ничего не делает.
	WipeLeft = FindUpgrade(UpgradeIds::Wiper)->CooldownSeconds;
}

void UUpgradeSystem::Advance(float DeltaSeconds)
{
	WipeLeft = FMath::Max(WipeLeft - DeltaSeconds, 0.f);
}

float UUpgradeSystem::GetWipeShare() const
{
	const FUpgradeData* Wiper = FindUpgrade(UpgradeIds::Wiper);
	return (Wiper && Wiper->CooldownSeconds > 0) ? 1 - WipeLeft / Wiper->CooldownSeconds : 1;
}

float UUpgradeSystem::GetWiperAngle() const
{
	// Проход по кнопке: от стоянки слева через верх к правой кромке и обратно.
	return WipeLeft > 0 ? 90.f * (1 - FMath::Cos(2 * UE_PI * GetWipeShare())) : 0.f;
}
