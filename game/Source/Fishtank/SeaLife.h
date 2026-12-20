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
	/** 0.2.4: for the crabs and octopus on the bottom: where the big hunters are, and where fish were caught lately. */
	const TArray<FVector>& GetBigHunterSpots() const { return BigHunterSpots; }
	/** Where a fish was caught in the last 20 seconds (W: the game time it happened). */
	const TArray<FVector4>& GetRecentCatches() const { return RecentCatches; }
	/**
	 * 0.3.0, for the map: the middle of each school (one spot per group in the layout, from the fish that are there
	 * now) and where each shark is. Sharks get their own markers, so their groups have no school spot.
	 */
	void GetMapSpots(TArray<FVector>& OutSchools, TArray<FVector>& OutSharks) const;
	/** The layout has no "shark" flag: a species is a shark when its id or name says so (reef_shark, ranger_shark). */
	static bool IsShark(const FSeaSpecies& Species);
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FFish
	{
		FVector P;
		FVector V;
		FRotator R;
		float Wander = 0.f;
		// 0.2.3 interaction
		float Gone = 0.f;    // seconds until an eaten fish comes back (out of sight)
		float Full = 0.f;    // a hunter that has just eaten doesn't hunt for a while
		float Mood = 0.f;    // curious fish: > 0 following you, < 0 lost interest for a while
		float FoeTime = 0.f; // territorial fish: seconds left chasing an intruder
		FVector Spot = FVector::ZeroVector; // territorial fish: the spot it guards
		FVector Foe = FVector::ZeroVector;
	};
	/** A fish another fish can see: where it is, and which swarm and fish it is. */
	struct FSeen
	{
		FVector P;
		int32 Swarm;
		int32 Fish;
	};
	struct FSwarm
	{
		FSeaGroup Group;
		FSeaSpecies Species;
		bool bHunter = false;
		bool bBottom = false;
		bool bTerritorial = false; // 0.2.3
		bool bCurious = false;     // 0.2.3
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
	TArray<FVector> BigHunterSpots;     // 0.2.4: hunters a metre or longer
	TArray<FVector4> RecentCatches;     // 0.2.4: catches in the last 20 s, W the time
	FVector PlayerSpot = FVector(1e9);
	FVector LastPlayerSpot = FVector(1e9);
	float PlayerSpeed = 0.f;
	float PlayerExcite = 0.f;   // 0.2.3: seconds since you last swam fast through the fish, counting down
	TArray<FSeen> Wanderers;    // 0.2.3: about one fish in eight, for territorial fish to spot intruders
	TArray<FVector> ChaseSpots; // 0.2.3: territorial fish charging an intruder this frame
	void Respawn(FSwarm& S, int32 i, int32 SwarmIndex);
	int32 Frame = 0;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Snow;
	TArray<FVector> SnowSpots;
};
