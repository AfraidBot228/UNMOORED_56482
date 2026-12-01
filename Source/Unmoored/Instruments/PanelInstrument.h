#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "PanelInstrument.generated.h"

enum class EPlate : uint8;
struct FSlateFontInfo;
class UPanelText;
struct FBalanceData;
struct FLabelData;
class UStaticMeshComponent;

// Что сейчас даст щелчок по прибору: по этому контроллер выбирает подсветку под курсором и форму курсора.
enum class EPressable : uint8
{
	No,      // прибор только показывает: часы, шкалы, лента
	Locked,  // нажать можно, но сейчас прибор не ответит: тусклая обводка, щелчок — вспышка ошибки
	Press,   // кнопка, тумблер, рычаг: курсор-рука
	Drag,    // ручку тянут: открытая ладонь, пока тянут — сжатая
};

// Подпись детали под курсором (UI/TipLabel): что это, что она даёт и установлена ли.
struct FTip
{
	FString Title;
	FString Text;
	FString State;            // «установлено» или «поднято — установи…»
	bool bInstalled = false;
	bool bElectronic = true;  // каким голосом написана подпись: «Люминофор» или «Лоция»
};

// Число в трафарете под обведёнными деталями: его цвет выбирает материал M_Highlight (те же числа — в Tools/create_materials.py).
// 1 занят надписями (UPanelText).
enum class EHighlight : uint8
{
	None = 0,
	Press = 2,   // под курсором, можно нажать
	Locked = 3,  // под курсором, сейчас нельзя; или щелчок не прошёл
	Guide = 4,   // подсказка, куда идти
};

// Прибор на приборной панели. Прибор только показывает состояние и передаёт ввод системам:
// игровой логики и игровых чисел в приборах нет.
//
// Режим игры прикрепляет прибор к ABridgeRoom::GetPanelRoot(), поэтому все координаты внутри прибора —
// координаты панели в сантиметрах: X — вверх по панели, Y — вправо, Z — к игроку.
UCLASS(Abstract)
class APanelInstrument : public AActor
{
	GENERATED_BODY()

public:
	APanelInstrument();

	// Ввод мышью «нажал, тянет, отпустил». Контроллер игрока зовёт эти методы у прибора, на котором нажали
	// левую кнопку. Delta — сдвиг курсора с прошлого кадра в долях ширины экрана: X — вправо, Y — вниз.
	virtual void Pressed() {}
	virtual void Dragged(const FVector2D& Delta) {}
	virtual void Released() {}

	// Отклик на щелчок: деталь, которая нажимается, утапливается и возвращается. Контроллер зовёт это рядом с Pressed и Released.
	// false — у прибора такой детали нет (ручку настройки тянут, а не нажимают), щёлкать нечему.
	bool ShowPress(bool bDown);

	// По умолчанию прибор с нажимаемой деталью (PressPart) нажимается всегда, без неё — только показывает.
	// Прибор, который бывает недоступен, говорит это сам — тем же условием, что гасит его цвет.
	virtual EPressable GetPressable() const { return PressPart ? EPressable::Press : EPressable::No; }

	// Электронный ли прибор. От этого голос его отклика (UI/InterfaceStyle): электронное обводится и подписывается
	// «Люминофором», механическое и живое — рычаги, ящик, дверь, записка, рука существа — «Лоцией».
	virtual bool IsElectronic() const { return true; }

	// Подпись под курсором. Cursor — курсор в точках окна игрока Player. false — подписывать нечего.
	virtual bool GetTip(const APlayerController& Player, const FVector2D& Cursor, FTip& Tip) const { return false; }

	// Обвести видимые детали прибора: нажимаемую часть и детали в HighlightReachCm от неё (look.json), без PressPart — все.
	// Работает с любыми сетками прибора; надписи и карточки под ними не трогает. EHighlight::None — снять обводку.
	virtual void ShowHighlight(EHighlight Highlight);

protected:
	// Данные игры из Content/Data: числа баланса и надписи.
	const FBalanceData& GetBalance() const;
	const FLabelData& GetLabels() const;

	// Фигура движка (Cube, Cylinder) без тени. Parent нужен, только если деталь двигается вместе с другой.
	UStaticMeshComponent* AddShape(const TCHAR* Shape, const FVector& Center, const FVector& Size, const FLinearColor& Color, USceneComponent* Parent = nullptr);

	// Надпись. Size — сантиметры: X — высота, Y — ширина. Кегль шрифта — в точках текстуры (24 на сантиметр).
	UPanelText* AddText(const FVector& Center, const FVector2D& Size, const FSlateFontInfo& Font, const FLinearColor& Color);  // по середине прямоугольника

	// Латунная пластинка с гравировкой: Center — её середина на поверхности, RoomCm — сколько места у неё по ширине.
	UPanelText* AddPlate(const FVector& Center, EPlate Kind, double RoomCm);

	// Подпись детали FindId из upgrades.json: её название, что она даёт, установлена ли. false — детали нет или она не поднята.
	bool FillPartTip(const FString& FindId, FTip& Tip) const;

	// Кнопка или рычажок прибора: утапливается при нажатии. Пусто — прибор не нажимается.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> PressPart;

private:
	FVector PressScale = FVector::OneVector;  // размер детали до нажатия
	FTimerHandle PressTimer;
};
