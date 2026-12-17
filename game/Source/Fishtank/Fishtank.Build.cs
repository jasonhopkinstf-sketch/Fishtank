using UnrealBuildTool;

public class Fishtank : ModuleRules
{
	public Fishtank(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Each file compiled by itself, as in Earthwalk: joined ("unity") builds let small helpers of the same name clash.
		bUseUnity = false;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "DeveloperSettings", "ProceduralMeshComponent"
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json", "MeshDescription", "StaticMeshDescription", "Slate", "SlateCore"
		});
	}
}
