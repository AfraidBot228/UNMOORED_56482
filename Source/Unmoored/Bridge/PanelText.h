#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "Fonts/SlateFontInfo.h"
#include "PanelText.generated.h"

class STextBlock;
class UProceduralMeshComponent;
class UStaticMeshComponent;

// Латунная пластинка с гравировкой — так подписаны приборы: название не светится, а выбито на металле.
enum class EPlate : uint8
{
	Regular,  // название прибора: высота 2,2 см, прописная буква — 1 см
	Small,    // подпись ручки или тумблера: 1,8 см и 0,84 см
	Tiny,     // самые тесные места: 1,6 см и 0,7 см
	Title,    // шильдик поста: 5,4 см и 1,8 см, по краю врезана линия
};

// Как надпись стоит в своём прямоугольнике: по середине (подпись, показание) или от левого верхнего угла (лист с текстом).
enum class ETextPlace : uint8
{
	Center,
	TopLeft,
};

// Надпись на приборной панели. В шрифте UTextRenderComponent нет кириллицы, поэтому текст рисует
// Slate-виджет шрифтом интерфейса (UI/InterfaceStyle), а компонент показывает его на плоскости панели.
UCLASS()
class UPanelText : public UWidgetComponent
{
	GENERATED_BODY()

public:
	// Создаёт надпись в координатах панели. Size — сантиметры: X вверх по панели (высота), Y вправо (ширина).
	// Кегль шрифта — в точках текстуры надписи: их 24 на сантиметр панели.
	static UPanelText* Add(AActor* Owner, USceneComponent* Parent, const FVector& Center, const FVector2D& Size,
		const FSlateFontInfo& Font, const FLinearColor& Color, ETextPlace Place = ETextPlace::Center);

	// Латунная пластинка с гравировкой. Center — середина пластинки на поверхности, где она лежит (низ пластинки).
	// Ширину пластинка берёт по тексту, поэтому на обоих языках поля у неё одинаковые. RoomCm — сколько места по ширине
	// у неё есть (подложка прибора без полей, полоса между подложками): не уместилась — в логе предупреждение.
	static UPanelText* AddPlate(AActor* Owner, USceneComponent* Parent, const FVector& Center, EPlate Kind, double RoomCm);

	// То же для своего Slate-виджета: экран прибора (волны ручек, диаграмма приёма). Перерисовывается по RequestRedraw.
	// Rotation — поворот экрана относительно осей панели (экран, повёрнутый к игроку).
	// PixelsPerCm — чёткость: столько точек текстуры приходится на сантиметр.
	static UPanelText* AddWidget(AActor* Owner, USceneComponent* Parent, const FVector& Center, const FVector2D& Size,
		TSharedRef<SWidget> Widget, const FRotator& Rotation = FRotator::ZeroRotator, double PixelsPerCm = 12.0);

	void SetText(const FString& Text);

	// Пластинка следит за сменой дня и ночи: ночью её гравировка светится.
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Показать или спрятать надпись вместе с её пластинкой.
	void SetShown(bool bNewShown);

	// Гравировка этой пластинки ночью не светится: у прибора паузы свой свет, читать её можно и так.
	void KeepDark() { bKeepDark = true; }

	// Ширина пластинки с этим текстом, см: по ней проверяется, что надпись умещается на своём месте.
	static double GetPlateWidth(EPlate Kind, const FString& Text);

	// Экран прибора (виджет AddWidget) дышит яркостью, как кинескоп; ночью заметнее (ScreenShimmer в Bridge/Ambient).
	// У каждого экрана своё дыхание.
	void ShimmerAsScreen();

	// Яркость экрана Screen сейчас: тинт виджета, без перерисовки его текстуры. Phase — сдвиг дыхания этого экрана, с.
	// Так же дышит экран курса — свой UWidgetComponent (ACourseScreen).
	static void Shimmer(UWidgetComponent* Screen, float Phase);

private:
	void FitPlate(const FString& Text);  // пластинка и текстура надписи — по ширине текста

	TSharedPtr<STextBlock> TextBlock;
	bool bScreen = false;     // экран прибора: дышит яркостью
	float ShimmerPhase = 0;
	bool bShown = true;
	float Glow = 0;        // насколько светится гравировка пластинки: 0 — день, 1 — ночь
	float ShownGlow = -1;  // с каким свечением надпись нарисована сейчас

	// Только у пластинки: её вид, место и детали.
	bool bPlate = false;
	bool bKeepDark = false;
	EPlate Kind = EPlate::Regular;
	FVector PlateCenter = FVector::ZeroVector;
	double RoomCm = 0;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> PlatePart;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> RulePart;  // врезанная линия шильдика

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> StencilCard;
};
