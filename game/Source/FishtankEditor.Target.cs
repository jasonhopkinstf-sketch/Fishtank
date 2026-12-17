using UnrealBuildTool;

public class FishtankEditorTarget : TargetRules
{
	public FishtankEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Fishtank", "FishtankEditor" });
	}
}
