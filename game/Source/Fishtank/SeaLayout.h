#pragma once

#include "CoreMinimal.h"
#include "SeaMesh.h"

/**
 * What a piece of the sea is drawn with. Each kind has its own material. 0.3.1: Life is what sways (anemones, fans,
 * weed); Coral is hard coral, sponges and urchins, which stay still, so their material moves no vertices (cheaper,
 * and their shadows can be kept from frame to frame).
 */
enum class ESeaSurface : uint8 { Floor, Rock, Kelp, Life, Wreck, Coral };

/** One piece of the fixed sea: a mesh already in world space (centimetres). */
struct FSeaPiece
{
	FString Name;          // also the name of its mesh asset: SM_<Name>
	ESeaSurface Surface = ESeaSurface::Rock;
	bool bCollision = true;
	// 0.3.1, for coral: whether it casts a shadow, how far away it stops being drawn (cm, 0 never), whether a phone
	// leaves it out, and whether it may be missing from the editor's build (a coral area's cell can come out empty).
	bool bShadow = true;
	float CullDistance = 0.f;
	bool bPhoneExtra = false;
	bool bOptional = false;
	// 0.3.4: for a phone-extra piece of small coral (not the big, shadow-casting kind), the distance (cm) within which a
	// phone still draws it; 0 leaves it out on a phone. So a phone keeps the reef round you full and thins it far off.
	float PhoneNearCull = 0.f;
	FSeaMesh Mesh;
};

/** A species from the layout: how it looks and how it behaves. */
struct FSeaSpecies
{
	FString Id;
	FString Name;
	FString Body = TEXT("fish");   // fish, ray
	SeaShapes::FFishLook Look;
	float RaySpan = 120.f;
	float Speed = 80.f;            // cm/s cruising
	float Schooling = 1.f;         // 0 alone, 1 tight school
	FString Role = TEXT("prey");   // prey, hunter, bottom
	FString Habit;                 // 0.2.3: "", "territorial" (guards a spot) or "curious" (follows you a while)
	float WiggleRate = 8.f;        // tail beats, radians per second
};

/** Where a group of one species lives in the sea. */
struct FSeaGroup
{
	FString Species;
	int32 Count = 10;
	FVector Home = FVector::ZeroVector;  // cm, world
	float Radius = 2000.f;               // cm
	float MinDepth = 100.f, MaxDepth = 3000.f; // cm below the surface
};

/** 0.2.4: a group of creatures that live on the bottom: crabs, crayfish, octopus or sea stars. */
struct FSeaCrawlerGroup
{
	FString Kind = TEXT("crab");          // crab, crayfish, octopus, star
	int32 Count = 10;
	FVector Home = FVector::ZeroVector;   // cm, world (Z unused)
	float Radius = 2000.f;                // cm
	FVector2f Size = FVector2f(10.f, 20.f); // cm, length (octopus and sea star: across)
	TArray<FLinearColor> Colours;
};

/** A named place for the map (0.2.0): a feature in sea.json with a "label". */
struct FSeaLandmark
{
	FString Label;
	FVector2D At = FVector2D::ZeroVector; // cm, world
};

/** A rock as the layout sees it: an ellipsoid (for placing things on it and for fish to steer round). */
struct FSeaObstacle
{
	FVector Centre = FVector::ZeroVector;
	FVector Radii = FVector(100.f);
	float Yaw = 0.f; // degrees
	// For rocks the layout builds: which feature placed it, and how to cut it. Feature < 0: steer round only.
	int32 Feature = -1;
	int32 Seed = 0;
	float Roughness = 0.35f;
	/** 0.3.3: how much the rock is pulled in below its middle (SeaShapes::Rock), for overhangs. */
	float Undercut = 0.f;
};

/**
 * The fixed sea, read from Content/Layout/sea.json. The same file always gives the same sea: it is turned into
 * meshes in the editor (Tools/build-assets.cmd) and the game falls back to building them itself if those are missing.
 * Distances in the file are metres; everything here is centimetres, with the sea's surface at Z = 0.
 */
class FISHTANK_API FSeaLayout
{
public:
	/** Reads the layout. Returns false (and says why) if the file is missing or broken. */
	bool Load(const FString& JsonPath, FString& OutError);
	/** Reads Content/Layout/sea.json from the project (or the packaged game). */
	bool LoadDefault(FString& OutError);
	static FString DefaultPath();
	/**
	 * 0.3.0: a phone draws one coral in every this many. BuildPieces puts the rest in ...More_ pieces (0.3.1:
	 * ReefMore_, CoralMore_, SoftMore_), which ASeaWorld leaves out on a phone. 0.3.4: the default; a coral area's
	 * "phoneKeep" in sea.json sets its own (1 keeps all of it on a phone).
	 */
	static constexpr int32 PhoneCoralKeep = 3;
	/**
	 * 0.3.4: a phone dropped the ...More_ pieces everywhere, so its start view lost most of the small coral on the rocks
	 * close by. Now it keeps the small ones (Coral and Soft, not Reef) but draws them only while their cell's middle
	 * is within this distance (cm): the coral round you is as full as on a PC and only the far reef is thinned.
	 */
	static constexpr float PhoneNearCoral = 3200.f;
	/**
	 * 0.3.1: coral is cut into pieces by square cells this wide (cm), and by kind: Reef_ (hard coral at least
	 * BigCoral across, casting shadows), Coral_ (smaller hard coral, no shadow) and Soft_ (what sways, no shadow),
	 * each with a ...More_ twin that a phone leaves out. So far-off cells can stop being drawn.
	 */
	static constexpr float CoralCell = 2500.f;
	static constexpr float BigCoral = 110.f;
	/**
	 * 0.3.1: how high rock may come (cm, the surface is 0). Ridges in the floor ease off below RockCeiling, and no
	 * rock's highest point (with its bumps) is above RockTop, so nothing solid breaks the surface or comes within a
	 * metre of it.
	 */
	static constexpr float RockCeiling = -170.f;
	static constexpr float RockTop = -120.f;

