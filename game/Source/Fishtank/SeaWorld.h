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
	/** True when every piece came from the editor's build (the fast, full-quality path). */
	bool UsedBuiltMeshes() const { return bAllBuilt; }

private:
	UMaterialInterface* MaterialFor(uint8 Surface) const;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	bool bAllBuilt = false;
};
