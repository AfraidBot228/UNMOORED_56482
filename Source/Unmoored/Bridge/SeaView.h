#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SeaView.generated.h"

class UPointLightComponent;
class USpotLightComponent;

// Свет у одного окна кабины: отсвет моря на откосах и слабый свет наружу. Само море, небо, мглу и туман рисует AOcean.
// Режим игры ставит по одному такому актору за каждое окно и поворачивает его к стене этого окна.
UCLASS()
class ASeaView : public AActor
{
	GENERATED_BODY()

public:
	ASeaView();

	virtual void Tick(float DeltaSeconds) override;

private:
	// Слабый свет снаружи, направленный от окна в море: в нём видно то, что подходит к стеклу.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> SeaGlow;

	// Холодный отсвет моря на откосах окна.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> WindowGlow;
};
