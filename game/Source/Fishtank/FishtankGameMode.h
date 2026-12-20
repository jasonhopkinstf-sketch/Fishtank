#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SeaLayout.h"
#include "FishtankGameMode.generated.h"

class AFishPawn;
class ASeaLife;
class ASeaCrawlers;
class AHeroFish;
class AGlassBoat;
class APostProcessVolume;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class USkyLightComponent;

/** Sets up the sea: reads the layout, places the world, the fish, the light and the water. */
UCLASS()
class FISHTANK_API AFishtankGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFishtankGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** The sea's layout, for the map (0.2.0); null if it didn't load. */
	const FSeaLayout* GetLayout() const { return bLayoutOk ? &Layout : nullptr; }
	/** True while the game is only taking a screenshot (nothing is drawn over the picture). */
	bool IsTakingShot() const { return !ShotPath.IsEmpty() && !bShotHud; }
	/** 0.3.0, for the map's markers: the fish and the bottom life (either may be null when switched off). */
	ASeaLife* GetLife() const;
	ASeaCrawlers* GetCrawlers() const;
	/** 0.3.0: the glass-bottom boat (null when switched off with -FTOff=boat). */
	AGlassBoat* GetBoat() const;
	/** 0.3.1: -FTMap, for screenshots: start with the big map open (with -FTShot, add -FTHud so it is drawn). */
	bool StartsWithBigMap() const { return bStartMap; }

private:
	void SpawnWater();
	void DressPlayer(AFishPawn* Pawn);
	void HideSeaPartsForTest(AActor* Sea) const;
	/** Light from the water around dims with depth: set from how deep the camera is. */
	void SetDepthLight();
	/** 0.3.0: once the player's fish is in, the -FTView, -FTBoat and -FTMapGo test switches (0.3.2: and -FTDrag). */
	void ApplyStartSwitches();
	/** With a screenshot, writes the render settings beside it, so a packaged run can be compared with the editor's. */
	void WriteSettingsNote() const;

	UPROPERTY()
	TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> FillLight;
	UPROPERTY()
	TObjectPtr<UExponentialHeightFogComponent> WaterFog;
	UPROPERTY()
	TObjectPtr<APostProcessVolume> Post;
	UPROPERTY()
	TObjectPtr<ASeaLife> Life;
	UPROPERTY()
	TObjectPtr<ASeaCrawlers> Crawlers; // 0.2.4
	UPROPERTY()
	TObjectPtr<AGlassBoat> Boat; // 0.3.0
	/** -FTHero: the detail test fish, held side-on in front of the camera (see HeroFish.h). */
	UPROPERTY()
	TObjectPtr<AHeroFish> Hero;

	FSeaLayout Layout;
	bool bLayoutOk = false;

	// For a screenshot from the command line: -FTShot=C:\path\shot.png -FTCam=x,y,z,yaw,pitch (metres, degrees).
	FString ShotPath;
	FVector ShotSpot = FVector::ZeroVector;
	FRotator ShotView = FRotator::ZeroRotator;
	bool bShotCam = false;
	bool bShotHud = false; // -FTHud: keep the controls and map in the screenshot (0.2.0)
	// 0.3.0, for screenshots of the new round: -FTView=N starts in camera view N (0.3.3: 0 three-quarter, 1 close up, 2 side-on,
	// 3 slow orbit), -FTBoat starts aboard the glass-bottom boat, and -FTMapGo=x,y (metres, as in sea.json) starts a
	// trip to that spot as if it was picked on the big map. With -FTCam the trip starts from the -FTCam spot.
	int32 StartView = -1;
	bool bStartBoat = false;
	bool bStartMap = false; // 0.3.1: -FTMap
	bool bStartMapGo = false;
	FVector2D StartMapGo = FVector2D::ZeroVector; // cm
	// 0.3.2: -FTDrag=dx,dy, a phone drag held all the time (screen heights), from the -FTCam spot if there is one.
	bool bStartDrag = false;
	FVector2D StartDrag = FVector2D::ZeroVector;
	float StartDragFor = 0.f; // 0.3.3: -FTDragFor=seconds, how long the -FTDrag drag is held (0: for ever)
	bool bStartDone = false;
	// 0.1.9: parts of the water's look switched off for a test shot, to find which part looks different once packaged:
	// -FTOff=fog,volfog,sky,fill,caustics,dome,surface,lumen,post,fixedexposure (any of them, comma-separated).
	// 0.2.2 adds player,playershadow,floorshadow,rockshadow,kelp,coral,wreck for the shadow tests; 0.2.4 floorfix (the seabed
	// casts its shadow again: floorshadow is now always on) and crawlers (the crabs, crayfish, octopus and sea stars that move).
	// 0.3.1 smrtfix: the virtual shadow maps extend steep surfaces again (Unreal's default), for the rock shadow test.
	TSet<FString> Off;
	/** 0.2.1 frame-rate tests: console settings from -FTCvars="name=value;name=value", applied at start. */
	TArray<TPair<FString, FString>> TestCvars;
	/**
	 * 0.2.2: the sun's width in degrees; -FTSunAngle=x overrides it for tests. 0.3.3: 2.5 (was 1). Light under water is
	 * spread out, so shadows should be soft; at 1 degree they were hard, showing the shadow map's steps and straight
	 * edges (the blocky shadows seen through the boat's glass). 0.2.2 narrowed it because the seabed shadowed itself in
	 * saw-edged patches with a wide sun, but since 0.2.4 the seabed casts no shadow at all. 0.3.4: 3.5, softer again
	 * (the boat view's rock shadows were still hard-edged polygons), with coarser shadow pages (StartPlay).
	 */
	float SunAngle = 3.5f;
	bool IsOff(const TCHAR* Part) const { return Off.Contains(Part); }
	float Clock = 0.f;
	int32 ShotStage = 0;
	// 0.2.1: frame times from 3 to 8 seconds into a screenshot run, for the frame rate in the settings note.
	TArray<float> FrameTimes;
};
