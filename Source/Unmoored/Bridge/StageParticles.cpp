#include "Bridge/StageParticles.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/Ocean.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// Вид частиц: цвет (яркий светится сам — так устроен M_Shape), размер, сколько в секунду при густоте 1, разлёт вбок,
	// скорость вверх, сила тяжести, жизнь, область, откуда вылетают (полуразмеры), вытянутость по вертикали (капля);
	// снаружи их может сносить ветром (WindCmPerSecond) и вертеть (SpinDegreesPerSecond).
	struct FParticleKind
	{
		const TCHAR* Name;
		FLinearColor Color;
		float SizeCm;
		float PerSecond;
		float SpreadCmPerSecond;
		float UpMin;
		float UpMax;
		float Gravity;
		float LifeSeconds;
		FVector Area;
		float Stretch;
		bool bMist;
		float WindCmPerSecond = 0;
		float SpinDegreesPerSecond = 0;
		float Roughness = -1;  // меньше нуля — как у M_Shape
	};
	const FParticleKind Kinds[] = {
		// Искры короткого замыкания: жёлто-оранжевые, светятся, разлетаются и гаснут за полсекунды.
		{ TEXT("sparks"), FLinearColor(1.f, 0.55f, 0.15f), 0.7f, 70.f, 160.f, 40.f, 220.f, 980.f, 0.5f, FVector(2), 1.f, false },
		// Пыль и ржавая труха с потолка от удара: медленно оседает.
		{ TEXT("dust"), FLinearColor(0.20f, 0.18f, 0.15f), 0.8f, 50.f, 10.f, -20.f, 0.f, 70.f, 3.f, FVector(70, 70, 2), 1.f, false },
		// Капли конденсата с потолка: тёмная вода, вытянутые, падают быстро.
		{ TEXT("drips"), FLinearColor(0.10f, 0.13f, 0.16f), 0.6f, 10.f, 0.f, 0.f, 0.f, 980.f, 1.2f, FVector(50, 50, 0), 3.f, false },
		// Брызги за бортом: светлая вода взлетает и падает, над ней облачко водяной пыли.
		{ TEXT("spray"), FLinearColor(0.50f, 0.55f, 0.58f), 1.6f, 140.f, 260.f, 250.f, 650.f, 980.f, 1.3f, FVector(80, 80, 20), 1.5f, true },
		// Всплеск: тело упало в воду у борта — столб брызг выше фальшборта, его видно из рубки.
		{ TEXT("plunge"), FLinearColor(0.50f, 0.55f, 0.58f), 1.8f, 220.f, 180.f, 450.f, 820.f, 980.f, 1.7f, FVector(50, 50, 15), 1.6f, true },
		// Пепел: существо рассыпается (задача 33) — тёмные хлопья, крупные под PSX, медленно оседают, кувыркаются, и их сносит
		// ветром (снаружи — от рубки, не в стёкла).
		{ TEXT("ash"), FLinearColor(0.045f, 0.042f, 0.04f), 2.2f, 140.f, 25.f, -10.f, 30.f, 35.f, 2.4f, FVector(4), 1.f, false, 70.f, 200.f, 1.f },
	};
	const int32 MaxParticles = 220;  // на вид: больше не нужно, пул выделяется сразу
	const float CabinHalfCm = 200.f;  // стены рубки: |X| и |Y| (ShipHull::CabinCm)

	// Облачко водяной пыли над брызгами: карточки тумана растут и тают.
	const TCHAR* MistMaterialPath = TEXT("/Game/NiagaraExamples/Materials/MasterMaterials/M_FogBankCard.M_FogBankCard");
	const TCHAR* MistTexturePath = TEXT("/Game/NiagaraExamples/FX_Fog/T_FogBank_Whisps_Seed1_NNOO.T_FogBank_Whisps_Seed1_NNOO");
	const int32 MistCount = 6;
	const float MistSeconds = 2.5f;
	const float MistStartCm = 150.f;
	const float MistEndCm = 600.f;
	const float MistRiseCm = 120.f;
	const float MistOpacity = 0.35f;
	const float MistPerSecond = 2.f;  // при густоте 1
	const FLinearColor MistColor(0.40f, 0.42f, 0.44f);

	int32 FindKind(const FString& Name)
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Kinds); ++Index)
		{
			if (Name == Kinds[Index].Name)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}
}

