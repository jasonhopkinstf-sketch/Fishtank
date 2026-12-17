#pragma once

#include "CoreMinimal.h"
#include "SeaMesh.h"

class UMaterialInterface;
class UStaticMesh;
struct FMeshDescription;

namespace SeaMeshAsset
{
	/** Fills a mesh description (one material slot) from a sea mesh. */
	FISHTANK_API void ToMeshDescription(const FSeaMesh& Mesh, FMeshDescription& Out);
	/** A static mesh made while the game runs (not saved), for when the editor hasn't built one. */
	FISHTANK_API UStaticMesh* MakeTransient(const FSeaMesh& Mesh, UMaterialInterface* Material, UObject* Outer, bool bCollision);

	/** Where the editor saves what it builds, and the names it gives them. */
	FISHTANK_API FString MeshPath(const FString& Name);
	FISHTANK_API FString MaterialPath(const FString& Name);
	FISHTANK_API UStaticMesh* LoadBuiltMesh(const FString& Name);
	/** A material the editor built, or the engine's plain grey one. */
	FISHTANK_API UMaterialInterface* LoadMaterial(const FString& Name);
	/** One line per material asked for so far, saying whether it was found. */
	FISHTANK_API FString DescribeMaterialLoads();
}
