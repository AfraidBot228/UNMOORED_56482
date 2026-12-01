using UnrealBuildTool;

public class UnmooredEditorTarget : TargetRules
{
	public UnmooredEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("Unmoored");
	}
}