UStageParticles::UStageParticles()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UStageParticles::Setup()
{
	Random.Initialize(101);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Surfaces/M_Shape.M_Shape"));
	for (const FParticleKind& Kind : Kinds)
	{
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(GetOwner(), *(FString(TEXT("Particles_")) + Kind.Name));
		Mesh->SetupAttachment(this);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->RegisterComponent();
		if (Paint)
		{
			UMaterialInstanceDynamic* Color = Mesh->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Paint);
			Color->SetVectorParameterValue(TEXT("Color"), Kind.Color);
			if (Kind.Roughness >= 0)
			{
				Color->SetScalarParameterValue(TEXT("Roughness"), Kind.Roughness);  // пепел матовый: бликом лампы он горел бы белым
			}
		}
		// Пул сразу: частицы, которых нет, — нулевого размера. Новые детали посреди игры появлялись бы с задержкой.
		TArray<FTransform> Pool;
		Pool.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), MaxParticles);
		Mesh->AddInstances(Pool, false);
		Meshes.Add(Mesh);
		Particles.AddDefaulted();
		Owed.Add(0);
		WasAlive.Add(false);
	}

	UMaterialInterface* MistMaterial = LoadObject<UMaterialInterface>(nullptr, MistMaterialPath);
	UTexture* MistTexture = LoadObject<UTexture>(nullptr, MistTexturePath);
	for (int32 Index = 0; MistMaterial && MistTexture && Index < MistCount; ++Index)
	{
		UStaticMeshComponent* Card = AddBasicShape(GetOwner(), this, *FString::Printf(TEXT("Mist%d"), Index), TEXT("Plane"), FVector::ZeroVector, FVector(MistStartCm), FLinearColor::Black);
		if (!Card)
		{
			break;
		}
		Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Card->SetCastShadow(false);
		Card->SetVisibility(false);
		UMaterialInstanceDynamic* Mist = Card->CreateAndSetMaterialInstanceDynamicFromMaterial(0, MistMaterial);
		Mist->SetVectorParameterValue(TEXT("Base Color"), MistColor);
		Mist->SetTextureParameterValue(TEXT("Normal/AO/Opacity Texture"), MistTexture);
		MistCards.Add(Card);
		MistPaints.Add(Mist);
		Mists.AddDefaulted();
	}
}

void UStageParticles::Emit(const FString& Kind, const FVector& Where, float Rate, float DeltaSeconds, float Scale)
{
	const int32 Index = FindKind(Kind);
	if (Index == INDEX_NONE || !Meshes.IsValidIndex(Index))
	{
		return;
	}
	Owed[Index] += Kinds[Index].PerSecond * Rate * DeltaSeconds;
	for (; Owed[Index] >= 1; Owed[Index] -= 1)
	{
		Spawn(Index, Where, Scale);
	}
	if (Kinds[Index].bMist && Random.FRand() < MistPerSecond * Rate * DeltaSeconds)
	{
		StartMist(Where);
	}
}

void UStageParticles::StartMist(const FVector& Where)
{
	if (FMist* Free = Mists.FindByPredicate([](const FMist& Each) { return Each.Age < 0; }))
	{
		*Free = { 0.f, Where + FVector(Random.FRandRange(-60, 60), Random.FRandRange(-60, 60), 0) };
	}
}

void UStageParticles::Burst(const FString& Kind, const FVector& Where, int32 Count)
{
	const int32 Index = FindKind(Kind);
	for (int32 Each = 0; Index != INDEX_NONE && Meshes.IsValidIndex(Index) && Each < Count; ++Each)
	{
		Spawn(Index, Where);
	}
	if (Index != INDEX_NONE && Kinds[Index].bMist)
	{
		StartMist(Where);
	}
}

