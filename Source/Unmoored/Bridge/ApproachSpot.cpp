#include "Bridge/ApproachSpot.h"

#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"

bool UApproachSpot::IsTrigger(const FHitResult& Hit) const
{
	return (Hit.GetComponent() && Parts.Contains(Hit.GetComponent())) || (Hit.GetActor() && Actors.Contains(Hit.GetActor()));
}

UApproachSpot* UApproachSpot::Add(AActor* Owner, USceneComponent* Parent, const FVector& Location, const FRotator& Rotation, const FVector& EyeOffset)
{
	UApproachSpot* Spot = NewObject<UApproachSpot>(Owner);
	Spot->SetupAttachment(Parent);
	Spot->SetRelativeLocationAndRotation(Location, Rotation);
	Spot->Eye = EyeOffset;
	Spot->RegisterComponent();
	return Spot;
}
