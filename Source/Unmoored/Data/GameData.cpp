#include "Data/GameData.h"

#include "Audio.h"
#include "HAL/PlatformMisc.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Unmoored.h"

namespace
{
	// Длина записи WAV в секундах; файла нет или он не WAV — 0.
	float GetWaveSeconds(const FString& Path)
	{
		TArray<uint8> Bytes;
		FWaveModInfo Wave;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent) || !Wave.ReadWaveInfo(Bytes.GetData(), Bytes.Num())
			|| *Wave.pChannels == 0 || *Wave.pBitsPerSample < 8 || *Wave.pSamplesPerSec == 0)
		{
			return 0;
		}
		return float(Wave.SampleDataSize) / (*Wave.pChannels * (*Wave.pBitsPerSample / 8)) / *Wave.pSamplesPerSec;
	}

	// Читает Content/Data/<FileName> в структуру. Об ошибке пишет в лог: какой файл и что в нём не так.
	template <typename DataType>
	bool LoadDataFile(const TCHAR* FileName, DataType& OutData)
	{
		const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / FileName;

		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			UE_LOG(LogUnmoored, Error, TEXT("Data file %s: not found or cannot be read"), *Path);
			return false;
		}

		TSharedPtr<FJsonObject> Json;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
		{
			UE_LOG(LogUnmoored, Error, TEXT("Data file %s: not valid JSON. %s"), *Path, *Reader->GetErrorMessage());
			return false;
		}

		// Строгий режим: пропущенное поле — ошибка, а не тихий ноль.
		FText Reason;
		if (!FJsonObjectConverter::JsonObjectToUStruct(Json.ToSharedRef(), &OutData, 0, 0, true, &Reason))
		{
			UE_LOG(LogUnmoored, Error, TEXT("Data file %s: %s"), *Path, *Reason.ToString().Replace(TEXT("\n"), TEXT(" <- ")));
			return false;
		}
		return true;
	}

	// Проверяет одно условие и называет в логе нарушенное правило.
	bool Require(bool bCondition, const TCHAR* FileName, const FString& Rule)
	{
		if (!bCondition)
		{
			UE_LOG(LogUnmoored, Error, TEXT("Data file %s: rule broken: %s"), FileName, *Rule);
		}
		return bCondition;
	}
}

void UGameData::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Язык Windows: русский — ru, любой другой — en. Язык, выбранный в меню, включает UProgressSave.
	// Спрашиваем систему, а не движок: у проекта нет локализации движка на русский, и движок сам переходит на en.
	Language = FPlatformMisc::GetDefaultLanguage().StartsWith(TEXT("ru")) ? TEXT("ru") : TEXT("en");
	Load();
}

namespace
{
	bool HasCyrillic(const FString& Text)
	{
		for (const TCHAR Char : Text)
		{
			if (Char >= 0x0400 && Char <= 0x04FF)
			{
				return true;
			}
		}
		return false;
	}

	// Переводит все строки значения: строку, массив, вложенную структуру. Перевода нет — строка остаётся русской
	// и попадает в Missing (кроме строк без кириллицы: это идентификаторы и пути).
	void TranslateValue(const FProperty* Property, void* Value, const TMap<FString, FString>& Translations, TArray<FString>& Missing);

	void TranslateStruct(const UScriptStruct* Struct, void* Data, const TMap<FString, FString>& Translations, TArray<FString>& Missing)
	{
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			for (int32 Index = 0; Index < It->ArrayDim; ++Index)
			{
				TranslateValue(*It, It->ContainerPtrToValuePtr<void>(Data, Index), Translations, Missing);
			}
		}
	}

	void TranslateValue(const FProperty* Property, void* Value, const TMap<FString, FString>& Translations, TArray<FString>& Missing)
	{
		if (const FStrProperty* String = CastField<FStrProperty>(Property))
		{
			FString& Text = *String->GetPropertyValuePtr(Value);
			if (const FString* English = Translations.Find(Text))
			{
				Text = *English;
			}
			else if (HasCyrillic(Text))
			{
				Missing.AddUnique(Text);
			}
		}
		else if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
		{
			FScriptArrayHelper Helper(Array, Value);
			for (int32 Index = 0; Index < Helper.Num(); ++Index)
			{
				TranslateValue(Array->Inner, Helper.GetRawPtr(Index), Translations, Missing);
			}
		}
		else if (const FStructProperty* Inner = CastField<FStructProperty>(Property))
		{
			TranslateStruct(Inner->Struct, Value, Translations, Missing);
		}
	}
}

