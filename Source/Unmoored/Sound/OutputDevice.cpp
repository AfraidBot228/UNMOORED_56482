#include "Sound/OutputDevice.h"

#include "AudioMixerDevice.h"
#include "AudioThread.h"
#include "Engine/Engine.h"
#include "Unmoored.h"

namespace
{
	// Устройство движка, через которое звучит игра; звука нет (-nosound) — nullptr. Живёт, пока живёт движок.
	Audio::FMixerDevice* GetMixer()
	{
		return GEngine ? static_cast<Audio::FMixerDevice*>(GEngine->GetMainAudioDeviceRaw()) : nullptr;
	}

	// Включённые устройства — так же, как их читает движок (UAudioMixerBlueprintLibrary). Только в звуковом потоке.
	TArray<FAudioOutputDeviceInfo> ReadDevices(Audio::IAudioMixerPlatformInterface& Platform)
	{
		TArray<FAudioOutputDeviceInfo> Devices;
		if (const Audio::IAudioPlatformDeviceInfoCache* Cache = Platform.GetDeviceInfoCache())
		{
			for (const Audio::FAudioPlatformDeviceInfo& Each : Cache->GetAllActiveOutputDevices())
			{
				Devices.Emplace(Each);
			}
			return Devices;
		}
		uint32 Count = 0;
		Platform.GetNumOutputDevices(Count);
		for (uint32 Index = 0; Index < Count; ++Index)
		{
			Audio::FAudioPlatformDeviceInfo Each;
			if (Platform.GetOutputDeviceInfo(Index, Each))
			{
				Devices.Emplace(Each);
			}
		}
		return Devices;
	}
}

int32 FindOutputDevice(const TArray<FAudioOutputDeviceInfo>& Devices, const FString& Id)
{
	return Id.IsEmpty() ? INDEX_NONE : Devices.IndexOfByPredicate([&Id](const FAudioOutputDeviceInfo& Each) { return Each.DeviceId == Id; });
}

void ListOutputDevices(TUniqueFunction<void(const TArray<FAudioOutputDeviceInfo>&)> Done)
{
	Audio::FMixerDevice* Mixer = GetMixer();
	if (!Mixer)
	{
		return;
	}
	FAudioThread::RunCommandOnAudioThread([Mixer, Done = MoveTemp(Done)]() mutable
	{
		TArray<FAudioOutputDeviceInfo> Devices;
		if (Audio::IAudioMixerPlatformInterface* Platform = Mixer->GetAudioMixerPlatform())
		{
			Devices = ReadDevices(*Platform);
		}
		FAudioThread::RunCommandOnGameThread([Done = MoveTemp(Done), Devices = MoveTemp(Devices)]() { Done(Devices); });
	});
}

void SwapOutputDevice(const FString& Id)
{
	Audio::FMixerDevice* Mixer = GetMixer();
	if (!Mixer)
	{
		return;
	}
	FAudioThread::RunCommandOnAudioThread([Mixer, Id]()
	{
		if (Audio::IAudioMixerPlatformInterface* Platform = Mixer->GetAudioMixerPlatform())
		{
			// Устройство могло пропасть, пока его выбирали. Смена — силой: обычную движок пропускает, пока идёт прошлая,
			// и после быстрых щелчков по строке звук остался бы не на том устройстве, что написано в настройках.
			const TArray<FAudioOutputDeviceInfo> Devices = ReadDevices(*Platform);
			const int32 Found = FindOutputDevice(Devices, Id);
			UE_LOG(LogUnmoored, Display, TEXT("Sound: output device %s"), Found != INDEX_NONE ? *Devices[Found].Name : TEXT("system default"));
			Platform->RequestDeviceSwap(Found != INDEX_NONE ? Id : FString(), /*bInForce*/ true, TEXT("Unmoored settings: output device"));
		}
	});
}
