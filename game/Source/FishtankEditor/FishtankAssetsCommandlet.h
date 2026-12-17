#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "FishtankAssetsCommandlet.generated.h"

/**
 * Builds the sea's materials and meshes from Content/Layout/sea.json into Content/Fishtank/Generated.
 * Run by Tools/build-assets.cmd:  UnrealEditor-Cmd.exe Fishtank.uproject -run=FishtankAssets
 */
UCLASS()
class UFishtankAssetsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UFishtankAssetsCommandlet();
	virtual int32 Main(const FString& Params) override;
};
