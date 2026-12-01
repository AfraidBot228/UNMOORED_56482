#include "Game/Voyage.h"

#include "Cutscene/CutsceneSystem.h"
#include "Note/NoteSystem.h"
#include "Radio/RadioSystem.h"
#include "Repair/RepairSystem.h"
#include "Ship/ShipState.h"
#include "Watch/WatchDirector.h"

namespace
{
	const TCHAR* KeySeparator = TEXT(":");  // «номер вахты:Id точки»

	// Точка, где лежит эта находка: её текст и FindId совпадают с находкой. Нет такой — пустая строка.
	FString FindKey(const FFind& Find, const TArray<FWatchData>& Watches)
	{
		for (int32 Watch = 0; Watch < Watches.Num(); ++Watch)
		{
			for (const FRouteData& Route : Watches[Watch].Routes)
			{
				if (!Route.FindText.IsEmpty() && Route.FindText == Find.Text && Route.FindId == Find.FindId)
				{
					return FString::FromInt(Watch) + KeySeparator + Route.Id;
				}
			}
		}
		return FString();
	}

	// Точка по ключу; OutWatch — её вахта. nullptr — данные изменились, и такой точки больше нет.
	const FRouteData* FindRoute(const FString& Key, const TArray<FWatchData>& Watches, int32& OutWatch)
	{
		FString Watch;
		FString RouteId;
		if (!Key.Split(KeySeparator, &Watch, &RouteId) || !Watches.IsValidIndex(FCString::Atoi(*Watch)))
		{
			return nullptr;
		}
		OutWatch = FCString::Atoi(*Watch);
		return Watches[OutWatch].Routes.FindByPredicate([&RouteId](const FRouteData& Route) { return Route.Id == RouteId && !Route.FindText.IsEmpty(); });
	}
}

FVoyageSave MakeVoyageSave(const FVoyageCrew& Crew, const TArray<FWatchData>& Watches, int32 WatchIndex, const TSet<ETutorStep>& Learned)
{
	FVoyageSave Save;
	Save.bActive = true;
	Save.WatchIndex = WatchIndex;
	for (const FFind& Find : Crew.Ship->GetFinds())
	{
		const FString Key = FindKey(Find, Watches);
		if (!Key.IsEmpty())
		{
			Save.Finds.Add(Key);
		}
	}
	Save.Installed = Crew.Ship->GetInstalled();
	Save.Heard = Crew.Ship->GetHeardSignals();
	Save.bAwakening = Crew.Ship->IsAwakening();
	for (int32 Knob = 0; Knob < RadioKnobCount; ++Knob)
	{
		Save.Knobs.Add(Crew.Radio->GetKnobPosition(ERadioKnob(Knob)));
	}
	Save.DialBearing = Crew.Director->GetDialBearing();
	Save.Repairs = Crew.Repair->GetRepairs();
	if (Crew.Note)
	{
		Save.NoteDone = Crew.Note->GetDoneCount();
	}
	if (Crew.Cutscene)
	{
		Save.BrokenWindows = Crew.Cutscene->GetBrokenWindows();
		Save.DoorNight = Crew.Cutscene->GetDoorNight();
		Save.bDoorSeen = Crew.Cutscene->IsDoorNoticed();
	}
	for (const ETutorStep Step : Learned)
	{
		Save.Learned.Add(StaticEnum<ETutorStep>()->GetNameStringByValue(int64(Step)));
	}
	return Save;
}

void ApplyVoyageSave(const FVoyageSave& Save, const FVoyageCrew& Crew, const TArray<FWatchData>& Watches, TSet<ETutorStep>& OutLearned)
{
	// Находки — заново из данных, на языке игры; строка журнала — по одной на каждую вахту до той, с которой рейс продолжается.
	TArray<FFind> Finds;
	TArray<FWatchLog> Log;
	for (int32 Watch = 0; Watch < Save.WatchIndex && Watch < Watches.Num(); ++Watch)
	{
		Log.Add({ Watches[Watch].Title, FString() });
	}
	for (const FString& Key : Save.Finds)
	{
		int32 Watch = 0;
		if (const FRouteData* Route = FindRoute(Key, Watches, Watch))
		{
			Finds.Add({ Route->FindText, Route->FindId });
			if (Log.IsValidIndex(Watch))
			{
				Log[Watch].Finds += (Log[Watch].Finds.IsEmpty() ? TEXT("") : TEXT(", ")) + Route->FindText;
			}
		}
	}
	Crew.Ship->RestoreVoyage(Finds, Save.Installed, Save.Heard, Log, Save.bAwakening);
	for (int32 Knob = 0; Knob < RadioKnobCount && Knob < Save.Knobs.Num(); ++Knob)
	{
		Crew.Radio->SetKnobPosition(ERadioKnob(Knob), Save.Knobs[Knob]);
	}
	Crew.Director->SetDialBearing(Save.DialBearing);
	Crew.Repair->SetRepairs(Save.Repairs);
	if (Crew.Note)
	{
		Crew.Note->SetDoneCount(Save.NoteDone);
	}
	if (Crew.Cutscene)
	{
		for (const float Yaw : Save.BrokenWindows)
		{
			Crew.Cutscene->BreakWindow(Yaw);
		}
		Crew.Cutscene->SetDoorNight(Save.DoorNight >= 0 ? Save.DoorNight : Crew.Cutscene->ChooseDoorNight(Save.WatchIndex));
		Crew.Cutscene->SetDoorNoticed(Save.bDoorSeen);
	}
	OutLearned.Reset();
	for (const FString& Name : Save.Learned)
	{
		const int64 Value = StaticEnum<ETutorStep>()->GetValueByNameString(Name);
		if (Value != INDEX_NONE)
		{
			OutLearned.Add(ETutorStep(Value));
		}
	}
}