void UStageParticles::Spawn(int32 Kind, const FVector& Where, float Scale)
{
	TArray<FParticle>& Each = Particles[Kind];
	if (Each.Num() >= MaxParticles)
	{
		return;
	}
	const FParticleKind& Look = Kinds[Kind];
	FParticle Particle;
	Particle.Place = Where + Scale * FVector(Random.FRandRange(-1, 1) * Look.Area.X, Random.FRandRange(-1, 1) * Look.Area.Y, Random.FRandRange(-1, 1) * Look.Area.Z);
	const FVector2D Side = FVector2D(Random.FRandRange(-1, 1), Random.FRandRange(-1, 1)) * Look.SpreadCmPerSecond;
	Particle.Velocity = Scale * FVector(Side.X, Side.Y, Random.FRandRange(Look.UpMin, Look.UpMax));
	Particle.Life = Look.LifeSeconds * Random.FRandRange(0.6f, 1.f);
	Particle.Size = Scale * Look.SizeCm * Random.FRandRange(0.6f, 1.2f);
	Particle.Scale = Scale;
	// Ветер — только снаружи и не в рубку: часть ветра, что дует к ней, отнята (хлопья не летят в стёкла).
	Particle.bOutside = FMath::Max(FMath::Abs(Where.X), FMath::Abs(Where.Y)) > CabinHalfCm;
	if (Look.WindCmPerSecond > 0 && Particle.bOutside)
	{
		FVector Wind = AOcean::GetWindCm().GetSafeNormal2D();
		const FVector Toward = -FVector(Where.X, Where.Y, 0).GetSafeNormal();
		Wind = (Wind - Toward * FMath::Max(FVector::DotProduct(Wind, Toward), 0.)).GetSafeNormal();
		Particle.Velocity += Wind * Look.WindCmPerSecond * Scale;
	}
	if (Look.SpinDegreesPerSecond > 0)
	{
		Particle.Turn = Random.GetUnitVector().ToOrientationQuat();
		Particle.SpinAxis = Random.GetUnitVector();
	}
	Each.Add(Particle);
}

void UStageParticles::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	for (int32 Kind = 0; Kind < Meshes.Num(); ++Kind)
	{
		TArray<FParticle>& Each = Particles[Kind];
		if (Each.IsEmpty() && !WasAlive[Kind])
		{
			continue;  // ни одной частицы ни сейчас, ни в прошлом кадре: пул уже нулевого размера
		}
		WasAlive[Kind] = !Each.IsEmpty();
		const FParticleKind& Look = Kinds[Kind];
		TArray<FTransform> Placed;
		Placed.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), MaxParticles);
		for (int32 Index = Each.Num() - 1; Index >= 0; --Index)
		{
			FParticle& Particle = Each[Index];
			Particle.Age += DeltaTime;
			if (Particle.Age >= Particle.Life)
			{
				Each.RemoveAtSwap(Index);
				continue;
			}
			Particle.Velocity.Z -= Look.Gravity * Particle.Scale * DeltaTime;
			Particle.Place += Particle.Velocity * DeltaTime;
			if (Particle.bOutside && Look.WindCmPerSecond > 0 && FMath::Max(FMath::Abs(Particle.Place.X), FMath::Abs(Particle.Place.Y)) < CabinHalfCm)
			{
				Each.RemoveAtSwap(Index);  // снаружи сквозь стену в рубку пепел не летит
			}
		}
		for (int32 Index = 0; Index < Each.Num(); ++Index)
		{
			const FParticle& Particle = Each[Index];
			const float Size = Particle.Size * (1.f - FMath::Square(Particle.Age / Particle.Life)) / 100.f;  // куб движка — 100 см
			const FQuat Turn = Look.SpinDegreesPerSecond > 0
				? FQuat(Particle.SpinAxis, FMath::DegreesToRadians(Look.SpinDegreesPerSecond * Particle.Age)) * Particle.Turn : FQuat::Identity;
			Placed[Index] = FTransform(Turn, Particle.Place, FVector(Size, Size, Size * Look.Stretch));
		}
		Meshes[Kind]->BatchUpdateInstancesTransforms(0, Placed, false, true, true);
	}

	// Облачка водяной пыли: растут, поднимаются и тают; каждая карточка повёрнута к игроку.
	for (int32 Index = 0; Index < Mists.Num(); ++Index)
	{
		FMist& Mist = Mists[Index];
		const bool bShown = Mist.Age >= 0 && Mist.Age < MistSeconds;
		MistCards[Index]->SetVisibility(bShown);
		if (!bShown)
		{
			Mist.Age = -1;
			continue;
		}
		Mist.Age += DeltaTime;
		const float Share = FMath::Clamp(Mist.Age / MistSeconds, 0.f, 1.f);
		const FVector Place = Mist.Place + FVector(0, 0, MistRiseCm * Share);
		MistCards[Index]->SetRelativeLocationAndRotation(Place, FRotationMatrix::MakeFromZ(-Place.GetSafeNormal2D()).Rotator());
		MistCards[Index]->SetRelativeScale3D(FVector(FMath::Lerp(MistStartCm, MistEndCm, Share) / 100.f));
		MistPaints[Index]->SetScalarParameterValue(TEXT("Opacity Gain"), MistOpacity * FMath::Sin(PI * Share));
	}
}
