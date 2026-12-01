#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "CourseScreen.generated.h"

class SCourseScope;
class UShipState;
class UWatchDirector;
class UWidgetComponent;

// Экран курса и сигнала по центру поста «Курс», во всю высоту панели, заподлицо с ней: зелёный люминофор, как у старого
// радара. Картушка компаса (север вверху), нос судна — яркая стрелка, медленный луч развёртки. По кругу — курсы вахты:
// объявленный утром (треугольник) и пеленги принятых сигналов (кружок и пунктир от центра); принятый курс — зелёный
// залитый треугольник, принят только что — от него расходится круг. Ручка курса (ACourseDial) — янтарный треугольник,
// он идёт вместе с ней; сел на курс точки — залит, а справа мигает «жми «Принять»». Справа — курс носа крупно, градусы
// ручки, в тумане ещё снос: нос рыскает, пеленги дрожат, по экрану идёт рябь; туман сбил курс — мигает «курс потерян».
//
// Рисует Slate-виджет (SCourseScope) в текстуру компонента виджета — живой экран без своих ассетов. Под экраном,
// как под надписями, карточка трафарета 1: постобработка PSX его не укрупняет. Только показывает.
UCLASS()
class ACourseScreen : public APanelInstrument
{
	GENERATED_BODY()

public:
	ACourseScreen();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<UWidgetComponent> Screen;

	TSharedPtr<SCourseScope> Scope;
	float Heading = 0;  // куда смотрит нос на экране: на ходу доворачивает к выбранному курсу
	FString TakenCourse;  // принятый курс, который экран уже видел: сменился — от метки расходится круг
	float TakenLeft = 0;
};
