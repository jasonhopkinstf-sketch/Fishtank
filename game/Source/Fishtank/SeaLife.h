#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SeaLayout.h"
#include "SeaLife.generated.h"

class UInstancedStaticMeshComponent;

/**
 * The fish of the cove, one swarm per group in the layout. Each fish steers like a flock (keep apart, line up,
 * stay together), keeps to its depth and home, swings round rock, and hunters chase smaller fish, who scatter.
 * This is the first step towards the fish having their own traits and goals.
 */
UCLASS()
class FISHTANK_API ASeaLife : public AActor
{
	GENERATED_BODY()

public:
	ASeaLife();
	void Build(const FSeaLayout& Layout);
	/** How many fish swim in the cove (for the settings note). */
	int32 CountFish() const;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FFish
	{
		FVector P;
		FVector V;
		FRotator R;
		float Wander = 0.f;
	};
	struct FSwarm
	{
		FSeaGroup Group;
		FSeaSpecies Species;
		bool bHunter = false;
		bool bBottom = false;
		TArray<FFish> Fish;
		UInstancedStaticMeshComponent* Mesh = nullptr;
		TArray<FTransform> Transforms;
		TArray<int32> Rocks; // 0.2.1: the rocks near this swarm's home, so each fish checks a few dozen, not all of them
	};

	void StepSwarm(FSwarm& S, float Dt, int32 SwarmIndex);
	void StepSnow(float Dt);

	const FSeaLayout* Layout = nullptr; // owned by the game mode, which outlives this
	TArray<FSwarm> Swarms;
	TArray<FVector> HunterSpots;        // where hunters are this frame
	FVector PlayerSpot = FVector(1e9);
	int32 Frame = 0;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Snow;
	TArray<FVector> SnowSpots;
};
