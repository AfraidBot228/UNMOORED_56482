#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "InventoryBox.generated.h"

class UApproachSpot;
class UProceduralMeshComponent;
class UShipState;
class UStaticMeshComponent;

// Пост «Инвентарь»: рычаг и большой ящик на две трети стола (подложки PadLever и PadBox).
// Рычаг вверх — ящик выезжает из стола по направляющим и распахивает створку к стене (от двери и прохода): видны ячейки,
// в каждой — своя вещь, если она поднята (UShipState::GetFinds): детали, меняющие ночь, и вещи из прошлого.
// У ячейки детали — лампа: янтарная — деталь поднята и ждёт установки, зелёная — установлена (её в ящике уже нет:
// она вошла в гнездо у двери). Рычаг вниз — створка закрывается, ящик уходит в стол. Открыт ящик или нет, игре не важно.
// К открытому ящику можно подойти (точка подхода сверху), а вещь — рассмотреть: щелчок подносит её к глазам, мышь её
// вертит, рядом — название и подпись из items.json. Положить обратно — полосой выхода или щелчком мимо вещи
// (решает контроллер игрока). Камера ушла от ящика — вещь ложится на место сама.
UCLASS()
class AInventoryBox : public APanelInstrument
{
	GENERATED_BODY()

public:
	AInventoryBox();

	virtual bool IsElectronic() const override { return false; }  // рычаг и ящик — механика

	virtual void Pressed() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

	// Подпись вещи в открытом ящике: над какой деталью курсор — та и подписана.
	virtual bool GetTip(const APlayerController& Player, const FVector2D& Cursor, FTip& Tip) const override;

	// Ход ящика: 0 — в столе, 1 — выехал, 2 — створка распахнута. По нему звук: защёлка и скрип.
	float GetMotion() const { return Motion; }

	// Точка подхода камеры к открытому ящику.
	UApproachSpot* GetSpot() const { return Spot; }

	// Осмотр вещи. Вещь — номер ячейки: FindItem — поднятая вещь на кадре под курсором (Cursor — точки окна Player)
	// или по её Id (как в items.json), INDEX_NONE — такой нет. Inspect — поднести к глазам, Turn — повернуть
	// (сдвиг мыши в долях ширины кадра), PutBack — положить на место. ShowItemHighlight — обвести вещь под курсором.
	int32 FindItem(const APlayerController& Player, const FVector2D& Cursor) const;
	int32 FindItem(const FString& Id) const;
	void Inspect(int32 Item);
	void Turn(const FVector2D& Delta);
	void PutBack() { bHolding = false; }
	bool IsInspecting() const { return IsHeld() && IsCameraHere(); }

	// Деталь, которая ждёт установки, можно унести от ящика: камера уходит (полоса выхода), а деталь остаётся в руке —
	// внизу слева в кадре. Plug — вставить её в гнездо (AUpgradeSocket): из руки она идёт к устью Mouth, уменьшается
	// до него, входит по оси Inward, поворачиваясь, и растворяется; вошла — установлена (UUpgradeSystem::Install),
	// а в ящике её больше нет. Сцена между вахтами или закрытый ящик — деталь сама ложится на место.
	bool IsHoldingPart() const;                       // в руках такая деталь: у глаз или унесена
	bool IsCarrying() const { return IsHeld() && !IsCameraHere(); }
	bool IsPlugging() const { return bPlugging; }
	void Plug(const FVector& Mouth, const FVector& Inward);
	float GetPlugShare() const { return PlugShare; }  // ход вставки: 0 — деталь ещё в руке, 1 — вошла
	int32 GetPlugCount() const { return PlugCount; }  // сколько раз деталь села в гнездо: для звука
	int32 GetPlugsDone() const { return PlugsDone; }  // сколько деталей вошло целиком
	FVector GetPlugMouth() const { return PlugMouth; }
	bool IsOverHeld(const APlayerController& Player, const FVector2D& Cursor) const;
	void ShowItemHighlight(int32 Item);

