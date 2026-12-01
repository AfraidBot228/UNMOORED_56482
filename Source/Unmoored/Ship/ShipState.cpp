#include "Ship/ShipState.h"

void UShipState::StartWatch(float StartCharge, const TArray<EConsumer>& PoweredAtStart, const TArray<FString>& SignalsOnAir, int32 InWatchIndex)
{
	WatchIndex = InWatchIndex;
	++WatchStarts;
	bWatchActive = true;
	Catch = ECatch::None;
	bMonsterGone = false;
	bMonsterNear = false;
	MonsterVisitsLeft = MAX_int32;
	bDoorAjar = false;
	bMonsterDue = false;
	bQuotaDone = false;
	NightFinalLeft = -1;
	bUnderway = false;
	PendingNoise = 0;
	Charge = StartCharge;
	AirSignals = SignalsOnAir;
	Messages.Empty();
	bReceiving = false;
	Course.Empty();
	bFog = false;
	DriftMultiplier = 1;
	FindsAtWatchStart = Finds.Num();
	InstalledAtWatchStart = Installed.Num();
	HeardAtWatchStart = HeardSignals.Num();
	RepairsDone = 0;
	LogAtWatchStart = WatchLog.Num();
	for (int32 Index = 0; Index < ConsumerCount; ++Index)
	{
		Spent[Index] = 0;
		Powered[Index] = PoweredAtStart.Contains(EConsumer(Index));
		Broken[Index] = false;
	}
	OnChargeChanged.Broadcast(Charge);
	OnBearingsLost.Broadcast();
}

void UShipState::RollbackWatch()
{
	Finds.SetNum(FindsAtWatchStart);
	Installed.SetNum(InstalledAtWatchStart);
	WatchLog.SetNum(LogAtWatchStart);
	HeardSignals.SetNum(HeardAtWatchStart);
}

void UShipState::RestoreVoyage(const TArray<FFind>& InFinds, const TArray<FString>& InInstalled, const TArray<FString>& InHeard,
	const TArray<FWatchLog>& InLog, bool bInAwakening)
{
	Finds = InFinds;
	Installed.Reset();
	for (const FString& FindId : InInstalled)
	{
		Install(FindId);  // только поднятое: сохранение из других данных не установит того, чего нет
	}
	HeardSignals = InHeard;
	WatchLog = InLog;
	bAwakening = bInAwakening;
}

void UShipState::Repair(EConsumer Consumer)
{
	if (Broken[int32(Consumer)])
	{
		Broken[int32(Consumer)] = false;
		++RepairsDone;
	}
}

void UShipState::AddCharge(float Amount, float Max)
{
	Charge = FMath::Max(Charge, FMath::Min(Charge + Amount, Max));  // запас сверх Max (запасная батарея) не срезается
	OnChargeChanged.Broadcast(Charge);
}

void UShipState::SpendCharge(EConsumer Consumer, float Amount)
{
	// В учёт идёт только то, что батарея действительно отдала.
	Amount = FMath::Min(Amount, Charge);
	Charge -= Amount;
	Spent[int32(Consumer)] += Amount;
	OnChargeChanged.Broadcast(Charge);
}

bool UShipState::KnowsBearing(const FString& SignalId) const
{
	return Messages.ContainsByPredicate([&SignalId](const FReceivedMessage& Message) { return Message.SignalId == SignalId && Message.bBearingKnown; });
}

void UShipState::AddMessage(const FReceivedMessage& Message)
{
	if (!Message.Text.IsEmpty())
	{
		HeardSignals.AddUnique(Message.SignalId);
	}
	FReceivedMessage* Known = Messages.FindByPredicate([&Message](const FReceivedMessage& Other) { return Other.SignalId == Message.SignalId; });
	if (!Known)
	{
		Messages.Add(Message);
		return;
	}
	Known->bBearingKnown = true;
	if (!Message.Text.IsEmpty())
	{
		Known->Text = Message.Text;
	}
}

void UShipState::LoseBearings()
{
	for (FReceivedMessage& Message : Messages)
	{
		if (Message.Bearing >= 0)  // у послания без пеленга туману сбивать нечего: ловить его снова не надо
		{
			Message.bBearingKnown = false;
		}
	}
	Course.Empty();
	OnBearingsLost.Broadcast();
}

void UShipState::SetFog(float InDriftMultiplier)
{
	bFog = true;
	DriftMultiplier = InDriftMultiplier;
}

bool UShipState::HasFind(const FString& FindId) const
{
	return !FindId.IsEmpty() && Finds.ContainsByPredicate([&FindId](const FFind& Find) { return Find.FindId == FindId; });
}

void UShipState::Install(const FString& FindId)
{
	if (HasFind(FindId))
	{
		Installed.AddUnique(FindId);
	}
}