FString UGameData::GetClipPath(const FString& ClipId) const
{
	return FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Sounds") / TEXT("Voice") / ClipId + TEXT("_") + Language + TEXT(".wav");
}

TArray<FString> UGameData::GetScenesBetween(int32 WatchIndex, const FString& SceneAfter) const
{
	// Сцены дня — уже ночные (монстр приходит, существо на лунной дорожке): сумерки идут до них. Ночь кончается
	// сценой ухода монстра, светает после неё.
	const TArray<FWatchData>& Watches = WatchList.Watches;
	const bool bNext = Watches.IsValidIndex(WatchIndex) && Watches.IsValidIndex(WatchIndex + 1);
	TArray<FString> Order;
	if (bNext && !Watches[WatchIndex].Night && Watches[WatchIndex + 1].Night)
	{
		Order.Add(SceneList.Dusk);
	}
	Order.Add(SceneAfter);
	if (bNext && Watches[WatchIndex].Night && !Watches[WatchIndex + 1].Night)
	{
		Order.Add(SceneList.Dawn);
	}
	Order.RemoveAll([](const FString& Id) { return Id.IsEmpty(); });
	return Order;
}

void UGameData::SetLanguage(const FString& InLanguage)
{
	Language = InLanguage;
	Load();
}

bool UGameData::Load()
{
	bLoaded = LoadDataFile(TEXT("balance.json"), Balance);
	bLoaded &= LoadDataFile(TEXT("sound.json"), Sound);
	bLoaded &= LoadDataFile(TEXT("signals.json"), SignalList);
	bLoaded &= LoadDataFile(TEXT("labels.json"), Labels);
	bLoaded &= LoadDataFile(TEXT("watches.json"), WatchList);
	bLoaded &= LoadDataFile(TEXT("upgrades.json"), UpgradeList);
	bLoaded &= LoadDataFile(TEXT("items.json"), ItemList);
	bLoaded &= LoadDataFile(TEXT("endings.json"), EndingList);
	bLoaded &= LoadDataFile(TEXT("surfaces.json"), SurfaceList);
	bLoaded &= LoadDataFile(TEXT("look.json"), Look);
	bLoaded &= LoadDataFile(TEXT("sea.json"), Sea);
	bLoaded &= LoadDataFile(TEXT("cutscenes.json"), SceneList);
	bLoaded &= LoadDataFile(TEXT("note.json"), Note);
	bLoaded &= LoadDataFile(TEXT("tutorial.json"), Tutorial);
	bLoaded &= LoadDataFile(TEXT("menu.json"), Menu);
	if (!bLoaded)
	{
		return false;
	}

	// Числа, при которых приём не может работать: деление на ноль или сигнал, который нельзя поймать.
	const TCHAR* BalanceFile = TEXT("balance.json");
	bLoaded &= Require(Balance.ChargeMax > 0, BalanceFile, TEXT("ChargeMax > 0"));
	bLoaded &= Require(Balance.DrainLamps.Num() == 3 && Balance.DrainLamps[0] > 0 && Balance.DrainLamps[0] < Balance.DrainLamps[1] && Balance.DrainLamps[1] < Balance.DrainLamps[2],
		BalanceFile, TEXT("three DrainLamps, 0 < each < next"));
	bLoaded &= Require(Balance.ScaleMax > Balance.ScaleMin, BalanceFile, TEXT("ScaleMax > ScaleMin"));
	bLoaded &= Require(Balance.GreenZoneHalfWidth > 0, BalanceFile, TEXT("GreenZoneHalfWidth > 0"));
	bLoaded &= Require(Balance.BreakTolerance >= Balance.GreenZoneHalfWidth, BalanceFile, TEXT("BreakTolerance >= GreenZoneHalfWidth"));
	bLoaded &= Require(Balance.HearRange >= Balance.BreakTolerance, BalanceFile, TEXT("HearRange >= BreakTolerance"));
	bLoaded &= Require(Balance.BearingShare > 0 && Balance.BearingShare < 1, BalanceFile, TEXT("0 < BearingShare < 1"));
	bLoaded &= Require(Balance.RollbackShare >= 0 && Balance.RollbackShare <= 1, BalanceFile, TEXT("0 <= RollbackShare <= 1"));

	// Синтезатор делит на секунды и полосы частот; уровень выше нуля — перегрузка.
	const TCHAR* SoundFile = TEXT("sound.json");
	bLoaded &= Require(Sound.MasterFadeInSeconds > 0 && Sound.GainRampSeconds > 0 && Sound.EngineRampSeconds > 0, SoundFile, TEXT("all *Seconds > 0"));
	bLoaded &= Require(Sound.PeakLimitDb < 0, SoundFile, TEXT("PeakLimitDb < 0"));
	bLoaded &= Require(Sound.RadioHighpassHz > 0 && Sound.RadioLowpassHz > 2 * Sound.RadioHighpassHz, SoundFile, TEXT("0 < 2 * RadioHighpassHz < RadioLowpassHz"));
	bLoaded &= Require(Sound.MusicFadeSeconds > 0, SoundFile, TEXT("MusicFadeSeconds > 0"));
	bLoaded &= Require(Sound.GlassLowpassHz > 0 && Sound.ThunderMinSeconds > 0 && Sound.ThunderMaxSeconds >= Sound.ThunderMinSeconds
		&& Sound.FoghornMinSeconds > 0 && Sound.FoghornMaxSeconds >= Sound.FoghornMinSeconds
		&& Sound.KrakenCallMinSeconds > 0 && Sound.KrakenCallMaxSeconds >= Sound.KrakenCallMinSeconds,
		SoundFile, TEXT("GlassLowpassHz > 0, 0 < *MinSeconds <= *MaxSeconds"));
	// Сердце: напряжение растёт по фазам прихода; кадр в такт успевает погаснуть до следующего удара (без мигания).
	bLoaded &= Require(Sound.TensionRiseSeconds > 0 && Sound.TensionReleaseSeconds > 0
		&& Sound.TensionDread > 0 && Sound.TensionDread <= Sound.TensionApproach && Sound.TensionApproach <= Sound.TensionListen && Sound.TensionListen <= 1
		&& Sound.HeartRestBpm > 0 && Sound.HeartPeakBpm >= Sound.HeartRestBpm && Sound.HeartHoldBpm >= 0 && Sound.HeartFastRate >= 1
		&& Sound.HeartPulseSeconds > 0 && Sound.HeartPulseSeconds * (Sound.HeartPeakBpm + Sound.HeartHoldBpm) <= 60
		&& Sound.TunnelLowpassHz > 0 && Sound.TunnelDuckDb >= 0,
		SoundFile, TEXT("Tension*Seconds > 0, 0 < TensionDread <= TensionApproach <= TensionListen <= 1, 0 < HeartRestBpm <= HeartPeakBpm, HeartFastRate >= 1, HeartPulseSeconds shorter than the fastest beat, TunnelLowpassHz > 0"));
	bLoaded &= Require(Sound.DreadFinalShare >= 0 && Sound.DreadFinalShare <= 1 && Sound.DroneRampSeconds > 0 && Sound.SubsonicHz > 0,
		SoundFile, TEXT("0 <= DreadFinalShare <= 1, DroneRampSeconds > 0, SubsonicHz > 0"));

	const TCHAR* SignalFile = TEXT("signals.json");
	bLoaded &= Require(SignalList.Signals.Num() > 0, SignalFile, TEXT("at least one signal"));
	for (const FSignalData& Signal : SignalList.Signals)
	{
		bLoaded &= Require(Signal.DecodeSeconds > 0, SignalFile, Signal.Id + TEXT(": DecodeSeconds > 0"));
		bLoaded &= Require(Signal.DriftPeriod > 0, SignalFile, Signal.Id + TEXT(": DriftPeriod > 0"));
		bLoaded &= Require(Signal.Strength <= 1 && Signal.Strength * Balance.HearRange >= Balance.GreenZoneHalfWidth, SignalFile, Signal.Id + TEXT(": GreenZoneHalfWidth / HearRange <= Strength <= 1"));
		bLoaded &= Require(Signal.Frequency >= Balance.ScaleMin && Signal.Frequency <= Balance.ScaleMax, SignalFile, Signal.Id + TEXT(": ScaleMin <= Frequency <= ScaleMax"));
		bLoaded &= Require(Signal.Amplitude >= Balance.ScaleMin && Signal.Amplitude <= Balance.ScaleMax, SignalFile, Signal.Id + TEXT(": ScaleMin <= Amplitude <= ScaleMax"));
	}

	bLoaded &= Require(Balance.EngineSpeed > 0, BalanceFile, TEXT("EngineSpeed > 0"));
	bLoaded &= Require(Balance.DifficultyTimeScales.Num() == DifficultyCount && !Balance.DifficultyTimeScales.ContainsByPredicate([](float Scale) { return Scale <= 0; }),
		BalanceFile, TEXT("DifficultyTimeScales: three numbers > 0 (easy, medium, hard)"));
	bLoaded &= Require(Balance.WinchDepth > 0 && Balance.CrankMetresPerTurn > 0 && Balance.CrankDegreesPerSecond > 0 && Balance.CrankLagDegrees >= 0, BalanceFile, TEXT("WinchDepth, CrankMetresPerTurn, CrankDegreesPerSecond > 0, CrankLagDegrees >= 0"));
	bLoaded &= Require(Balance.RepairLockSeconds > 0 && Balance.RepairHoldSeconds > 0, BalanceFile, TEXT("Repair*Seconds > 0"));
	bLoaded &= Require(Balance.AirSeconds > 0 && Balance.AirRecoverSeconds > 0 && Balance.MonsterLeaveSeconds > 0 && Balance.ScarfAirMultiplier > 0, BalanceFile, TEXT("AirSeconds, AirRecoverSeconds, MonsterLeaveSeconds, ScarfAirMultiplier > 0"));
	bLoaded &= Require(Balance.WakeCharsPerSecond > 0, BalanceFile, TEXT("WakeCharsPerSecond > 0"));
	bLoaded &= Require(Balance.BreakerResetCharge > 0 && Balance.BreakerResetCharge <= Balance.ChargeMax, BalanceFile, TEXT("0 < BreakerResetCharge <= ChargeMax"));
	// Финал ночи: в паузе перед приходом умещается нарастание тревоги, пауза на дверь не короче обычной.
	bLoaded &= Require(Balance.NightFinalSeconds > 0 && Balance.NightFinalQuietSeconds >= 0 && Balance.NightFinalMinGapSeconds >= Balance.DreadSeconds
		&& Balance.NightFinalDoorGapSeconds >= Balance.NightFinalMinGapSeconds, BalanceFile,
		TEXT("NightFinalSeconds > 0, NightFinalQuietSeconds >= 0, DreadSeconds <= NightFinalMinGapSeconds <= NightFinalDoorGapSeconds"));
	bLoaded &= Require(Balance.DoorCheckLeadSeconds >= 0 && Balance.DoorZoneFromDegrees >= 0 && Balance.DoorZoneFromDegrees < Balance.DoorZoneToDegrees
		&& Balance.DoorZoneToDegrees <= 360 && Balance.DoorTailSeconds >= 0 && Balance.BoltSharePerSecond > 0, BalanceFile,
		TEXT("DoorCheckLeadSeconds >= 0, 0 <= DoorZoneFromDegrees < DoorZoneToDegrees <= 360, DoorTailSeconds >= 0, BoltSharePerSecond > 0"));

	// Квоту вахты должно быть возможно выполнить: сигналы есть в эфире, точек и находок хватает.
	const TCHAR* WatchFile = TEXT("watches.json");
	const auto IsKnownSignal = [this](const FString& SignalId) { return SignalList.Signals.ContainsByPredicate([&SignalId](const FSignalData& Signal) { return Signal.Id == SignalId; }); };
	bLoaded &= Require(WatchList.Watches.Num() > 0, WatchFile, TEXT("at least one watch"));
	for (const FWatchData& Watch : WatchList.Watches)
	{
		bLoaded &= Require(Watch.DurationSeconds >= 0, WatchFile, Watch.Title + TEXT(": DurationSeconds >= 0 (0 - no clock)"));
		for (const FString& SignalId : Watch.SignalsOnAir)
		{
			bLoaded &= Require(IsKnownSignal(SignalId), WatchFile, Watch.Title + TEXT(": ") + SignalId + TEXT(" is in signals.json"));
		}
		int32 Destinations = 0;
		int32 Finds = 0;
		for (const FRouteData& Route : Watch.Routes)
		{
			const FString Name = Watch.Title + TEXT(", ") + Route.Id;
			const int32 SameId = Watch.Routes.FilterByPredicate([&Route](const FRouteData& Other) { return Other.Id == Route.Id; }).Num();
			bLoaded &= Require(!Route.Id.IsEmpty() && SameId == 1, WatchFile, Name + TEXT(": Id is set and unique in the watch"));
			bLoaded &= Require(Route.SignalId.IsEmpty() || Watch.SignalsOnAir.Contains(Route.SignalId), WatchFile, Name + TEXT(": SignalId is empty or is on air"));
			bLoaded &= Require(Route.PathLength >= 0, WatchFile, Name + TEXT(": PathLength >= 0"));
			bLoaded &= Require(Route.PathLength > 0 || Route.SignalId.IsEmpty(), WatchFile, Name + TEXT(": a start point (PathLength 0) needs no signal"));
			Destinations += Route.PathLength > 0 ? 1 : 0;
			Finds += Route.FindText.IsEmpty() ? 0 : 1;
			// Находку можно рассмотреть в ящике «Инвентаря»: у неё есть название и подпись.
			const FString ItemId = Route.FindId.IsEmpty() ? Route.Id : Route.FindId;
			bLoaded &= Require(Route.FindText.IsEmpty() || ItemList.Items.ContainsByPredicate([&ItemId](const FItemData& Item) { return Item.Id == ItemId; }),
				TEXT("items.json"), Name + TEXT(": the find has an item ") + ItemId);
		}
		bLoaded &= Require(Watch.Quota.Signals <= Watch.SignalsOnAir.Num(), WatchFile, Watch.Title + TEXT(": Quota.Signals <= signals on air"));
		bLoaded &= Require(Watch.Quota.Courses <= Destinations, WatchFile, Watch.Title + TEXT(": Quota.Courses <= routes with PathLength > 0"));
		bLoaded &= Require(Watch.Quota.Lifts <= Finds, WatchFile, Watch.Title + TEXT(": Quota.Lifts <= routes with FindText"));
		bLoaded &= Require(Watch.Quota.Repairs <= TSet<EConsumer>(Watch.Broken).Num(), WatchFile, Watch.Title + TEXT(": Quota.Repairs <= different consumers in Broken"));
		bLoaded &= Require(Watch.Porthole.IsEmpty() || Watch.Porthole == PortholeIds::Figure || Watch.Porthole == PortholeIds::Light, WatchFile, Watch.Title + TEXT(": Porthole is empty, figure or light"));
		bLoaded &= Require(Watch.Monster.Visits == 0 || (Watch.Monster.Yaws.Num() > 0 && Watch.Monster.ListenSeconds > 0), WatchFile, Watch.Title + TEXT(": a monster with visits has Yaws and ListenSeconds > 0"));
		bLoaded &= Require(Watch.Monster.Visits == 0 || Watch.Monster.CalmRadius > 0, WatchFile, Watch.Title + TEXT(": a monster with visits has CalmRadius > 0"));
		// Мини-игры приходов: дверь — не на учении и с ударами; рука — в кабине, и слушает он дольше, чем тянется рука.
		const FMonsterData& Monster = Watch.Monster;
		bLoaded &= Require(Monster.DoorVisit < Monster.Visits && (Monster.DoorVisit < 0 || (Monster.DoorStrikes.Num() > 0 && !Monster.Rehearsal)),
			WatchFile, Watch.Title + TEXT(": DoorVisit is -1 or a visit of this night, not a rehearsal, with DoorStrikes"));
		// Скилл-чеки двери: Great внутри белой зоны, зона умещается между ZoneFrom и ZoneTo, следующий звон — не раньше,
		// чем стрелка прошлого кольца могла пройти круг.
		bool bSpaced = true;
		for (int32 Index = 1; Index < Monster.DoorStrikes.Num(); ++Index)
		{
			bSpaced &= Monster.DoorStrikes[Index] > Balance.DoorCheckLeadSeconds + Monster.DoorCheckSeconds;
		}
		bLoaded &= Require(Monster.DoorVisit < 0 || (Monster.DoorCheckSeconds > 0 && Monster.DoorGreatDegrees > 0 && Monster.DoorGreatDegrees < Monster.DoorGoodDegrees
			&& Monster.DoorGoodDegrees <= Balance.DoorZoneToDegrees - Balance.DoorZoneFromDegrees && Monster.DoorFails > 0 && bSpaced),
			WatchFile, Watch.Title + TEXT(": the door checks have DoorCheckSeconds > 0, 0 < DoorGreatDegrees < DoorGoodDegrees <= DoorZoneToDegrees - DoorZoneFromDegrees, DoorFails > 0, ")
			TEXT("and every DoorStrikes after the first > DoorCheckLeadSeconds + DoorCheckSeconds"));
		// Снаружи он слушает у бокового окна или у двери (AMonsterFigure): перед носом бак, там он не стоит.
		bLoaded &= Require(Monster.Inside || !Monster.Yaws.ContainsByPredicate([](float Yaw) { return Yaw != 90.f && Yaw != -90.f && FMath::Abs(Yaw) != 180.f; }),
			WatchFile, Watch.Title + TEXT(": a monster outside stands at a side window or at the door: Yaws are -90, 90 or 180"));
		bLoaded &= Require(Monster.HandVisit < Monster.Visits && (Monster.HandVisit < 0 || (Monster.Inside && !Monster.Rehearsal && Monster.HandVisit != Monster.DoorVisit
			&& Monster.ListenSeconds > Balance.HandReachSeconds + Balance.HandGraspSeconds)),
			WatchFile, Watch.Title + TEXT(": HandVisit is -1 or an inside visit (not the door one) with ListenSeconds > HandReachSeconds + HandGraspSeconds"));
	}

	// Сцены, на которые ссылаются вахты, есть в cutscenes.json.
	const auto IsKnownScene = [this](const FString& Id) { return SceneList.Scenes.ContainsByPredicate([&Id](const FSceneData& Scene) { return Scene.Id == Id; }); };
	for (const FWatchData& Watch : WatchList.Watches)
	{
		bLoaded &= Require(Watch.SceneAfter.IsEmpty() || IsKnownScene(Watch.SceneAfter), WatchFile, Watch.Title + TEXT(": SceneAfter is empty or is in cutscenes.json"));
		bLoaded &= Require(Watch.SceneAfterAllHeard.IsEmpty() || IsKnownScene(Watch.SceneAfterAllHeard), WatchFile, Watch.Title + TEXT(": SceneAfterAllHeard is empty or is in cutscenes.json"));
		bLoaded &= Require(Watch.SceneTimeUp.IsEmpty() || IsKnownScene(Watch.SceneTimeUp), WatchFile, Watch.Title + TEXT(": SceneTimeUp is empty or is in cutscenes.json"));
		bLoaded &= Require(Watch.SceneDone.IsEmpty() || IsKnownScene(Watch.SceneDone), WatchFile, Watch.Title + TEXT(": SceneDone is empty or is in cutscenes.json"));
		bLoaded &= Require(Watch.SceneDoorFail.IsEmpty() || IsKnownScene(Watch.SceneDoorFail), WatchFile, Watch.Title + TEXT(": SceneDoorFail is empty or is in cutscenes.json"));
		bLoaded &= Require(!Watch.Whale.Enabled || (Watch.Whale.StartDistance > 0 && Watch.Night), WatchFile, Watch.Title + TEXT(": a whale chase is at night and starts with StartDistance > 0"));
		for (const FWatchEventData& Event : Watch.Events)
		{
			bLoaded &= Require(IsKnownScene(Event.Scene), WatchFile, Watch.Title + TEXT(": event scene ") + Event.Scene + TEXT(" is in cutscenes.json"));
		}
	}

	// Голоса: утреннее радио говорит голосом VoiceIds::Radio, реплика сцены — голосом из своего шага. Все есть в sound.json.
	const auto IsKnownVoice = [this](const FString& Id) { return Sound.Voices.ContainsByPredicate([&Id](const FVoiceData& Voice) { return Voice.Id == Id; }); };
	bLoaded &= Require(IsKnownVoice(VoiceIds::Radio), SoundFile, VoiceIds::Radio + TEXT(" is in Voices"));
	const TArray<FString> SceneMusic = { FString(), MusicIds::None, MusicIds::Menu, MusicIds::Day, MusicIds::Night, MusicIds::Chase };
	const auto IsKnownEffect = [this](const FString& Id) { return Sound.Effects.ContainsByPredicate([&Id](const FEffectData& Effect) { return Effect.Id == Id; }); };
	bLoaded &= Require(SceneList.Opening.IsEmpty() || IsKnownScene(SceneList.Opening), TEXT("cutscenes.json"), TEXT("Opening is empty or is in Scenes"));
	bLoaded &= Require(SceneList.Dusk.IsEmpty() || IsKnownScene(SceneList.Dusk), TEXT("cutscenes.json"), TEXT("Dusk is empty or is in Scenes"));
	bLoaded &= Require(SceneList.Dawn.IsEmpty() || IsKnownScene(SceneList.Dawn), TEXT("cutscenes.json"), TEXT("Dawn is empty or is in Scenes"));
	for (const FSceneData& Scene : SceneList.Scenes)
	{
		bLoaded &= Require(SceneMusic.Contains(Scene.Music), TEXT("cutscenes.json"), Scene.Id + TEXT(": Music is empty, none, menu, day, night or chase"));
		for (const FSceneStep& Step : Scene.Steps)
		{
			bLoaded &= Require(Step.Do != ESceneAction::Text || IsKnownVoice(Step.Voice), TEXT("cutscenes.json"), Scene.Id + TEXT(": voice ") + Step.Voice + TEXT(" is in sound.json"));
			bLoaded &= Require(Step.Do != ESceneAction::Sound || IsKnownEffect(Step.Target) || Step.Target == SceneSoundIds::Crackle, TEXT("cutscenes.json"),
				Scene.Id + TEXT(": sound ") + Step.Target + TEXT(" is in Effects of sound.json"));
		}
	}

	// Записку можно выполнить: шаги есть, сцена пробуждения есть, числа не нулевые.
	const TCHAR* NoteFile = TEXT("note.json");
	bLoaded &= Require(Note.Steps.Num() > 0 && Note.LightDarkSeconds > 0 && Note.KnockCount > 0 && Note.KnockWindowSeconds > 0, NoteFile, TEXT("Steps, LightDarkSeconds, KnockCount, KnockWindowSeconds are set"));
	bLoaded &= Require(IsKnownScene(Note.AwakeningScene), NoteFile, TEXT("AwakeningScene is in cutscenes.json"));

	// У каждого шага обучения, который где-то идёт, есть текст; строки держатся и печатаются не мгновенно.
	const TCHAR* TutorialFile = TEXT("tutorial.json");
	const auto HasText = [this](ETutorStep Step) { return Tutorial.Steps.ContainsByPredicate([Step](const FTutorStepData& Data) { return Data.Step == Step && !Data.Text.IsEmpty(); }); };
	bLoaded &= Require(Tutorial.ReadSeconds > 0 && Tutorial.DoneSeconds > 0 && Tutorial.CharsPerSecond > 0, TutorialFile, TEXT("ReadSeconds, DoneSeconds, CharsPerSecond > 0"));
	bLoaded &= Require(HasText(ETutorStep::Power) && HasText(ETutorStep::Broken), TutorialFile, TEXT("Power and Broken have a text: they stand in for a step whose device has no power or is broken"));
	for (const ETutorStep Step : Tutorial.Notes)
	{
		bLoaded &= Require(HasText(Step), TutorialFile, UEnum::GetValueAsString(Step) + TEXT(" in Notes has a text"));
	}
	for (const FWatchData& Watch : WatchList.Watches)
	{
		for (const ETutorStep Step : Watch.Lessons)
		{
			bLoaded &= Require(HasText(Step), TutorialFile, Watch.Title + TEXT(": lesson ") + UEnum::GetValueAsString(Step) + TEXT(" has a text"));
		}
	}

	// Финал показывает концовку по Id.
	const TCHAR* EndingFile = TEXT("endings.json");
	bLoaded &= Require(EndingList.Endings.ContainsByPredicate([](const FEndingData& Ending) { return Ending.Id == TEXT("escape"); }), EndingFile, TEXT("there is an ending with Id escape"));

	// Материал делит координаты на размер повтора: ноль дал бы деление на ноль. Набор карт детали должен быть в списке.
	const TCHAR* SurfaceFile = TEXT("surfaces.json");
	bLoaded &= Require(SurfaceList.ScratchTileCm > 0, SurfaceFile, TEXT("ScratchTileCm > 0"));
	for (const FSkinData& Skin : SurfaceList.Skins)
	{
		bLoaded &= Require(Skin.TileCm > 0, SurfaceFile, Skin.Id + TEXT(": TileCm > 0"));
	}
	for (const FSurfaceData& Surface : SurfaceList.Surfaces)
	{
		const bool bSkinKnown = SurfaceList.Skins.ContainsByPredicate([&Surface](const FSkinData& Skin) { return Skin.Id == Surface.Skin; });
		bLoaded &= Require(bSkinKnown, SurfaceFile, Surface.Part + TEXT(": Skin is in Skins"));
	}

	// В материале моря ровно четыре волны; длина и периоды качки делят время и расстояние.
	const TCHAR* SeaFile = TEXT("sea.json");
	bLoaded &= Require(Sea.Waves.Num() == 4, SeaFile, TEXT("exactly 4 Waves"));
	for (const FSeaWaveData& Wave : Sea.Waves)
	{
		bLoaded &= Require(Wave.LengthCm > 0, SeaFile, TEXT("Waves: LengthCm > 0"));
	}
	bLoaded &= Require(Sea.RippleLengthCm > 0 && Sea.WaveFadeCm > 0, SeaFile, TEXT("RippleLengthCm > 0, WaveFadeCm > 0"));
	bLoaded &= Require(Sea.RollSeconds > 0 && Sea.PitchSeconds > 0, SeaFile, TEXT("RollSeconds > 0, PitchSeconds > 0"));

	// Главное меню: судно идёт (делим на ход и длины волн курса), этапы названы, первый — с первой вахты, у каждого
	// известный вид судна; времена прихода монстра не нулевые.
	const TCHAR* MenuFile = TEXT("menu.json");
	bLoaded &= Require(Menu.ShipSpeedCm > 0 && Menu.LengthACm > 0 && Menu.LengthBCm > 0 && Menu.LoopRadiusCm > 0 && Menu.UnderwaySeconds > 0,
		MenuFile, TEXT("ShipSpeedCm, LengthACm, LengthBCm, LoopRadiusCm, UnderwaySeconds > 0"));
	bLoaded &= Require(Menu.AheadCm > 0 && Menu.BehindCm > 0, MenuFile, TEXT("AheadCm, BehindCm > 0"));
	bLoaded &= Require(Menu.DifficultyLevels.Num() == DifficultyCount, MenuFile, TEXT("DifficultyLevels: three names (easy, medium, hard)"));
	bLoaded &= Require(Menu.DreadSeconds > 0 && Menu.StopSeconds > 0 && Menu.HushSeconds > 0 && Menu.SitSeconds > 0 && Menu.SitMaxSeconds >= Menu.SitSeconds
		&& Menu.QuietSeconds > 0 && Menu.AfterSeconds > 0 && Menu.StartSeconds > 0 && Menu.MouseLoudShare > 0 && Menu.LeaveSeconds > 0,
		MenuFile, TEXT("all *Seconds > 0, SitMaxSeconds >= SitSeconds, MouseLoudShare > 0"));
	bLoaded &= Require(Menu.Stages.ContainsByPredicate([](const FMenuStageData& Stage) { return Stage.Ending.IsEmpty() && Stage.FromWatch == 0; }),
		MenuFile, TEXT("there is a voyage stage with FromWatch 0"));
	const TArray<FString> MenuShips = { MenuShipIds::Sail, MenuShipIds::Loop, MenuShipIds::Drift, MenuShipIds::Moored };
	for (const FMenuStageData& Stage : Menu.Stages)
	{
		bLoaded &= Require(MenuShips.Contains(Stage.Ship), MenuFile, Stage.Id + TEXT(": Ship is sail, loop, drift or moored"));
		bLoaded &= Require(Stage.CellCm > 0, MenuFile, Stage.Id + TEXT(": CellCm > 0"));
		bLoaded &= Require(Stage.PropChance <= 0 || Stage.Props.Num() > 0, MenuFile, Stage.Id + TEXT(": a stage with PropChance has Props"));
		bLoaded &= Require(Stage.Ending.IsEmpty() || EndingList.Endings.ContainsByPredicate([&Stage](const FEndingData& Ending) { return Ending.Id == Stage.Ending; }),
			MenuFile, Stage.Id + TEXT(": Ending is empty or is in endings.json"));
	}

	// Английский: те же данные, строки переведены по en.json. Перевода нет — строка остаётся русской, в логе предупреждение.
	MissingTranslations.Reset();
	if (bLoaded && Language == TEXT("en"))
	{
		FTranslationList English;
		bLoaded &= LoadDataFile(TEXT("en.json"), English);
		const TMap<FString, FString>& Map = English.Translations;
		TranslateStruct(FLabelData::StaticStruct(), &Labels, Map, MissingTranslations);
		TranslateStruct(FSignalList::StaticStruct(), &SignalList, Map, MissingTranslations);
		TranslateStruct(FWatchList::StaticStruct(), &WatchList, Map, MissingTranslations);
		TranslateStruct(FUpgradeList::StaticStruct(), &UpgradeList, Map, MissingTranslations);
		TranslateStruct(FItemList::StaticStruct(), &ItemList, Map, MissingTranslations);
		TranslateStruct(FEndingList::StaticStruct(), &EndingList, Map, MissingTranslations);
		TranslateStruct(FSceneList::StaticStruct(), &SceneList, Map, MissingTranslations);
		TranslateStruct(FNoteData::StaticStruct(), &Note, Map, MissingTranslations);
		TranslateStruct(FTutorialData::StaticStruct(), &Tutorial, Map, MissingTranslations);
		TranslateStruct(FMenuData::StaticStruct(), &Menu, Map, MissingTranslations);
		for (const FString& Text : MissingTranslations)
		{
			UE_LOG(LogUnmoored, Warning, TEXT("No English for: %s"), *Text);
		}
	}

	// Побудка печатается в темпе записи радио на языке игры: длина текста делится на длину записи.
	for (FWatchData& Watch : WatchList.Watches)
	{
		Watch.WakeSeconds = Watch.WakeClip.IsEmpty() ? 0.f : GetWaveSeconds(GetClipPath(Watch.WakeClip));
	}

	if (bLoaded)
	{
		UE_LOG(LogUnmoored, Display, TEXT("Game data loaded (%s): %d signals, %d watches"), *Language, SignalList.Signals.Num(), WatchList.Watches.Num());
	}
	return bLoaded;
}
