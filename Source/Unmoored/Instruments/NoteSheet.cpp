#include "Instruments/NoteSheet.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Components/StaticMeshComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Engine/World.h"
#include "Note/NoteSystem.h"
#include "UI/InterfaceStyle.h"

namespace
{
	// Листок на посту «Курс» между колонкой заряда и подложкой хода: X — вверх по панели, Y — вправо.
	const FVector2D PaperCenter(22, -34);
	const FVector2D PaperSize(37, 25);
	const FLinearColor PaperColor(0.80f, 0.75f, 0.62f);
	const FLinearColor InkColor(0.08f, 0.07f, 0.06f);
	// Записка написана рукой героя — тем же почерком, что его реплика в финале. Кегль — в точках текстуры (24 на сантиметр).
	const float TitleFontPixels = 50.f;
	const float LineFontPixels = 34.f;
	const double TitleX = 37.5;
	const double FirstLineX = 31.5;
	const double LineStepX = -5.8;     // строка на шаг, в две строки текста
	const FVector2D LineSize(5.2, 23);
	const FLinearColor LockColor(0.12f, 0.10f, 0.08f);

	// Дверь: тонкая пластина вплотную к полотну (оно начинается в 185,5 см от игрока), за засовом (ADoorBolt, до 185 см):
	// щелчок по засову ловит он, по остальной двери — пластина. Их коллизии не пересекаются.
	const float DoorYaw = 180.f;
	const float DoorDistanceCm = 185.25f;
	const float DoorHeightCm = 105.f;
	const FVector DoorSize(0.4, 80, 185);
}

ANoteSheet::ANoteSheet()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ANoteSheet::BeginPlay()
{
	Super::BeginPlay();
	Note = GetWorld()->GetSubsystem<UNoteSystem>();

	AddShape(TEXT("Cube"), FVector(PaperCenter.X, PaperCenter.Y, 0.6), FVector(PaperSize.X, PaperSize.Y, 0.2), PaperColor);
	Title = AddText(FVector(TitleX, PaperCenter.Y, 0.8), FVector2D(5, PaperSize.Y - 2), GetFont(EFont::Hand, TitleFontPixels), InkColor);
	for (int32 Index = 0; Index < Note->GetNote().Steps.Num(); ++Index)
	{
		const double X = FirstLineX + LineStepX * Index;
		UPanelText* Line = UPanelText::Add(this, RootComponent, FVector(X, PaperCenter.Y, 0.8), LineSize, GetFont(EFont::Hand, LineFontPixels), InkColor, ETextPlace::TopLeft);
		Line->SetText(Note->GetNote().Steps[Index].Text);
		Lines.Add(Line);
		Strikes.Add(AddShape(TEXT("Cube"), FVector(X, PaperCenter.Y, 0.9), FVector(0.35, LineSize.Y, 0.1), InkColor));
	}

	// Замок: дужка из трёх планок и корпус.
	const double LockX = 24;
	Lock.Add(AddShape(TEXT("Cube"), FVector(LockX, PaperCenter.Y, 0.9), FVector(7, 9, 0.3), LockColor));
	Lock.Add(AddShape(TEXT("Cube"), FVector(LockX + 5.5, PaperCenter.Y - 3, 0.9), FVector(5, 1.2, 0.3), LockColor));
	Lock.Add(AddShape(TEXT("Cube"), FVector(LockX + 5.5, PaperCenter.Y + 3, 0.9), FVector(5, 1.2, 0.3), LockColor));
	Lock.Add(AddShape(TEXT("Cube"), FVector(LockX + 8, PaperCenter.Y, 0.9), FVector(1.2, 7.2, 0.3), LockColor));
}

void ANoteSheet::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bShown = Note->IsShown();
	SetActorHiddenInGame(!bShown);
	SetActorEnableCollision(bShown);  // спрятанный лист не ловит щелчки (и не подводит к себе камеру)
	if (!bShown)
	{
		return;
	}
	const bool bList = Note->IsListUnlocked();
	const FString& TitleText = bList ? Note->GetNote().Title : Note->GetNote().Locked;
	if (TitleText != ShownTitle)
	{
		ShownTitle = TitleText;
		Title->SetText(TitleText);
	}
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		Lines[Index]->SetVisibility(bList);
		Strikes[Index]->SetVisibility(bList && Index < Note->GetDoneCount());
	}
	for (UStaticMeshComponent* Part : Lock)
	{
		Part->SetVisibility(!bList);
	}
}

ADoorKnocker::ADoorKnocker()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ADoorKnocker::BeginPlay()
{
	Super::BeginPlay();
	Note = GetWorld()->GetSubsystem<UNoteSystem>();
	SetActorLocationAndRotation(FRotator(0, DoorYaw, 0).Vector() * DoorDistanceCm + FVector(0, 0, DoorHeightCm), FRotator(0, DoorYaw, 0));
	PressPart = AddShape(TEXT("Cube"), FVector::ZeroVector, DoorSize, InkColor);  // нажатие щёлкает, как у кнопки
	SetActorHiddenInGame(true);  // пластины не видно: стучат по самой двери
}

void ADoorKnocker::Pressed()
{
	Note->Knock();
}

void ADoorKnocker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Выбор в финале ловит проём сам; в открытую дверь (задача 34) не стучат.
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	SetActorEnableCollision(!Cutscene->IsChoiceOpen() && !Cutscene->IsDoorAjar());
}
