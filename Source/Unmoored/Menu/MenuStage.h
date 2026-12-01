#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MenuStage.generated.h"

class AOcean;
class UCreatureBody;
class UDirectionalLightComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMenuVoyage;
class UMonsterBody;
class UProceduralMeshComponent;
class USeaProp;
class UStageParticles;
class UStaticMeshComponent;

// Сцена главного меню — вид на буксир снаружи: камера идёт за судном с правой раковины и смотрит на луну (судно —
// силуэтом на лунной дорожке, слева в кадре — место под название и кнопки); мимо проходят вещи в море — те же, что
// в сценах игры (USeaProp: буи, сваи с огнём, судно-призрак, фонари с моста, обломки, стулья); через левый борт
// взбирается монстр — тёмной тенью без кожи и глаз (UMonsterBody); изредка за буем на воде стоит существо и выглядывает
// на игрока; идёт дождь. Свет на них не падает (12+: только силуэты).
//
// Только показывает UMenuVoyage: что, где и когда, решает она. Камера стоит в осях моря (AOcean::GetSeaTransform):
// горизонт для неё ровный, а судно качается и поворачивает в кадре по курсу. Когда монстр близко, она подходит
// и опускается — вглядывается. Всё создаётся при первом показе меню и прячется, когда начинается игра.
UCLASS()
class AMenuStage : public AActor
{
	GENERATED_BODY()

public:
	AMenuStage();

	virtual void Tick(float DeltaSeconds) override;

	// Где сейчас монстр на борту и где он только что плеснул (мир): оттуда его звук (ACabinSound).
	FVector GetFigurePoint() const;
	FVector GetSplashPoint() const { return SplashPoint; }

protected:
	virtual void BeginPlay() override;

private:
	void Build();     // вещи, фигуры, дождь и свет луны: один раз, при первом показе меню
	void BuildShip(); // то, чего из рубки не видно, а снаружи делает буксир буксиром: труба, крыша, кранцы
	void HideAll();   // меню закрыто: всё спрятано, камера — снова в рубке
	void ShowCamera(float DeltaSeconds);
	void ShowProps(float DeltaSeconds);
	void ShowFigure(float DeltaSeconds);
	void ShowWeather();
	// Точка моря (оси моря, см) — в мир, на среднюю воду: судно стоит в начале координат, мир идёт мимо него.
	FVector ToWorld(const FVector2D& Sea) const;
	USceneComponent* AddNode(const FString& Name);
	UMonsterBody* AddShade(USceneComponent* Node);

	UPROPERTY()
	TObjectPtr<UMenuVoyage> Menu;

	UPROPERTY()
	TObjectPtr<AOcean> Ocean;

	bool bBuilt = false;
	bool bShown = false;
	float Seconds = 0;  // сколько меню на экране: по нему дышит камера

	// Вещи в море: запас каждого вида, спрятанный до своего отрезка пути. PropCells — чей отрезок сейчас показывает вещь.
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> PropNodes;
	TArray<FString> PropKinds;
	TArray<int32> PropCells;

	// Существо: стоит на воде за буем, после «Бесконечности» — в середине круга.
	UPROPERTY()
	TObjectPtr<USceneComponent> CreatureNode;

	UPROPERTY()
	TObjectPtr<UCreatureBody> Creature;
	int32 CreatureCell = MAX_int32;  // у чьего буя оно сейчас: ближе стал другой — здесь ныряет, там всплывает
	float CreatureRise = 0;

	// Капитан у поста «Курс» — игрок, каким его видно снаружи: тёмный силуэт в освещённом окне рубки. Свет погас —
	// его не видно, и зритель не знает, где он.
	UPROPERTY()
	TObjectPtr<USceneComponent> CaptainNode;

	UPROPERTY()
	TObjectPtr<UCreatureBody> Captain;

	// Монстр на борту.
	UPROPERTY()
	TObjectPtr<USceneComponent> FigureNode;

	UPROPERTY()
	TObjectPtr<UMonsterBody> Figure;

	UPROPERTY()
	TObjectPtr<UStageParticles> Particles;
	int32 SplashesSeen = 0;
	float SplashLeft = 0;  // секунд, пока летят брызги
	FVector SplashPoint = FVector::ZeroVector;

	// Дождь: все струи — один компонент, падают они сами (материал M_Rain).
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Rain;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> RainPaint;

	// Свет луны из-за судна: блик на мокрых палубах и планширях. Воду он не освещает: у неё свой свет луны.
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Moon;

	// Слабый свет неба со стороны камеры: борт, обращённый к ней, не проваливается в чёрное.
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> SkyFill;

	// Огни судна для вида снаружи: свет в окнах рубки, рабочий фонарь над кормой и отсветы на воде у бортов.
	// Из рубки те же огни светят едва-едва — с камеры меню их не разглядеть. Горят и гаснут вместе со светом судна.
	UPROPERTY()
	TObjectPtr<class UPointLightComponent> CabinGlow;

	UPROPERTY()
	TObjectPtr<class USpotLightComponent> SternWork;

	UPROPERTY()
	TArray<TObjectPtr<class UPointLightComponent>> WaterGlows;

	UPROPERTY()
	TObjectPtr<class ABridgeRoom> Room;

	// Судно снаружи: труба, поручни и хозяйство на крыше рубки, привальный брус и кранцы. Антенна радара вертится,
	// пока есть свет; фонарь над кормой горит вместе со светом судна.
	UPROPERTY()
	TObjectPtr<USceneComponent> Kit;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Radar;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> SternLamp;
	float RadarYaw = 0;

	FVector CameraPlace = FVector::ZeroVector;  // где камера сейчас (мир): к ней повёрнуты существо и монстр, который слышит игрока
};
