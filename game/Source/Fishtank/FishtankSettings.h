#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "FishtankSettings.generated.h"

/** Settings kept in Config/DefaultGame.ini (and the player's own Saved/Config). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Fishtank"))
class FISHTANK_API UFishtankSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Which species the player swims as (an id from Layout/sea.json). */
	UPROPERTY(Config, EditAnywhere, Category = "Player")
	FString Species = TEXT("reef_snapper");

	UPROPERTY(Config, EditAnywhere, Category = "Player")
	float MouseSensitivity = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Player")
	bool bInvertMouseY = false;

	/** How thick the water looks: 1 is about 25 to 30 metres of visibility near the surface. */
	UPROPERTY(Config, EditAnywhere, Category = "Look")
	float WaterDensity = 1.f;
};