	/** The sand and rock under the water at X, Y (no rocks on top): Z in cm, negative below the surface. */
	float SeabedZ(float X, float Y) const;
	/** The top of whatever is at X, Y: the seabed or a rock on it. */
	float GroundZ(float X, float Y) const;
	/**
	 * Every piece of the sea, built. Takes a few seconds for the whole cove. Without geometry it only names the
	 * pieces (to find meshes that the editor already built).
	 */
	TArray<FSeaPiece> BuildPieces(bool bWithGeometry = true) const;
	/**
	 * 0.3.0: Count spots on the reef for extra coral (ASeaWorld::AddScannedCoral), shared out among the layout's coral
	 * features (weed left out) by each one's count, keeping clear of what each avoids. X, Y and the ground's Z, in cm.
	 * 0.3.1: in clumps on the rocks, like the generated coral (CoralPlan).
	 */
	TArray<FVector> CoralSpots(int32 Count, int32 Seed) const;
	/** Meshes for each species, nose along +X. */
	FSeaMesh BuildSpecies(const FSeaSpecies& Species) const;

	const TArray<FSeaSpecies>& GetSpecies() const { return Species; }
	const TArray<FSeaGroup>& GetGroups() const { return Groups; }
	const TArray<FSeaCrawlerGroup>& GetCrawlers() const { return Crawlers; }
	const TArray<FSeaObstacle>& GetObstacles() const { return Obstacles; }
	const TArray<FSeaLandmark>& GetLandmarks() const { return Landmarks; }
	const FSeaSpecies* FindSpecies(const FString& Id) const;
	/** Where the player starts, and which way they face (yaw, degrees). */
	FVector GetStart() const { return Start; }
	float GetStartYaw() const { return StartYaw; }
	/** The part of the sea the player may swim in (cm). */
	FBox GetBounds() const { return Bounds; }

private:
	struct FRidge { FVector2D A, B; float Width = 1000.f, Height = 0.f, Rock = 1.f; };
	/** 0.3.1: one piece of a coral area's plan: where, how big, which of the area's kinds and colours. */
	struct FCoralSpot
	{
		FVector2D At;
		float Size = 50.f;
		int32 Kind = 0;
		int32 Colour = 0;
		int32 Index = 0;
		/** 0.3.3: on a rock's side: which rock (an index into Obstacles, -1 for a spot stood on from above). */
		int32 Rock = -1;
		/** 0.3.3: and where on it, as a direction from its middle in the rock's own frame (see SeaShapes::RockPoint). */
		FVector3f Dir = FVector3f::UpVector;
	};
	/**
	 * 0.3.1: where a coral area's pieces go. They grow in clumps ("clusters", each "spread" metres across), most
	 * clumps on the rocks in or beside the area ("onRock", the share of them) and the rest on the area's own spots;
	 * the biggest pieces sit in the middle of a clump, and most of a clump is one kind and one colour. "pieces"
	 * (or "count") is how many. Count >= 0 overrides that.
	 */
	TArray<FCoralSpot> CoralPlan(const TSharedPtr<class FJsonObject>& O, int32 Seed, int32 Count = -1) const;
	/**
	 * 0.3.3: where a side spot's coral stands on its rock (cm, world) and which way is out from the rock there, or
	 * false if that place is buried in the sand or inside another rock.
	 */
	bool SideSpot(const FCoralSpot& Spot, FVector3f& OutAt, FVector3f& OutOut) const;
	void PlaceRocks();
	/**
	 * 0.3.3: CapVary (cm) is how far below RockTop this rock's highest point may be held, varying along the reef and
	 * from rock to rock, so reef tops make a skyline rather than one flat level; Undercut makes an overhang.
	 */
	void AddRock(int32 Feature, const FVector2D& At, const FVector& Radii, float Yaw, float Sink, bool bPile, float Lift, int32 Seed, float Roughness, float Undercut = 0.f, float CapVary = 0.f);
	float RidgeLift(float X, float Y, float* OutRockiness = nullptr) const;

	TSharedPtr<class FJsonObject> Root;
	TArray<TSharedPtr<class FJsonValue>> Features;
	TArray<FRidge> Ridges;
	TArray<FVector2D> Profile;          // (y, z) in cm along the bay
	TArray<FSeaSpecies> Species;
	TArray<FSeaGroup> Groups;
	TArray<FSeaCrawlerGroup> Crawlers;  // 0.2.4
	TArray<FSeaObstacle> Obstacles;     // filled by Load, from the rock features
	TArray<FSeaLandmark> Landmarks;     // filled by Load, from features with a label
	FVector Start = FVector(0, -6000, -300);
	float StartYaw = 90.f;
	FBox Bounds = FBox(FVector(-12000, -10000, -6000), FVector(12000, 12000, -30));
	FBox2D FloorBox = FBox2D(FVector2D(-15000, -10000), FVector2D(15000, 15000));
	float FloorCell = 50.f;
	int32 FloorTiles = 6;
};
