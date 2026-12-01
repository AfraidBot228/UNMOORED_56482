#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UI/MenuFlow.h"
#include "PauseDevice.generated.h"

class ABridgePawn;
class ACabinSound;
class SPauseLcd;
class UPanelText;
class UPointLightComponent;
class UProceduralMeshComponent;
struct FLcdState;

DECLARE_DELEGATE_OneParam(FOnDeviceCommand, EMenuCommand);

// Меню паузы — старый судовой прибор в руках перед камерой: тяжёлый корпус в поцарапанной краске с резиновыми
// углами, справа зелёный монохромный ЖК, слева три резиновые кнопки: «Вернуться», «Настройки», «Выйти».
// Он настоящий, в графике игры: сетки строит код (Instruments/InstrumentParts), краску корпуса даёт скан (M_Device),
// ЖК — Slate-виджет на UPanelText, как экраны приборов рубки.
//
// Как он живёт (всё — в настоящем времени: мир под ним стоит):
//   Esc — мир замер сразу, звук мира глохнет; прибор поднимается из-под кадра, кнопки видны и работают сразу;
//   ЖК несколько мгновений пытается включиться — мерцает подсветка, по стеклу идёт мусор самопроверки;
//   включился — от него волной расходится серость: замерший мир вокруг сереет (ABridgePawn::ShowPause, M_PauseGrey);
//   на ЖК — «ПАУЗА», название вахты и монета с логотипом команды, она крутится;
//   Esc или «Вернуться» — ЖК гаснет сразу, серость стягивается обратно в прибор, он опускается; мир оживает в конце.
// У него вес и инерция: поднимается с перелётом и оседает, руки чуть дрожат, нажатая кнопка подаёт корпус назад,
// он едва поворачивается за курсором. Щелчки реле, гул ЖК и шорох руки — ACabinSound::PlayUi.
//
// Что на ЖК и что делает нажатие, решает автомат меню контроллера игрока (FMenuFlow): прибор показывает его страницу
// и передаёт ему мышь. Кнопки корпуса работают с любой страницы (FMenuFlow::PressDevice), строки настроек и
// подтверждения нажимаются прямо на стекле. Мышь прибор читает сам, каждый кадр: под паузой контроллер игрока
// не тикает. Коллизии у прибора нет — курсор сверяется с его местом в кадре лучом.
UCLASS()
class APauseDevice : public AActor
{
	GENERATED_BODY()

public:
	APauseDevice();

	virtual void Tick(float DeltaSeconds) override;

	// Автомат меню и что делать с его решениями: OnCommand — выйти в главное меню; OnChanged — настройки, язык или
	// обучение изменились; OnClosed — прибор опустился, пора снимать паузу.
	void Setup(FMenuFlow* InFlow, const FOnDeviceCommand& InOnCommand, const FSimpleDelegate& InOnChanged, const FSimpleDelegate& InOnClosed);

	// Пауза началась: прибор поднимается. WatchTitle — что написать на ЖК (название вахты или сцены нет — пусто).
	// Veil — чем закрыт мир под паузой вместо затемнения камеры и век сцены (цвет и доля в альфе).
	void Open(const FString& WatchTitle, const FLinearColor& Veil);
	// ЖК гаснет, серость стягивается, прибор опускается; в конце — OnClosed.
	void Close();
	// Прибор сразу убран: карта сейчас откроется заново (выход в главное меню).
	void Hide();

	bool IsOpen() const { return State != EState::Hidden; }
	bool IsClosing() const { return State == EState::Closing; }

	// Левая кнопка мыши (от контроллера игрока: нажатия приходят ему и под паузой).
	void MouseDown();
	void MouseUp();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	enum class EState : uint8 { Hidden, Open, Closing };

