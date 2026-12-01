#include "Instruments/PanelInstrument.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Ship/ShipState.h"

namespace
{
	// Нажатая деталь становится меньше и площе. Даже самый быстрый щелчок держит её нажатой PressHoldSeconds, чтобы отклик был виден.
	const FVector PressedScale(0.8, 0.8, 0.5);
	const float PressHoldSeconds = 0.12f;
}

APanelInstrument::APanelInstrument()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Instrument"));
}

const FBalanceData& APanelInstrument::GetBalance() const
{
	return GetGameInstance()->GetSubsystem<UGameData>()->GetBalance();
}

const FLabelData& APanelInstrument::GetLabels() const
{
	return GetGameInstance()->GetSubsystem<UGameData>()->GetLabels();
}

UStaticMeshComponent* APanelInstrument::AddShape(const TCHAR* Shape, const FVector& Center, const FVector& Size, const FLinearColor& Color, USceneComponent* Parent)
{
	UStaticMeshComponent* Part = AddBasicShape(this, Parent ? Parent : RootComponent.Get(), NAME_None, Shape, Center, Size, Color);
	if (Part)
	{
		// Приборы мелкие: тени от них не видно, а считать её пришлось бы каждый кадр.
		Part->SetCastShadow(false);
	}
	return Part;
}

UPanelText* APanelInstrument::AddText(const FVector& Center, const FVector2D& Size, const FSlateFontInfo& Font, const FLinearColor& Color)
{
	return UPanelText::Add(this, RootComponent, Center, Size, Font, Color);
}

UPanelText* APanelInstrument::AddPlate(const FVector& Center, EPlate Kind, double RoomCm)
{
	return UPanelText::AddPlate(this, RootComponent, Center, Kind, RoomCm);
}

bool APanelInstrument::FillPartTip(const FString& FindId, FTip& Tip) const
{
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const UShipState* Ship = GetWorld()->GetSubsystem<UShipState>();
	const FUpgradeData* Part = Data->GetUpgrades().FindByPredicate([&FindId](const FUpgradeData& Upgrade) { return Upgrade.Id == FindId; });
	if (!Part || Part->Tip.IsEmpty() || !Ship->HasFind(FindId))
	{
		return false;
	}
	Tip.Title = Part->Name;
	Tip.Text = Part->Tip;
	Tip.bInstalled = Ship->IsInstalled(FindId);
	Tip.State = Tip.bInstalled ? Data->GetLabels().TipInstalled : Data->GetLabels().TipFound;
	return true;
}

bool APanelInstrument::ShowPress(bool bDown)
{
	if (!PressPart)
	{
		return false;
	}
	if (bDown)
	{
		// Прошлое нажатие ещё не отпущено таймером: размер до нажатия уже запомнен.
		if (!GetWorldTimerManager().IsTimerActive(PressTimer))
		{
			PressScale = PressPart->GetRelativeScale3D();
		}
		GetWorldTimerManager().ClearTimer(PressTimer);
		PressPart->SetRelativeScale3D(PressScale * PressedScale);
	}
	else
	{
		GetWorldTimerManager().SetTimer(PressTimer, FTimerDelegate::CreateWeakLambda(this, [this]
		{
			PressPart->SetRelativeScale3D(PressScale);
		}), PressHoldSeconds, false);
	}
	return true;
}

void APanelInstrument::ShowHighlight(EHighlight Highlight)
{
	const float Reach = GetGameInstance()->GetSubsystem<UGameData>()->GetLook().HighlightReachCm;
	const FBox Near = PressPart ? PressPart->Bounds.GetBox().ExpandBy(Reach) : FBox(ForceInit);
	TInlineComponentArray<UMeshComponent*> Parts(this);
	for (UMeshComponent* Part : Parts)
	{
		// Надпись — виджет, карточка под ней в основной проход не рисуется: у них свой трафарет (1), его не трогаем.
		if (!Part->bRenderInMainPass || Part->IsA<UWidgetComponent>())
		{
			continue;
		}
		const bool bShown = Highlight != EHighlight::None && Part->IsVisible() && (!PressPart || Near.IsInside(Part->Bounds.Origin));
		Part->SetRenderCustomDepth(bShown);
		Part->SetCustomDepthStencilValue(int32(Highlight));
	}
}
