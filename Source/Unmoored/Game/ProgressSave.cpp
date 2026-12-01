#include "Game/ProgressSave.h"

#include "AudioDeviceNotificationSubsystem.h"
#include "Data/GameData.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/OutputDevice.h"
#include "Unmoored.h"

namespace
{
	const TCHAR* SlotName = TEXT("Progress");
	const int32 UserIndex = 0;

	// Яркость: гамма экрана от самой тёмной через обычную (середина ползунка) к самой светлой.
	const float GammaDark = 1.7f;
	const float GammaUsual = 2.2f;
	const float GammaBright = 2.9f;
}

float GetGamma(float Brightness)
{
	const float Share = FMath::Clamp(Brightness, 0.f, 1.f);
	return Share < 0.5f ? FMath::Lerp(GammaDark, GammaUsual, Share * 2) : FMath::Lerp(GammaUsual, GammaBright, Share * 2 - 1);
}

float GetLookScale(float LookSpeed)
{
	return FMath::Pow(2.f, FMath::Clamp(LookSpeed, 0.f, 1.f) * 2 - 1);
}

float GetVolumeGain(float Share)
{
	return FMath::Square(FMath::Clamp(Share, 0.f, 1.f));
}

void UProgressSave::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Save = Cast<UUnmooredSave>(UGameplayStatics::LoadGameFromSlot(SlotName, UserIndex));
	if (!Save)
	{
		Save = Cast<UUnmooredSave>(UGameplayStatics::CreateSaveGameObject(UUnmooredSave::StaticClass()));
	}

	// Язык, выбранный в настройках прошлым запуском, — данные перечитываются на нём.
	UGameData* Data = Collection.InitializeDependency<UGameData>();
	FString Language = Save->Language;
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("Language="), Language);  // -Language=ru|en — кадры проверки на нужном языке
#endif
	if (Data && !Language.IsEmpty() && Language != Data->GetLanguage())
	{
		Data->SetLanguage(Language);
	}

#if !UE_BUILD_SHIPPING
	const TCHAR* CommandLine = FCommandLine::Get();
	// -Progress=Finished|Infinity|None — кадры проверки записки: прогресс подменяется только в памяти.
	FString Progress;
	if (FParse::Value(CommandLine, TEXT("Progress="), Progress))
	{
		bWritable = false;
		Save->bFinished = Progress == TEXT("Finished") || Progress == TEXT("Infinity");
		Save->bInfinity = Progress == TEXT("Infinity");
		Save->bTutorialSet = false;  // обучение — как у игрока с таким прогрессом: None — включено, иначе выключено
		Save->Voyage = FVoyageSave();
		Save->LastEnding = Save->bInfinity ? TEXT("infinity") : (Save->bFinished ? TEXT("escape") : TEXT(""));
	}
	// -Tutorial=On|Off — кадры проверки обучения при любом прогрессе: только в памяти.
	FString Tutorial;
	if (FParse::Value(CommandLine, TEXT("Tutorial="), Tutorial))
	{
		bWritable = false;
		Save->bTutorialSet = true;
		Save->bTutorial = Tutorial == TEXT("On");
	}
	// -Voyage=<номер вахты> — кадры главного меню с рейсом, который можно продолжить с этой вахты (1 — первый день).
	int32 VoyageWatch = 0;
	if (FParse::Value(CommandLine, TEXT("Voyage="), VoyageWatch))
	{
		bWritable = false;
		Save->Voyage = FVoyageSave();
		Save->Voyage.bActive = VoyageWatch > 0;
		Save->Voyage.WatchIndex = FMath::Max(VoyageWatch - 1, 0);
	}
	// -Ending=escape|infinity|awakening — кадры главного меню после этой концовки.
	FString Ending;
	if (FParse::Value(CommandLine, TEXT("Ending="), Ending))
	{
		bWritable = false;
		Save->bFinished = true;
		Save->bInfinity |= Ending == TEXT("infinity");
		Save->LastEnding = Ending;
	}
	// -OutputDevice=<Id из строк «Sound: output device» лога> — звук на это устройство вывода (только в памяти): проверка
	// смены устройства без мыши; Id, которого нет, — как выдернутые наушники.
	if (FParse::Value(CommandLine, TEXT("OutputDevice="), Save->Settings.OutputDevice))
	{
		bWritable = false;
	}
	// Кадры меню (-Menu, -PauseAt) и кадры без записи (-NoSave) настроек игрока не трогают; кадры, которые начинают
	// игру не с меню, не трогают его рейс.
	FString Unused;
	bWritable &= !FParse::Value(CommandLine, TEXT("Menu="), Unused) && !FParse::Value(CommandLine, TEXT("PauseAt="), Unused) && !FParse::Param(CommandLine, TEXT("NoSave"));
	bVoyageWritable = !FParse::Param(CommandLine, TEXT("SkipMenu")) && !FParse::Param(CommandLine, TEXT("Opening"))
		&& !FParse::Value(CommandLine, TEXT("Watch="), Unused) && !FParse::Value(CommandLine, TEXT("Scene="), Unused);
