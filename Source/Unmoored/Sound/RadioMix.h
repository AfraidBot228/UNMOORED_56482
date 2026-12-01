#pragma once

#include "CoreMinimal.h"

enum class ERadioStatus : uint8;

// Громкости шума и тона эфира от 0 до 1. Звук только читает приёмник, ничего в нём не меняет.
struct FRadioMix
{
	float Noise = 0;
	float Tone = 0;
};

// Чистая функция: точность настройки → громкости шума и тона. Тест — Unmoored.Sound.RadioMix.
// Clarity — URadioSystem::GetClarity: 0 — сигнала не слышно, 1 — ручка точно на сигнале.
// bInGreenZone — ручка в зелёной зоне: там шума нет совсем, звучит чистый тон.
// Status: обесточенный приёмник молчит.
FRadioMix MixRadio(ERadioStatus Status, float Clarity, bool bInGreenZone);
