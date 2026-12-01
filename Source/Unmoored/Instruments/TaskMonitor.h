#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "TaskMonitor.generated.h"

class SMonitorPage;
struct FMonitorSummary;
class UPanelText;
class UProceduralMeshComponent;
class URadioSystem;
class UShipState;
class UWatchDirector;

// Насколько важна строка подсказки на мониторе: от этого её цвет и метка перед ней.
enum class EHintLevel : uint8
{
	None,    // подсказки нет
	Info,    // что делать дальше
	Warn,    // беда, которую надо исправить: туман, щиток, монстр идёт
	Danger,  // замри: монстр слушает
};

// Задача вахты на мониторе: название и сколько сделано из нужного.
struct FMonitorTask
{
	FString Name;
	int32 Done = 0;
	int32 Needed = 0;
};

// Большой монитор поста «Эфир» (модель Vintage Terminal) — все тексты вахты на одном экране:
// сверху вахта и остаток времени, под ней подсказка, что делать дальше, с меткой важности; задачи (квота) с отметками
// сделанного; ниже — сообщение: начало вахты и утреннее объявление, текст принимаемого сигнала и принятые сигналы,
// подсказки обучения, событие сцены, а после вахты — её итог таблицей (что сделано, что поднято, куда ушёл заряд).
// Сообщение печатается по буквам. Экран говорит голосом «Люминофор» (UI/InterfaceStyle) и рисуется своим виджетом.
// Щелчок по экрану подводит к нему камеру — так удобнее читать. Только читает состояние и системы.
UCLASS()
class ATaskMonitor : public APanelInstrument
{
	GENERATED_BODY()

public:
	ATaskMonitor();

	virtual void Tick(float DeltaSeconds) override;

	// Сколько раз на экране появлялось новое: сообщение, задача или подсказка (время и мигание — не новое).
	// Выросло — ACabinSound играет звук нового у монитора.
	int32 GetNewsCount() const { return NewsCount; }

protected:
	virtual void BeginPlay() override;

private:
	FString GetTime() const;                        // остаток времени вахты или слово «итог»
	FString GetHint(EHintLevel& Level) const;       // что делать дальше и насколько это важно
	TArray<FMonitorTask> GetTasks() const;
	FString GetMessage() const;
	bool IsSummaryWaiting() const;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<URadioSystem> Radio;

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UPanelText> Screen;

	TSharedPtr<SMonitorPage> Page;       // виджет экрана
	FString ShownKey;                    // что сейчас на экране: он перерисовывается, только когда это изменилось
	FString Printing;                    // сообщение, которое печатается
	TSharedPtr<FMonitorSummary> Summary; // итог оконченной вахты, снятый в её конце; пусто — вахта идёт
	double PrintedChars = 0;             // сколько букв сообщения уже напечатано
	TSet<FString> Typed;                 // сообщения этой вахты, напечатанные целиком: вернувшись на экран, они появляются сразу
	int32 TypedStarts = -1;              // для какой вахты (UShipState::GetWatchStarts) собран Typed
	FString NewsHint;                    // подсказка и задачи на экране: сменились — новое
	FString NewsTasks;
	int32 NewsCount = 0;
};

// Клавиша «ДАЛЬШЕ» на корпусе большого монитора: после выполненной вахты переходит к сцене и следующей вахте
// (AUnmooredPlayerController::ContinueWatch). Горит, пока итог ждёт игрока; в остальное время не отвечает.
UCLASS()
class AMonitorButton : public APanelInstrument
{
	GENERATED_BODY()

public:
	AMonitorButton();

	virtual void Pressed() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	bool IsReady() const;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Cap;

	UPROPERTY()
	TObjectPtr<UPanelText> Label;

	FString ShownLabel;
};
