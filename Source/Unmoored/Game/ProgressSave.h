#pragma once

#include "CoreMinimal.h"
#include "AudioMixerBlueprintLibrary.h"
#include "GameFramework/SaveGame.h"
#include "Game/Voyage.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ProgressSave.generated.h"

// Настройки игры: окно настроек главного меню и меню паузы. Меняются сразу и сразу пишутся на диск.
// Ползунки — доли от 0 до 1: что они значат в игре, говорят функции ниже.
USTRUCT()
struct FGameSettings
{
	GENERATED_BODY()

	UPROPERTY() float Master = 1;          // общая громкость
	UPROPERTY() float Music = 1;           // музыка
	UPROPERTY() float Effects = 1;         // всё, кроме музыки
	UPROPERTY() float Brightness = 0.5f;   // яркость: гамма экрана (GetGamma)
	UPROPERTY() bool bPsx = true;          // фильтр PSX: крупные пиксели и меньше оттенков
	UPROPERTY() float LookSpeed = 0.5f;    // скорость поворота взгляда у края кадра (GetLookScale)
	UPROPERTY() bool bCalibrated = false;  // яркость уже подбирали: при запуске калибровка не показывается
	UPROPERTY() FString OutputDevice;      // устройство вывода звука — Id из Windows; пусто — устройство Windows по умолчанию
	UPROPERTY() int32 Difficulty = 1;      // сложность: 0 — лёгкая, 1 — средняя, 2 — тяжёлая (часы вахт — DifficultyTimeScales)
};

// Гамма экрана по ползунку яркости: середина — обычные 2,2, левый край темнее, правый светлее.
float GetGamma(float Brightness);
// Во сколько раз быстрее обычного поворачивается взгляд: середина — 1, края — вдвое медленнее и вдвое быстрее.
float GetLookScale(float LookSpeed);
// Громкость по ползунку: на слух ползунок идёт ровно, если громкость растёт квадратом.
float GetVolumeGain(float Share);

// Что хранится между запусками игры.
UCLASS()
class UUnmooredSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() bool bFinished = false;  // игра пройдена хотя бы раз: записка появится
	UPROPERTY() bool bInfinity = false;  // получена «Бесконечность»: на записке список действий вместо замка
	UPROPERTY() FString Language;        // выбран в настройках: ru или en; пусто — язык Windows
	UPROPERTY() bool bTutorialSet = false;  // переключатель обучения нажимали (первая концовка это забывает)...
	UPROPERTY() bool bTutorial = true;      // ...и он стоит так; не нажимали — обучение идёт, пока игра не пройдена
	UPROPERTY() FGameSettings Settings;
	UPROPERTY() FVoyageSave Voyage;      // рейс, который можно продолжить
	UPROPERTY() FString LastEnding;      // Id последней концовки: по ней главное меню выглядит иначе
};

// Прогресс между запусками: пройдена ли игра и получена ли «Бесконечность» (нужно записке при повторной игре),
// язык, переключатель обучения, настройки и рейс для кнопки «Продолжить».
// Подсистема экземпляра игры: переживает открытие карты заново (выход в главное меню, смена языка), с диска читается один раз при запуске,
// на диск пишется сразу при каждой перемене. Слот — Saved/SaveGames/Progress.sav.
UCLASS()
class UProgressSave : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	bool HasFinished() const { return Save && Save->bFinished; }
	bool HasInfinity() const { return Save && Save->bInfinity; }
	const FString& GetLastEnding() const { return Save->LastEnding; }

	// Обучение: пока игра не пройдена — включено, после первой концовки само выключается; переключатель в настройках
	// ставит его по-своему и запоминает (сразу на диск).
	bool IsTutorial() const { return !Save || (Save->bTutorialSet ? Save->bTutorial : !Save->bFinished); }
	void ToggleTutorial();

	// Концовка показана: игра пройдена, «Бесконечность» — запомнена, рейс кончился — продолжать нечего. Сразу на диск.
	void MarkEnding(const FString& EndingId);

	// Язык, выбранный в настройках. bNow — данные игры сразу перечитываются на нём (главное меню: карта открывается
	// заново). Иначе язык только запоминается: посреди вахты тексты уже разошлись по приборам и системам, поэтому
	// он включается, когда карта откроется заново, — с началом следующей вахты (ApplyLanguage), и прогресс не теряется.
	void SetLanguage(const FString& Language, bool bNow = true);
	FString GetLanguage() const;                 // выбранный язык: тот, что включён, или тот, что ждёт
	bool IsLanguagePending() const { return !PendingLanguage.IsEmpty(); }
	void ApplyLanguage();                        // перед тем как карта откроется заново

	// Настройки: читаются каждый кадр теми, кто их показывает (звук, кадр, взгляд); яркость экрана ставится здесь.
	const FGameSettings& GetSettings() const { return Save->Settings; }
	void SetSettings(const FGameSettings& Settings);

	// Устройства вывода звука, включённые сейчас в Windows: из них выбирают в настройках. Выбранное включается при запуске
	// и при смене; пропало — звучит устройство Windows по умолчанию (его включает движок), вернулось — снова выбранное.
	// Windows сменила своё по умолчанию — звук остаётся на выбранном.
	const TArray<FAudioOutputDeviceInfo>& GetOutputDevices() const { return OutputDevices; }

	// Рейс для кнопки «Продолжить»: пишется в начале каждой вахты, стирается новой игрой и концовкой.
	bool HasVoyage() const { return Save && Save->Voyage.bActive; }
	const FVoyageSave& GetVoyage() const { return Save->Voyage; }
	void SetVoyage(const FVoyageSave& Voyage);
	void ClearVoyage();

private:
	void Write();  // на диск, если прогресс не подменён ключами запуска
	// Список устройств — заново; bRepin — и звук на выбранное устройство, если оно есть.
	void RefreshOutputDevices(bool bRepin);

	UPROPERTY()
	TObjectPtr<UUnmooredSave> Save;

	TArray<FAudioOutputDeviceInfo> OutputDevices;

	FString PendingLanguage;       // язык, выбранный посреди вахты: ждёт, пока карта откроется заново
	bool bWritable = true;         // ключи -Progress, -Tutorial, -Voyage, -Ending, -Menu подменяют прогресс только в памяти
	bool bVoyageWritable = true;   // ключи кадров проверки начинают игру не с меню: рейс игрока они не трогают
};
