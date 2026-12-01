#include "Instruments/ChoiceTarget.h"

#include "Components/StaticMeshComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Engine/World.h"
#include "Game/UnmooredPlayerController.h"

namespace
{
	const FLinearColor Void(0.f, 0.f, 0.f);  // ладонь существа без модели — без света, просто тьма
}

AChoiceTarget::AChoiceTarget()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AChoiceTarget::BeginPlay()
{
	Super::BeginPlay();
	Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	SetActorLocationAndRotation(FRotator(0, Yaw, 0).Vector() * Distance + FVector(0, 0, Height), FRotator(0, Yaw, 0));
	Shape = AddShape(TEXT("Cube"), FVector::ZeroVector, Size, Void);
	if (Shape && bOutline)
	{
		// Не рисуется ни в основном проходе, ни в глубине (как карточка надписи), но пишет трафарет обводки — ShowHighlight.
		Shape->SetRenderInMainPass(false);
		Shape->SetRenderInDepthPass(false);
	}
	else if (Shape)
	{
		Shape->SetVisibility(bShapeShown);  // невидимая коробка щелчки ловит: луч курсора проверяет коллизию, а не вид
	}
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

void AChoiceTarget::Pressed()
{
	if (AUnmooredPlayerController* Player = GetWorld()->GetFirstPlayerController<AUnmooredPlayerController>())
	{
		Player->ChooseEnding(EndingId);
	}
}

void AChoiceTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bOpen = Cutscene->IsChoiceOpen();
	SetActorHiddenInGame(!bOpen);
	SetActorEnableCollision(bOpen);
}

void AChoiceTarget::ShowHighlight(EHighlight Highlight)
{
	if (!bOutline || !Shape)
	{
		Super::ShowHighlight(Highlight);
		return;
	}
	// Базовая обводка пропускает то, что не рисуется в основном проходе: у проёма её пишет сама невидимая коробка.
	Shape->SetRenderCustomDepth(Highlight != EHighlight::None);
	Shape->SetCustomDepthStencilValue(int32(Highlight));
}

EPressable AChoiceTarget::GetPressable() const
{
	return EPressable::Press;  // нажимаемой детали нет, но щелчок выбирает концовку
}
