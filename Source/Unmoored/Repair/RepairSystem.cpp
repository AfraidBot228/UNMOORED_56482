#include "Repair/RepairSystem.h"

#include "Ship/ShipState.h"

void URepairSystem::Setup(UShipState* InShip, const FBalanceData& InBalance)
{
	Ship = InShip;
	Balance = InBalance;
}

void URepairSystem::OpenDoor(EConsumer Consumer)
{
	FJob& Job = Jobs[int32(Consumer)];
	if (GetStep(Consumer) != ERepairStep::Closed)
	{
		return;
	}
	// Неисправности чередуются по приборам и по числу починок, сгоревшее место — тоже: без случайности.
	const int32 Seed = Repairs + int32(Consumer);
	Job.Count = GetPartCount(Consumer);
	Job.Fault = Seed % 2 == 0 ? ERepairFault::Fuse : ERepairFault::Wire;
	Job.Bad = Seed % Job.Count;
	Job.Step = Job.Fault == ERepairFault::Fuse ? ERepairStep::Fuse : ERepairStep::Wire;
	Ship->MakeNoise(Balance.ClickNoise);  // дверца щитка лязгнула
}

void URepairSystem::PullFuse(EConsumer Consumer, int32 Fuse)
{
	FJob& Job = Jobs[int32(Consumer)];
	if (GetStep(Consumer) != ERepairStep::Fuse)
	{
		return;  // при искре и на других шагах предохранители не вынимаются
	}
	if (Fuse != Job.Bad)
	{
		Spark(Job);  // вынул целый: цепь под током искрит
		return;
	}
	Job.Step = ERepairStep::Spare;
}

void URepairSystem::InsertSpare(EConsumer Consumer)
{
	if (GetStep(Consumer) == ERepairStep::Spare)
	{
		Jobs[int32(Consumer)].Step = ERepairStep::Lever;
	}
}

void URepairSystem::ConnectWire(EConsumer Consumer, int32 Terminal)
{
	FJob& Job = Jobs[int32(Consumer)];
	if (GetStep(Consumer) != ERepairStep::Wire)
	{
		return;
	}
	if (Terminal != Job.Bad)
	{
		Spark(Job);  // не та клемма
		return;
	}
	Job.Step = ERepairStep::Lever;
}

void URepairSystem::SetHolding(EConsumer Consumer, bool bHold)
{
	FJob& Job = Jobs[int32(Consumer)];
	Job.bHolding = bHold;
	if (!bHold)
	{
		Job.Hold = 0;  // отпустил раньше времени — рубильник падает, тянуть заново
	}
}

void URepairSystem::Spark(FJob& Job)
{
	Job.Resume = Job.Step;
	Job.Step = ERepairStep::Locked;
	Job.Timer = 0;
	Ship->MakeNoise(Balance.SparkNoise);  // искру слышит монстр
	OnSpark.Broadcast();
}

void URepairSystem::Advance(float DeltaSeconds)
{
	if (!Ship)
	{
		return;
	}
	for (int32 Index = 0; Index < ConsumerCount; ++Index)
	{
		const EConsumer Consumer = EConsumer(Index);
		FJob& Job = Jobs[Index];
		if (!Ship->IsBroken(Consumer))
		{
			Job = FJob();  // цел: следующая поломка начнётся с закрытой дверцы
			continue;
		}
		if (Job.Step == ERepairStep::Locked)
		{
			Job.Timer += DeltaSeconds;
			if (Job.Timer >= Balance.RepairLockSeconds)
			{
				Job.Step = Job.Resume;
			}
		}
		else if (Job.Step == ERepairStep::Lever && Job.bHolding)
		{
			Job.Hold += DeltaSeconds;
			if (Job.Hold >= Balance.RepairHoldSeconds)
			{
				// Рубильник встал: цепь замкнулась с искрой и щелчком, прибор ожил.
				Ship->Repair(Consumer);
				Ship->MakeNoise(Balance.ClickNoise);
				++Repairs;
				Job = FJob();
				OnSpark.Broadcast();
			}
		}
	}
}

ERepairStep URepairSystem::GetStep(EConsumer Consumer) const
{
	return (Ship && Ship->IsBroken(Consumer)) ? Jobs[int32(Consumer)].Step : ERepairStep::Fine;
}

ERepairStep URepairSystem::GetFixStep(EConsumer Consumer) const
{
	const ERepairStep Step = GetStep(Consumer);
	return Step == ERepairStep::Locked ? Jobs[int32(Consumer)].Resume : Step;
}

int32 URepairSystem::GetPartCount(EConsumer Consumer) const
{
	// Открытый щиток помнит своё число: ящик инструментов, поднятый посреди починки, её не меняет.
	const ERepairStep Step = GetStep(Consumer);
	if (Step != ERepairStep::Fine && Step != ERepairStep::Closed)
	{
		return Jobs[int32(Consumer)].Count;
	}
	return (Ship && Ship->IsInstalled(FindIds::Toolkit)) ? PartCount - 1 : PartCount;
}

float URepairSystem::GetLeverShare(EConsumer Consumer) const
{
	return GetStep(Consumer) == ERepairStep::Lever ? FMath::Clamp(Jobs[int32(Consumer)].Hold / Balance.RepairHoldSeconds, 0.f, 1.f) : 0.f;
}
