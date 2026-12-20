using UnrealBuildTool;

public class Fishtank : ModuleRules
{
	public Fishtank(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Each file compiled by itself, as in Earthwalk: joined ("unity") builds let small helpers of the same name clash.
		bUseUnity = false;
		// The headers sit beside the .cpp files (no Public folder), so other modules, such as FishtankEditor's
		// commandlet, need this folder on their include path to find SeaLayout.h and SeaMeshAsset.h.
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "DeveloperSettings", "ProceduralMeshComponent"
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json", "MeshDescription", "StaticMeshDescription", "Slate", "SlateCore", "AssetRegistry"
		});
	}
}