#endif
	if (GEngine)
	{
		GEngine->DisplayGamma = GetGamma(Save->Settings.Brightness);
	}

	// Устройство вывода, выбранное прошлым запуском, — если оно есть. Устройства подключают и выдёргивают, Windows меняет
	// своё по умолчанию (за ним движок уводит звук сам): список — заново; выбранное вернулось или звук увели с него —
	// снова на выбранное.
	RefreshOutputDevices(true);
	if (UAudioDeviceNotificationSubsystem* Devices = UAudioDeviceNotificationSubsystem::Get())
	{
		Devices->DeviceAddedNative.AddWeakLambda(this, [this](FString Id) { RefreshOutputDevices(Id == Save->Settings.OutputDevice); });
		Devices->DeviceRemovedNative.AddWeakLambda(this, [this](FString) { RefreshOutputDevices(false); });
		Devices->DeviceStateChangedNative.AddWeakLambda(this, [this](FString Id, EAudioDeviceChangedState State)
		{
			RefreshOutputDevices(Id == Save->Settings.OutputDevice && State == EAudioDeviceChangedState::Active);
		});
		// Движок уводит звук за ролями Console и Communications; Multimedia приходит вместе с Console.
		Devices->DefaultRenderDeviceChangedNative.AddWeakLambda(this, [this](EAudioDeviceChangedRole Role, FString Id)
		{
			RefreshOutputDevices(Role != EAudioDeviceChangedRole::Multimedia && Id != Save->Settings.OutputDevice);
		});
	}
}

void UProgressSave::Deinitialize()
{
	if (UAudioDeviceNotificationSubsystem* Devices = UAudioDeviceNotificationSubsystem::Get())
	{
		Devices->DeviceAddedNative.RemoveAll(this);
		Devices->DeviceRemovedNative.RemoveAll(this);
		Devices->DeviceStateChangedNative.RemoveAll(this);
		Devices->DefaultRenderDeviceChangedNative.RemoveAll(this);
	}
	Super::Deinitialize();
}

void UProgressSave::RefreshOutputDevices(bool bRepin)
{
	ListOutputDevices([Self = TWeakObjectPtr<UProgressSave>(this), bRepin](const TArray<FAudioOutputDeviceInfo>& Devices)
	{
		UProgressSave* Progress = Self.Get();
		if (!Progress)
		{
			return;
		}
		Progress->OutputDevices = Devices;
		const int32 Chosen = FindOutputDevice(Devices, Progress->Save->Settings.OutputDevice);
		for (const FAudioOutputDeviceInfo& Each : Devices)
		{
			UE_LOG(LogUnmoored, Display, TEXT("Sound: output device %s \"%s\"%s"), *Each.DeviceId, *Each.Name, Each.bIsSystemDefault ? TEXT(", system default") : TEXT(""));
		}
		UE_LOG(LogUnmoored, Display, TEXT("Sound: chosen output device: %s"), Chosen != INDEX_NONE ? *Devices[Chosen].Name : TEXT("system default"));
		if (bRepin && Chosen != INDEX_NONE)
		{
			SwapOutputDevice(Devices[Chosen].DeviceId);
		}
	});
}

void UProgressSave::Write()
{
	if (bWritable)
	{
		UGameplayStatics::SaveGameToSlot(Save, SlotName, UserIndex);
	}
}

void UProgressSave::SetLanguage(const FString& Language, bool bNow)
{
	UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	Save->Language = Language;
	Write();
	if (bNow)
	{
		PendingLanguage.Reset();
		Data->SetLanguage(Language);
	}
	else
	{
		PendingLanguage = Language == Data->GetLanguage() ? FString() : Language;
	}
}

FString UProgressSave::GetLanguage() const
{
	return PendingLanguage.IsEmpty() ? GetGameInstance()->GetSubsystem<UGameData>()->GetLanguage() : PendingLanguage;
}

void UProgressSave::ApplyLanguage()
{
	if (!PendingLanguage.IsEmpty())
	{
		GetGameInstance()->GetSubsystem<UGameData>()->SetLanguage(PendingLanguage);
		PendingLanguage.Reset();
	}
}

void UProgressSave::ToggleTutorial()
{
	Save->bTutorial = !IsTutorial();
	Save->bTutorialSet = true;
	Write();
}

void UProgressSave::MarkEnding(const FString& EndingId)
{
	if (!Save->bFinished)
	{
		Save->bTutorialSet = false;  // первая концовка: дальше обучение выключено, пока его не включат в настройках
	}
	Save->bFinished = true;
	Save->bInfinity |= EndingId == TEXT("infinity");
	Save->LastEnding = EndingId;
	Save->Voyage = FVoyageSave();  // рейс кончился: продолжать нечего
	Write();
}

void UProgressSave::SetSettings(const FGameSettings& Settings)
{
	if (Settings.OutputDevice != Save->Settings.OutputDevice)
	{
		SwapOutputDevice(Settings.OutputDevice);
	}
	Save->Settings = Settings;
	if (GEngine)
	{
		GEngine->DisplayGamma = GetGamma(Settings.Brightness);
	}
	Write();
}

void UProgressSave::SetVoyage(const FVoyageSave& Voyage)
{
	if (bVoyageWritable)
	{
		Save->Voyage = Voyage;
		Write();
	}
}

void UProgressSave::ClearVoyage()
{
	if (bVoyageWritable)
	{
		Save->Voyage = FVoyageSave();
		Write();
	}
}
