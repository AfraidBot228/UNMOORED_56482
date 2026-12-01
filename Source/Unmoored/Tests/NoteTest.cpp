#include "Misc/AutomationTest.h"
#include "Note/NoteSystem.h"
#include "Power/PowerSystem.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

// Записка: видна со своей вахты и только при повторной игре; список — только после «Бесконечности».
// Шаги — по порядку; действие из списка не по порядку снимает зачёркивания; свет надо держать погашенным; стуки — подряд.
// Весь список — «Пробуждение». Тумблеры приёмника и света записывает щиток.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNoteTest, "Unmoored.Note.Sequence", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FNoteTest::RunTest(const FString& Parameters)
{
	FNoteData Note;
	Note.FromWatch = 2;
	Note.LightDarkSeconds = 3;
	Note.KnockCount = 3;
	Note.KnockWindowSeconds = 4;
	for (const ENoteAction Action : { ENoteAction::RadioCycle, ENoteAction::LightDark, ENoteAction::StopMidway, ENoteAction::EmptyLift, ENoteAction::Knock })
	{
		FNoteStep Step;
		Step.Action = Action;
		Note.Steps.Add(Step);
	}
	const auto Run = [](UNoteSystem* System, float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / 0.1f); ++Index)
		{
			System->Advance(0.1f);
		}
	};
	const auto MakeShip = [](int32 WatchIndex)
	{
		UShipState* Ship = NewObject<UShipState>();
		Ship->StartWatch(50, { EConsumer::Light, EConsumer::Radio }, {}, WatchIndex);
		return Ship;
	};

	// 1. Первая игра — записки нет. Повторная, но до своей вахты — тоже нет. «Бесконечности» не было — только замок.
	UNoteSystem* First = NewObject<UNoteSystem>();
	First->Setup(MakeShip(2), Note, false, false);
	TestFalse(TEXT("No note in the first game"), First->IsShown());
	UNoteSystem* Early = NewObject<UNoteSystem>();
	Early->Setup(MakeShip(1), Note, true, true);
	TestFalse(TEXT("No note before its watch"), Early->IsShown());
	UShipState* LockedShip = MakeShip(2);
	UNoteSystem* Locked = NewObject<UNoteSystem>();
	Locked->Setup(LockedShip, Note, true, false);
	TestTrue(TEXT("The note is there in a repeated game"), Locked->IsShown());
	LockedShip->RecordAction(EPlayerAction::RadioOff);
	LockedShip->RecordAction(EPlayerAction::RadioOn);
	Run(Locked, 0.1f);
	TestEqual(TEXT("A locked note counts nothing"), Locked->GetDoneCount(), 0);

	// 2. Весь список по порядку — «Пробуждение». Тумблер приёмника записывает щиток.
	UShipState* Ship = MakeShip(2);
	UNoteSystem* System = NewObject<UNoteSystem>();
	System->Setup(Ship, Note, true, true);
	UPowerSystem* Power = NewObject<UPowerSystem>();
	Power->Setup(Ship, FBalanceData());
	Power->SetPowered(EConsumer::Radio, false);
	Power->SetPowered(EConsumer::Radio, true);
	Run(System, 0.1f);
	TestEqual(TEXT("The radio switched off and on is the first step"), System->GetDoneCount(), 1);
	Power->SetPowered(EConsumer::Light, false);
	Run(System, 2);
	TestEqual(TEXT("The light must stay off long enough"), System->GetDoneCount(), 1);
	Run(System, 1.2f);
	TestEqual(TEXT("The light off for three seconds is the second step"), System->GetDoneCount(), 2);
	Power->SetPowered(EConsumer::Light, true);
	Ship->RecordAction(EPlayerAction::StopMidway);
	Ship->RecordAction(EPlayerAction::EmptyLift);
	Run(System, 0.1f);
	TestEqual(TEXT("Stop midway and an empty lift are the next steps"), System->GetDoneCount(), 4);
	System->Knock();
	Run(System, 2);
	System->Knock();
	Run(System, 2.5f);
	System->Knock();
	Run(System, 0.1f);
	TestEqual(TEXT("Knocks too far apart do not count"), System->GetDoneCount(), 4);
	System->Knock();
	System->Knock();
	Run(System, 0.1f);
	TestEqual(TEXT("Three knocks in a row are the last step"), System->GetDoneCount(), 5);
	TestTrue(TEXT("The whole list opens the awakening"), Ship->IsAwakening());

	// 3. Действие из списка не по порядку снимает зачёркивания; остальное порядок не сбивает.
	UShipState* Other = MakeShip(3);
	UNoteSystem* Order = NewObject<UNoteSystem>();
	Order->Setup(Other, Note, true, true);
	Other->RecordAction(EPlayerAction::RadioOff);
	Other->RecordAction(EPlayerAction::RadioOn);
	Run(Order, 0.1f);
	Other->RecordAction(EPlayerAction::LightOn);
	Run(Order, 0.1f);
	TestEqual(TEXT("An action outside the list keeps the progress"), Order->GetDoneCount(), 1);
	Other->RecordAction(EPlayerAction::EmptyLift);
	Run(Order, 0.1f);
	TestEqual(TEXT("A listed action out of order resets the progress"), Order->GetDoneCount(), 0);
	TestFalse(TEXT("No awakening without the list"), Other->IsAwakening());
	return true;
}

#endif
