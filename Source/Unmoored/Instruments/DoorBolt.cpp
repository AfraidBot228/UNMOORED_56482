#include "Instruments/DoorBolt.h"

#include "Bridge/BridgeShapes.h"
#include "Components/StaticMeshComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Monster/MonsterSystem.h"

namespace
{
	// Засов (от игрока — назад, к двери): брусок 102 см в скобах на высоте 128 см перед полотном, вплотную к нему
	// (полотно начинается в 185,5 см). Ход — 100 см влево: весь ход — засов целиком ушёл из проёма и из скобы на полотне.
	// Концы выходят из скоб (Y ±47, BridgeParts) на полсантиметра и не достают до коробки выключателя справа.
	const float DoorYaw = 180.f;
	const float BarDistanceCm = 183.f;
	const float BarHeightCm = 128.f;
	const FVector BarSize(4, 102, 7);
	const float TravelCm = 100.f;
	const FLinearColor Iron(0.035f, 0.035f, 0.035f);

	// Рывок: дверь подаётся наружу на ShudderCm и тянет засов за собой (скоба на полотне), за ShudderSeconds оба встают
	// на место; пока он тянет её перед рывком (идёт кольцо) — до доли WindupShare.
	const float ShudderCm = 1.2f;
	const float ShudderSeconds = 0.3f;
	const float WindupShare = 0.3f;
}

ADoorBolt::ADoorBolt()
{
	PrimaryActorTick.bCanEverTick = true;
}

float ADoorBolt::GetShudderCm(const UMonsterSystem& Monster)
{
	if (!Monster.IsBanging())
	{
		return 0;
	}
	const float Strike = FMath::Max(1.f - Monster.GetSinceStrike() / ShudderSeconds, 0.f);
	return ShudderCm * FMath::Max(Strike * Strike, WindupShare * Monster.GetStrain());
}

void ADoorBolt::BeginPlay()
{
	Super::BeginPlay();
	Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	SetActorLocationAndRotation(FRotator(0, DoorYaw, 0).Vector() * BarDistanceCm + FVector(0, 0, BarHeightCm), FRotator(0, DoorYaw, 0));
	Bar = AddShape(TEXT("Cube"), FVector::ZeroVector, BarSize, Iron);
	if (Bar)
	{
		Bar->SetCastShadow(true);  // засов крупный: его тень на полотне видна
		ApplySurface(Bar, TEXT("DoorBar"), GetGameInstance()->GetSubsystem<UGameData>()->GetSurfaces());
	}
}

void ADoorBolt::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Bar)
	{
		return;
	}
	// Дверь, которая оказалась открытой (задача 34), — засов отодвинут весь: иначе он висел бы поперёк пустого проёма.
	const float Share = Cutscene->IsDoorAjar() ? 1.f : FMath::Max(Cutscene->GetBoltShare(), Monster->GetBoltShare());
	const float Shudder = GetShudderCm(*Monster);
	Bar->SetRelativeLocation(FVector(Shudder, -TravelCm * Share, 0));  // X — от игрока к двери
}