	// Подпись вещи у глаз: название и описание из items.json, у детали — ещё установлена ли. false — подписывать нечего.
	bool GetHeldTip(FTip& Tip) const;

protected:
	virtual void BeginPlay() override;

private:
	// Ячейка: какая вещь в ней лежит и по какой строке находок она узнаётся.
	struct FCell
	{
		FString Text;  // FindText точки в watches.json: так же записана находка в UShipState
		FString FindId;
		FString Id;    // запись в items.json: FindId детали или Id точки вещи из прошлого
		USceneComponent* Item = nullptr;            // детали ящика: ими владеет актор
		UProceduralMeshComponent* Lamp = nullptr;  // только у деталей
		FTransform Rest;                           // место вещи в ячейке (в осях нутра ящика)
	};

	// Вещь на кадре: середина и радиус её очертаний на экране Player. false — вещь не видна.
	bool GetItemOnScreen(const APlayerController& Player, const FCell& Cell, FVector2D& Middle, double& Radius) const;
	FBoxSphereBounds GetItemBounds(const FCell& Cell) const;
	void HoldItem(float Delta);  // вещь в руках: у глаз или на пути к ним и обратно
	void PlugItem(float Delta);  // деталь входит в гнездо
	void DropItem();             // вещь — сразу в свою ячейку, руки пусты
	bool IsHeld() const { return Held != INDEX_NONE && bHolding && !bPlugging; }
	bool IsCameraHere() const;
	bool IsWaiting(const FCell& Cell) const;  // деталь поднята, но не установлена
	bool IsInBox(const FCell& Cell) const;    // вещь поднята и не ушла в гнездо

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BoxHit;  // невидимая коробка над открытым ящиком: ловит щелчок подхода

	UPROPERTY()
	TObjectPtr<UApproachSpot> Spot;

	int32 Held = INDEX_NONE;            // вещь в руках
	bool bHolding = false;              // false — вещь возвращается в ячейку
	float HoldShare = 0;                // 0 — в ячейке, 1 — у глаз
	FQuat HeldFacing = FQuat::Identity; // как вещь была повёрнута к камере, когда её взяли
	FQuat HeldTurn = FQuat::Identity;   // как её с тех пор повернули мышью (в осях камеры)
	FVector HeldCenter = FVector::ZeroVector;  // середина вещи в её осях: вокруг неё она вертится
	double HeldRadius = 0;
	float CarryShare = 0;               // 0 — вещь у глаз у ящика, 1 — деталь унесена в руке

	bool bPlugging = false;
	float PlugShare = 0;
	FVector PlugFrom = FVector::ZeroVector;  // откуда деталь пошла в гнездо: её середина,
	FQuat PlugTurn = FQuat::Identity;        // поворот
	double PlugScale = 1;                    // и масштаб
	FVector PlugMouth = FVector::ZeroVector;
	FVector PlugInward = FVector::ForwardVector;
	int32 PlugCount = 0;
	int32 PlugsDone = 0;

	UPROPERTY()
	TObjectPtr<class UPointLightComponent> HandLight;  // свой свет вещи в руках (канал освещения 2), горит, пока её держат
	int32 Highlighted = INDEX_NONE;

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Handle;  // невидимая рукоять рычага: ловит щелчок, это PressPart

	UPROPERTY()
	TObjectPtr<USceneComponent> LeverPivot;

	UPROPERTY()
	TObjectPtr<USceneComponent> Lift;  // сам ящик: ездит вдоль Z панели

	UPROPERTY()
	TObjectPtr<USceneComponent> LidHinge;  // ось створки у дальней кромки

	UPROPERTY()
	TObjectPtr<USceneComponent> Contents;  // стенки, ячейки и вещи: видны, только пока ящик не в столе

	bool bContentsShown = true;  // так первый кадр спрячет нутро закрытого ящика

	TArray<FCell> Cells;
	bool bOpen = false;
	float Motion = 0;
	double LeverAngle = 0;
};
