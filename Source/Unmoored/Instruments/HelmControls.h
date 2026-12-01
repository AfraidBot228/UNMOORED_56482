#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "HelmControls.generated.h"

class UPanelText;
class UProceduralMeshComponent;
class UShipState;
class UStaticMeshComponent;
class UWatchDirector;

// Ручка курса на посту «Курс», справа от экрана: рифлёная, с меткой, вокруг неё — неподвижная шкала через 30°. Курсор
// водит по кругу вокруг её оси, как ручку лебёдки: градус ручки — градус курса (метка вверх по панели — 000°), заданный
// курс на экране курса идёт вместе с ней (UWatchDirector::TurnCourseDial). Только передаёт ввод и показывает.
UCLASS()
class ACourseDial : public APanelInstrument
{
	GENERATED_BODY()

public:
	ACourseDial();

	virtual void Dragged(const FVector2D& Delta) override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	// Ось ручки: поворачивается вокруг Z панели (к игроку).
	UPROPERTY()
	TObjectPtr<USceneComponent> Pivot;
};

// Кнопка «Принять» под ручкой курса: идти курсом точки, на который села ручка (UWatchDirector::AcceptCourse).
// Тёмная — ручка не на известном курсе, принять нечего. Янтарная — можно нажать. Зелёная — ручка на текущем курсе.
UCLASS()
class ACourseAccept : public APanelInstrument
{
	GENERATED_BODY()

public:
	ACourseAccept();

	virtual void Pressed() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Button;  // колпачок кнопки
};

// Прогресс пути на посту «Курс», справа сверху: подпись с процентом и полоска. В погоню кракена (последняя ночь) под ней —
// шкала расстояния до кракена: полная — он далеко позади, пустеет, пока судно стоит.
// Полоска пути зелёная — судно идёт, янтарная — стоит.
UCLASS()
class APathGauge : public APanelInstrument
{
	GENERATED_BODY()

public:
	APathGauge();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> PathBar;

	// Шкала кракена: показана только в погоню.
	UPROPERTY()
	TObjectPtr<USceneComponent> WhaleRoot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> WhaleBar;

	UPROPERTY()
	TObjectPtr<UPanelText> WhaleLabel;

	int32 ShownGap = -1;
};

// Кнопка «Отбой»: квота дня выполнена — день можно закончить. Тёмная — рано или ночь, янтарная — можно нажать.
UCLASS()
class ARestButton : public APanelInstrument
{
	GENERATED_BODY()

public:
	ARestButton();

	virtual void Pressed() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Button;  // колпачок кнопки
};
