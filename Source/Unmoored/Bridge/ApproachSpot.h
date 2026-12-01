#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "ApproachSpot.generated.h"

class UPrimitiveComponent;

// Точка подхода камеры к предмету: двери, иллюминатору, выключателю, щитку под столом, монитору, записке, ящику.
// Сама точка стоит на предмете. Eye — куда встаёт глаз, Look — куда он смотрит (оба в осях точки).
// Щелчок по детали из Parts или по актору из Actors подводит камеру (ABridgePawn::Approach). Пока камера у предмета,
// щелчки — обычные щелчки по приборам; мимо — ничего. Назад камеру возвращает полоса выхода внизу кадра (SExitStrip).
UCLASS()
class UApproachSpot : public USceneComponent
{
	GENERATED_BODY()

public:
	FVector Eye = FVector(0, 0, 40);
	FVector Look = FVector::ZeroVector;
	bool bElectronic = false;  // предмет электронный (выключатель, щиток, монитор): обводка под курсором — «Люминофор»

	UPROPERTY()
	TArray<TObjectPtr<UPrimitiveComponent>> Parts;

	UPROPERTY()
	TArray<TObjectPtr<AActor>> Actors;

	// Щелчок попал в предмет этой точки.
	bool IsTrigger(const FHitResult& Hit) const;

	FVector GetEyeLocation() const { return GetComponentTransform().TransformPosition(Eye); }
	FVector GetLookLocation() const { return GetComponentTransform().TransformPosition(Look); }

	// Новая точка на детали Parent: Location — середина предмета в осях Parent.
	static UApproachSpot* Add(AActor* Owner, USceneComponent* Parent, const FVector& Location, const FRotator& Rotation, const FVector& EyeOffset);
};
