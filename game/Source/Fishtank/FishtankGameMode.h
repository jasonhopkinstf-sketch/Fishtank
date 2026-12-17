#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SeaLayout.h"
#include "FishtankGameMode.generated.h"

class AFishPawn;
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

private:
	void SpawnWater();
	void DressPlayer(AFishPawn* Pawn);
	/** Light from the water around dims with depth: set from how deep the camera is. */
	void SetDepthLight();

	UPROPERTY()
	TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> FillLight;
	UPROPERTY()
	TObjectPtr<UExponentialHeightFogComponent> WaterFog;
	UPROPERTY()
	TObjectPtr<APostProcessVolume> Post;

	FSeaLayout Layout;
	bool bLayoutOk = false;

	// For a screenshot from the command line: -FTShot=C:\path\shot.png -FTCam=x,y,z,yaw,pitch (metres, degrees).
	FString ShotPath;
	FVector ShotSpot = FVector::ZeroVector;
	FRotator ShotView = FRotator::ZeroRotator;
	bool bShotCam = false;
	float Clock = 0.f;
	int32 ShotStage = 0;
};
