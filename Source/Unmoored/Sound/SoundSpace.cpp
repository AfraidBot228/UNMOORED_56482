#include "Sound/SoundSpace.h"

namespace
{
	// Голова: звук обходит её за столько секунд — на столько дальнее ухо слышит позже, когда источник ровно сбоку.
	const float HeadDelaySeconds = 0.00066f;
	// Дальнее ухо в тени головы: источник ровно сбоку — оно слышит тише на столько (верх голова глушит ещё сильнее,
	// это делает синтезатор).
	const float FarEarDb = -5.f;
}

FEarMix PlaceSound(const FVector& Listener, float ListenerYaw, const FVector& Source, float NearCm, float FarGain)
{
	FEarMix Mix;
	const FVector Offset = Source - Listener;
	const float Distance = Offset.Size();
	if (Distance < 1.f)
	{
		return Mix;  // у самой головы — посередине
	}
	// В осях головы: X — куда смотрит игрок, Y — к его правому уху. Доли — от направления в пространстве, поэтому
	// звук сверху или снизу слышен посередине.
	const FVector Local = FRotator(0, ListenerYaw, 0).UnrotateVector(Offset) / Distance;
	const float Level = FMath::Clamp(NearCm / Distance, FarGain, 1.f);
	const float Away = FMath::Abs(float(Local.Y));
	const int32 Far = Local.Y < 0 ? 1 : 0;  // ухо в тени: источник слева — правое
	Mix.Gain[0] = Mix.Gain[1] = Level;
	Mix.Gain[Far] = Level * FMath::Lerp(1.f, FMath::Pow(10.f, FarEarDb / 20.f), Away);
	Mix.Delay[Far] = HeadDelaySeconds * Away;
	Mix.Shade[Far] = Away;
	Mix.Behind = FMath::Max(0.f, -float(Local.X));
	return Mix;
}