	void Build();                       // корпус, кнопки, ЖК и свет: один раз, при первой паузе
	void Place(float Up, float DeltaSeconds);  // где прибор перед камерой: Up — насколько поднят
	void ShowLcd(float Seconds);        // что на стекле: включение, страница меню, курсор над строкой
	void ReadMouse();                   // что под курсором: кнопка корпуса или строка на стекле
	void Press(int32 Button);           // кнопка корпуса нажата и отпущена над ней же
	void PressRow(int32 Row);           // строка на стекле
	void Notify(EMenuCommand Command);  // автомат что-то решил: сказать контроллеру
	void Play(uint8 Sound);             // EUiSound
	bool FindOnDevice(FVector2D& OutButtons, FVector2D& OutLcd) const;  // куда на приборе смотрит курсор

	FMenuFlow* Flow = nullptr;
	FOnDeviceCommand OnCommand;
	FSimpleDelegate OnChanged;
	FSimpleDelegate OnClosed;

	EState State = EState::Hidden;
	bool bBuilt = false;
	double OpenedAt = 0;      // настоящее время: когда прибор начали поднимать
	double ClosedAt = 0;      // и когда начали убирать
	float UpAtClose = 1;      // насколько он был поднят в этот момент
	float GreyAtClose = 0;    // и докуда дошла серость
	bool bLowering = false;   // серость стянулась, прибор пошёл вниз: звук мира возвращается
	bool bLcdOn = false;      // ЖК включился: серость пошла
	double LcdOnAt = 0;
	int32 BootTicks = 0;      // сколько щелчков реле уже прозвучало при включении
	FLinearColor Veil = FLinearColor::Transparent;
	FString WatchTitle;
	float StopAt = -1;        // ключ -PauseStop: появление прибора стоит на этой секунде (кадры проверки)
	float CloseStopAt = -1;   // ключ -PauseClose: дойдя до StopAt, прибор убирается и стоит на этой секунде ухода

	// Мышь
	int32 HoverButton = INDEX_NONE;   // кнопка корпуса под курсором
	int32 HeldButton = INDEX_NONE;    // на которой зажата кнопка мыши
	int32 HoverRow = INDEX_NONE;      // строка на стекле под курсором
	int32 HeldRow = INDEX_NONE;
	int32 DraggedRow = INDEX_NONE;    // ползунок, который тянут
	int32 SlideStep = 0;              // на каком делении ползунок: прошёл деление — щелчок
	FVector2f LcdPoint = FVector2f::ZeroVector;  // курсор в точках стекла
	bool bOverLcd = false;
#if !UE_BUILD_SHIPPING
	EMenuItem ForcedHover = EMenuItem::None;  // ключи кадров -MenuHover и -MenuHeld: кнопка или строка под курсором — без мыши
	EMenuItem ForcedHeld = EMenuItem::None;
#endif

	// Движение
	float Near = 0;                   // насколько прибор поднесён к глазам: на ЖК настройки или вопрос — читать мелкое
	float Push = 0;                   // насколько корпус подан назад нажатой кнопкой
	float PushSide = 0;               // и к какой стороне наклонён
	FVector2D Sway = FVector2D::ZeroVector;  // поворот за курсором
	TArray<float> Sink;               // по кнопке: насколько утоплена
	TArray<float> Lit;                // по кнопке: насколько горит её лампа

	UPROPERTY()
	TObjectPtr<USceneComponent> Body;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Caps;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Lamps;

	UPROPERTY()
	TArray<TObjectPtr<UPanelText>> CapTexts;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> PowerLamp;

	UPROPERTY()
	TObjectPtr<UPanelText> Glass;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> Fill;   // слабый свет на корпус: кнопки видны и в тёмной кабине

	UPROPERTY()
	TObjectPtr<UPointLightComponent> Glow;   // отсвет подсветки ЖК на корпусе

	UPROPERTY()
	TObjectPtr<ABridgePawn> View;

	UPROPERTY()
	TObjectPtr<ACabinSound> Sound;

	TSharedPtr<SPauseLcd> Lcd;
	TSharedPtr<FLcdState> Screen;     // что рисует ЖК: его заполняет прибор каждый кадр
};
