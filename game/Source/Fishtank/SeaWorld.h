#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SeaWorld.generated.h"

class FSeaLayout;
class UMaterialInterface;

/** The fixed sea: floor, rock, reef, wreck, kelp and coral, as laid out in Layout/sea.json. */
UCLASS()
class FISHTANK_API ASeaWorld : public AActor
{
	GENERATED_BODY()

public:
	ASeaWorld();
	/** Puts the sea in place: the editor's built meshes where they exist, otherwise builds them here. */
	void Build(const FSeaLayout& Layout);
	/**
	 * 0.3.0: scanned coral. If the project holds coral, sponge or anemone static meshes under /Game/Megascans or
	 * /Game/Fab (Megascans packs from Fab, kept out of git), scatters some over the reef beside the generated coral,
	 * brightened where their materials have a tint or brightness setting. With none, it does nothing. Returns how many
	 * were placed.
	 */
	int32 AddScannedCoral(const FSeaLayout& Layout);
	/** True when every piece came from the editor's build (the fast, full-quality path). */
	bool UsedBuiltMeshes() const { return bAllBuilt; }

private:
	UMaterialInterface* MaterialFor(uint8 Surface) const;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	bool bAllBuilt = false;
};
