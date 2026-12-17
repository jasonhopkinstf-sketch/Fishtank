using UnrealBuildTool;

// Editor-only tools: the commandlet that builds the materials and the sea's meshes as assets.
public class FishtankEditor : ModuleRules
{
	public FishtankEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Fishtank", "UnrealEd", "AssetTools", "AssetRegistry", "MaterialEditor", "MeshDescription", "StaticMeshDescription", "PhysicsCore"
		});
	}
}
