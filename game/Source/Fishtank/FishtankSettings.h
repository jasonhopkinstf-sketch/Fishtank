#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "FishtankSettings.generated.h"

/**
 * 0.2.7: the phone build. On a phone the game draws touch help in place of keyboard keys and thins out the fish and
 * bottom life so the phone keeps up. -FTPhone on Windows runs the same choices on a PC, for testing. 0.3.2: on a
 * phone you steer by dragging a finger anywhere (FishPawn), and Unreal's on-screen thumb sticks are put away unless
 * asked for (UseSticks, below).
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

	/**
	 * 0.3.2: on a phone, Unreal's two on-screen thumb sticks (left swims, right turns, as in 0.2.7 to 0.3.1) in place
	 * of drag steering. Off by default; -FTSticks turns them on for a run.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Player")
	bool bTouchSticks = false;

	UPROPERTY(Config, EditAnywhere, Category = "Player")
	bool bInvertMouseY = false;

	/** How thick the water looks: 1 is about 45 to 50 metres of visibility near the surface (0.3.0; was 25 to 30). */
	UPROPERTY(Config, EditAnywhere, Category = "Look")
	float WaterDensity = 1.f;

	/**
	 * 0.3.3: how much work the renderer does (FishtankQuality::Level): 2 full (light shafts, Lumen's bounced light,
	 * 80% resolution), 1 lighter (no light shafts, 75%), 0 lightest (no light shafts or Lumen bounce, softer shadows,
	 * 70%). -1 picks: 0 on a phone (and with -FTPhone), 2 otherwise. -FTQuality=N overrides it for a run.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Look")
	int32 Quality = -1;
};

namespace FishtankQuality
{
	/** 0.3.3: the quality level for this run, 0 to 2 (see UFishtankSettings::Quality). */
	inline int32 Level()
	{
		static const int32 Cached = []()
		{
			int32 Q = GetDefault<UFishtankSettings>()->Quality;
			FParse::Value(FCommandLine::Get(), TEXT("FTQuality="), Q);
			if (Q < 0)
			{
				Q = FishtankPhone::IsPhone() ? 0 : 2;
			}
			return FMath::Clamp(Q, 0, 2);
		}();
		return Cached;
	}
}

namespace FishtankPhone
{
	/** 0.3.2: whether a phone shows Unreal's thumb sticks (the setting bTouchSticks, or -FTSticks) instead of drag steering. */
	inline bool UseSticks()
	{
		static const bool bParam = FParse::Param(FCommandLine::Get(), TEXT("FTSticks"));
		return bParam || GetDefault<UFishtankSettings>()->bTouchSticks;
	}
}
