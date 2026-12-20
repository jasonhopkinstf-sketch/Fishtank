#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "FishtankSettings.generated.h"

/**
 * 0.2.7: the phone build. On a phone the game draws touch help in place of keyboard keys, reads Unreal's on-screen
 * thumb sticks, and thins out the fish and bottom life so the phone keeps up. -FTPhone on Windows runs the same
 * choices on a PC, for testing.
 */
namespace FishtankPhone
{
	inline bool IsPhone()
	{
#if PLATFORM_ANDROID || PLATFORM_IOS
		return true;
#else
		static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("FTPhone"));
		return bTest;
#endif
	}

	/** How many of a group to make: all of them on a PC, one in every Keep on a phone (at least one). */
	inline int32 Thin(int32 Count, int32 Keep)
	{
		return IsPhone() ? FMath::Max(Count > 0 ? 1 : 0, Count / FMath::Max(Keep, 1)) : Count;
	}
}

/** Settings kept in Config/DefaultGame.ini (and the player's own Saved/Config). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Fishtank"))
class FISHTANK_API UFishtankSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Which species the player swims as (an id from Layout/sea.json). */
	UPROPERTY(Config, EditAnywhere, Category = "Player")
	FString Species = TEXT("reef_snapper");

	/**
	 * 0.3.1: which detailed fish (HeroFish.h) the player looks like: 0 the test fish, 1 Goldline, 2 Emberband,
	 * 3 Duskfin, 4 Limelace; -1 keeps the plain fish of Species. Its size and speed still come from Species.
	 * -FTPlayerFish=N overrides it for a run.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Player")
	int32 PlayerFish = 1;

	UPROPERTY(Config, EditAnywhere, Category = "Player")
	float MouseSensitivity = 1.f;

	UPROPERTY(Config, EditAnywhere, Category = "Player")
	bool bInvertMouseY = false;

	/** How thick the water looks: 1 is about 45 to 50 metres of visibility near the surface (0.3.0; was 25 to 30). */
	UPROPERTY(Config, EditAnywhere, Category = "Look")
	float WaterDensity = 1.f;
};
