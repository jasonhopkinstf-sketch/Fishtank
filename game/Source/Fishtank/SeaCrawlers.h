#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SeaLayout.h"
#include "SeaCrawlers.generated.h"

class UInstancedStaticMeshComponent;
class ASeaLife;

/**
 * 0.2.4: the life on the bottom. Crabs walk sideways over the sand, go to where a fish was just caught for the
 * scraps, and run for the nearest rock when you, a big hunter or an octopus come close. Crayfish keep to a den
 * and flick backwards with their tails when something comes at them. Octopus wander the reef, hunt crabs (and turn
 * red doing it), and squirt ink and jet away from you or a big hunter. Sea stars creep very slowly.
 */
UCLASS()
class FISHTANK_API ASeaCrawlers : public AActor
{
	GENERATED_BODY()

public:
	ASeaCrawlers();
	/** Life may be null (fish switched off): then nothing is caught nearby and no big hunters pass. */
	void Build(const FSeaLayout& Layout, ASeaLife* Life);
	int32 CountCrawlers() const;
	/** 0.3.0, for the map: where each octopus is this frame. */
	const TArray<FVector>& GetOctopusSpots() const { return OctopusSpots; }
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class EKind : uint8 { Crab, Crayfish, Octopus, Star };

	struct FCrawler
	{
		FVector P;          // on the ground (Z follows it)
		FVector Den;        // crayfish: where it lives; others: where it started
		FVector Goal;
		float Yaw = 0.f;    // degrees, which way the body faces
		float Speed = 0.f;  // cm/s now
		float Wait = 0.f;   // seconds standing still before picking a new goal
		float Gone = 0.f;   // eaten: seconds until another turns up out of sight
		float Hide = 0.f;   // crabs: seconds keeping still by a rock
		float Full = 0.f;   // octopus: seconds before it hunts again
		float Calm = 0.f;   // octopus and crayfish: seconds before it can be startled again
		float Lift = 0.f;   // height off the ground (an octopus jetting, a crayfish flicking)
		FVector Jet = FVector::ZeroVector; // cm/s, dying away
		int32 Look = 0;     // which mesh (colour) it is drawn with
		int32 Instance = 0;
		float Scale = 1.f;
		bool bRed = false;  // octopus: hunting or alarmed
	};

	struct FHerd
	{
		EKind Kind = EKind::Crab;
		FSeaCrawlerGroup Group;
		TArray<FCrawler> Crawlers;
		// One mesh per colour; an octopus has each colour drawn twice, the second all red, and shows one of them.
		TArray<UInstancedStaticMeshComponent*> Meshes;
		TArray<UInstancedStaticMeshComponent*> RedMeshes;
	};

	struct FInk
	{
		FVector P;
		float Age = 99.f;
		float Size = 1.f;
	};

	void StepHerd(FHerd& H, int32 HerdIndex, float Dt);
	void Respawn(FHerd& H, FCrawler& C, int32 i);
	void Squirt(const FVector& At);
	/** The edge of the nearest rock within Reach of P, or false. */
	bool NearestRockEdge(const FVector& P, float Reach, FVector& OutEdge) const;
	void Draw(FHerd& H, FCrawler& C, float Dt, bool bMoving);

	const FSeaLayout* Layout = nullptr;
	TWeakObjectPtr<ASeaLife> Life;
	TArray<FHerd> Herds;
	TArray<FVector> CrabSpots; // where every crab is this frame, for the octopus
	TArray<FVector> OctopusSpots;
	FVector PlayerSpot = FVector(1e9);
	FVector LastPlayerSpot = FVector(1e9);
	float PlayerSpeed = 0.f;
	int32 Frame = 0;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> InkMesh;
	TArray<FInk> Inks;
	int32 NextInk = 0;
};
