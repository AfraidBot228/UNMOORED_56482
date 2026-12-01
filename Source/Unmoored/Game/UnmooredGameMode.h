#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "UnmooredGameMode.generated.h"

// Режим игры: назначает пешку и контроллер, передаёт системам данные и состояние,
// ставит рубку и приборы на пустую карту Bridge.
UCLASS()
class AUnmooredGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AUnmooredGameMode();

	virtual void StartPlay() override;
};
