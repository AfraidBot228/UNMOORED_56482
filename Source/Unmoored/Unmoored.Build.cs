using UnrealBuildTool;

public class Unmoored : ModuleRules
{
	public Unmoored(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Каждый .cpp собирается отдельно. Иначе движок склеивает их в один файл, и одноимённые константы
		// из начала разных .cpp (размеры и цвета приборов) сталкиваются.
		bUseUnity = false;

		// Заголовки подключаются от корня модуля: "Bridge/BridgeRoom.h", "Game/UnmooredGameMode.h".
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore" });

		// Json и JsonUtilities читают Content/Data/*.json; UMG, Slate и SlateCore рисуют надписи на панели;
		// AudioMixer — синтезатор звука движка (USynthComponent): все звуки игры считаются в коде;
		// ProceduralMeshComponent — плагин из поставки движка: сетка воды за окнами строится кодом;
		// AnimationCore — IK двух костей: монстр кладёт ладони на фальшборт и на стекло (Bridge/MonsterBody).
		PrivateDependencyModuleNames.AddRange(new string[] { "Json", "JsonUtilities", "UMG", "Slate", "SlateCore", "AudioMixer", "ProceduralMeshComponent", "AnimationCore" });
	}
}
