#include "Note/NoteSystem.h"

#include "Ship/ShipState.h"

void UNoteSystem::Setup(UShipState* InShip, const FNoteData& InNote, bool bInFinishedBefore, bool bInListUnlocked)
{
	Ship = InShip;
	Note = InNote;
	bFinishedBefore = bInFinishedBefore;
	bListUnlocked = bInListUnlocked;
}

bool UNoteSystem::IsShown() const
{
	return Ship && bFinishedBefore && Ship->GetWatchIndex() >= Note.FromWatch && Ship->GetWatchStarts() > 0;
}

void UNoteSystem::Knock()
{
	if (Ship)
	{
		Ship->RecordAction(EPlayerAction::Knock);
	}
}

void UNoteSystem::Advance(float DeltaSeconds)
{
	if (!Ship)
	{
		return;
	}
	Clock += DeltaSeconds;
	const TArray<EPlayerAction> Actions = Ship->TakeActions();  // забираем всегда: без записки действия просто пропадают
	const bool bActive = IsShown() && bListUnlocked && Done < Note.Steps.Num() && Ship->IsWatchActive();
	if (!bActive)
	{
		return;
	}

	for (const EPlayerAction Action : Actions)
	{
		switch (Action)
		{
		case EPlayerAction::RadioOff:
			bRadioWasOff = true;
			break;
		case EPlayerAction::RadioOn:
			if (bRadioWasOff)
			{
				bRadioWasOff = false;
				StepDone(ENoteAction::RadioCycle);
			}
			break;
		case EPlayerAction::LightOff:
			bLightOff = true;
			LightOffSeconds = 0;
			break;
		case EPlayerAction::LightOn:
			bLightOff = false;
			break;
		case EPlayerAction::StopMidway:
			StepDone(ENoteAction::StopMidway);
			break;
		case EPlayerAction::EmptyLift:
			StepDone(ENoteAction::EmptyLift);
			break;
		case EPlayerAction::Knock:
			Knocks.Add(Clock);
			Knocks.RemoveAll([this](float At) { return Clock - At > Note.KnockWindowSeconds; });
			if (Knocks.Num() >= Note.KnockCount)
			{
				Knocks.Reset();
				StepDone(ENoteAction::Knock);
			}
			break;
		}
	}

	// Свет погашен достаточно долго — шаг сделан, даже если его ещё не включили.
	if (bLightOff)
	{
		LightOffSeconds += DeltaSeconds;
		if (LightOffSeconds >= Note.LightDarkSeconds)
		{
			bLightOff = false;
			StepDone(ENoteAction::LightDark);
		}
	}
}

void UNoteSystem::StepDone(ENoteAction Action)
{
	if (!Note.Steps.IsValidIndex(Done))
	{
		return;
	}
	if (Note.Steps[Done].Action == Action)
	{
		if (++Done == Note.Steps.Num())
		{
			Ship->SetAwakening();
		}
		return;
	}
	// Действие из списка, но не то, что следующее по порядку: все зачёркивания снимаются.
	const bool bListed = Note.Steps.ContainsByPredicate([Action](const FNoteStep& Step) { return Step.Action == Action; });
	if (bListed)
	{
		Done = Note.Steps[0].Action == Action ? 1 : 0;  // сбившее действие само может быть первым шагом
	}
}
