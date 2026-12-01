#include "Sound/RadioMix.h"

#include "Radio/RadioSystem.h"

FRadioMix MixRadio(ERadioStatus Status, float Clarity, bool bInGreenZone)
{
	if (Status == ERadioStatus::NoPower)
	{
		return {};
	}
	if (bInGreenZone)
	{
		return { 0, 1 };
	}
	// Равная мощность: шум уступает тону плавно, и общая громкость посередине не проседает.
	const float Share = FMath::Clamp(Clarity, 0.f, 1.f) * UE_HALF_PI;
	return { FMath::Max(FMath::Cos(Share), 0.f), FMath::Sin(Share) };  // cos(π/2) в float чуть меньше нуля
}
