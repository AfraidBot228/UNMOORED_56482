#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "Radio/RadioSystem.h"
#include "RadioScreens.generated.h"

enum class EProgressTone : uint8;
class UPanelText;
class SProgressScreen;
class STuningScreen;

// Большой монитор поста «Эфир» стоит на панели, но повёрнут к глазам игрока (панель наклонена от него, экран в её
// плоскости читался бы под углом). Face — оси экрана: X вверх по экрану, Y вправо, Z к игроку; ноль — середина нижней
// кромки переда модели, она стоит на панели в точке Foot. Корпус ниже этой кромки уходит в стол — экран как будто врезан в пульт.
USceneComponent* AddScreenFace(AActor* Owner, const FVector& Foot);

// Модель с Sketchfab (README.md, Tools/import_bridge_models.py) в осях Face: перед модели — к игроку, ноль — середина
// нижней кромки переда. Коллизии и тени нет. Модели нет в проекте — nullptr и строка в логе: прибор работает и без неё.
UStaticMeshComponent* AddScreenModel(AActor* Owner, USceneComponent* Face, const TCHAR* Path, double Scale);

// Экран ручки приёмника — над своей ручкой (длина волны слева, амплитуда справа), повёрнут к глазам игрока, как большой
// монитор; окно над столом он не закрывает. Позади бледно нарисована волна-цель, поверх — волна ручки. Длина волны не та — волна ручки
// длиннее или короче цели (совпадают они посередине экрана и расходятся к краям), цель видна, только пока сигнал слышно,
// и тем ярче, чем он ближе. Амплитуда не та — волна ручки выше или ниже цели, выше края — срезается; цель амплитуды
// видна всегда. Ручка на цели — волна ложится на цель, светится ярче, в углу «СОВПАДАЕТ». Срыв приёма — вспышка
// янтарём. Цель длины волны сейчас сдвинется — позади янтарный призрак (туда она уйдёт) и пульсирует «СДВИГ» со
// стрелками, куда вести ручку. В эфире больше нечего ловить — на обоих экранах помехи без цели и «ЭФИР ПУСТ».
// Обесточенный приёмник — экран погас. Только читает URadioSystem.
UCLASS()
class ATuningScreen : public APanelInstrument
{
	GENERATED_BODY()

public:
	ATuningScreen();

	// Чью волну показывает экран. Режим игры задаёт это до BeginPlay.
	ERadioKnob Knob = ERadioKnob::Wave;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<URadioSystem> Radio;

	UPROPERTY()
	TObjectPtr<UPanelText> Screen;

	TSharedPtr<STuningScreen> Trace;
	double Phase = 0;   // обе волны медленно бегут вбок, в периодах
	double Time = 0;    // настоящее время экрана
	double DrawnAt = -1000;
	double BrokenAt = -1000;
};

// Монитор приёма — плоский экран между ручками: круг из 24 знакомест заполняется по мере расшифровки, в нём проценты,
// под ним строка состояния приёмника и взятый пеленг. Срыв — строка состояния красная.
UCLASS()
class AProgressMonitor : public APanelInstrument
{
	GENERATED_BODY()

public:
	AProgressMonitor();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	FString GetStatusLine() const;
	static EProgressTone GetTone(ERadioStatus State, bool bBroken);  // каким цветом писать строку состояния

	UPROPERTY()
	TObjectPtr<URadioSystem> Radio;

	UPROPERTY()
	TObjectPtr<UPanelText> Screen;

	TSharedPtr<SProgressScreen> Pie;
	double BrokenAt = -1000;
};
