#pragma once

#include "CoreMinimal.h"
#include "AudioMixerBlueprintLibrary.h"

// Устройство вывода звука (строка настроек «Устройство вывода», задача 41). Весь звук игры — синтезатор рубки с музыкой
// и звуками меню — идёт через одно устройство движка (Audio Mixer), поэтому при смене он переезжает целиком.
// Id устройства — как его называет Windows; пусто — устройство Windows по умолчанию («Как в системе»).

// Где в списке устройство Id; не выбрано или его нет (наушники выдернули) — INDEX_NONE: звучит устройство по умолчанию.
int32 FindOutputDevice(const TArray<FAudioOutputDeviceInfo>& Devices, const FString& Id);

// Устройства вывода, включённые сейчас в Windows. Done зовётся позже, в игровом потоке; звука нет (-nosound) — не зовётся.
void ListOutputDevices(TUniqueFunction<void(const TArray<FAudioOutputDeviceInfo>&)> Done);

// Весь звук — на устройство Id. Его уже нет — на устройство Windows по умолчанию: на пропавшее движок переключился бы
// в тишину и молчал до следующей смены.
void SwapOutputDevice(const FString& Id);
