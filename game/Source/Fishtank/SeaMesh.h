#pragma once

#include "CoreMinimal.h"

/**
 * A piece of the sea's geometry, in centimetres, before it becomes a mesh. Everything here is pure: the same
 * numbers in always give the same shape out, so the sea is the same on every computer and every time it is built.
 *
 * UV0.x is a number of the piece's own (kelp: which plant, for its own sway), UV0.y how far up the piece it is
 * (kelp: 0 at the holdfast, 1 at the tip). Colour carries what the material needs to know: on the sea floor, red
 * is how sandy it is; on life (sponges, kina) it is the paint itself.
 */
struct FISHTANK_API FSeaMesh
{
	TArray<FVector3f> P;
	TArray<FVector3f> N;
	TArray<FVector2f> UV;
	TArray<FLinearColor> C;
	TArray<int32> I;

	int32 Add(const FVector3f& Position, const FVector2f& Uv = FVector2f::ZeroVector, const FLinearColor& Colour = FLinearColor::White);
	void Tri(int32 A, int32 B, int32 Cc);
	void Quad(int32 A, int32 B, int32 Cc, int32 D);
	/** Smooth normals from the triangles (corners shared between triangles are averaged). */
	void ComputeNormals();
	/**
	 * 0.3.3: softens shading without moving any corner: each normal is averaged with its neighbours' Passes times.
	 * Rock read as faceted where its noise was finer than its triangles; this blurs those creases in the light.
	 */
	void SmoothNormals(int32 Passes);
	void Append(const FSeaMesh& Other);
	void Transform(const FTransform3f& T);
	bool IsEmpty() const { return I.Num() == 0; }
	int32 Num() const { return P.Num(); }
};

/** Deterministic noise: the same point and seed always give the same value. */
namespace SeaNoise
{
	FISHTANK_API float Hash(int32 X, int32 Y, int32 Z, int32 Seed);
	/** Smooth noise in -1..1. */
	FISHTANK_API float Value(const FVector3f& P, int32 Seed);
	/** Several octaves of Value, in about -1..1. */
	FISHTANK_API float Fbm(const FVector3f& P, int32 Octaves, int32 Seed);
	/** Sharp-crested noise in 0..1, for rock that has broken along lines. */
	FISHTANK_API float Ridged(const FVector3f& P, int32 Octaves, int32 Seed);
	/** A random number in 0..1 for a whole number and a seed (for scattering things). */
	FISHTANK_API float Rand(int32 N, int32 Seed);
}

/** The shapes the sea is built from. Sizes in centimetres; Seed makes each rock its own. */
namespace SeaShapes
{
	/**
	 * A rock: a sphere stretched to Radii, then broken up so no two are alike. Detail is how finely it is cut (3 to 5).
	 * 0.3.3: Undercut (0 to 0.5) pulls in the lower part and widens the top a little, for overhangs and ledges.
	 */
	FISHTANK_API FSeaMesh Rock(const FVector3f& Radii, int32 Seed, float Roughness = 0.35f, int32 Detail = 4, float Undercut = 0.f);
	/**
	 * 0.3.3: the point of that rock's surface in the direction Dir (a unit vector), in the rock's own frame: the same
	 * point Rock puts a corner at, so life can be set on a rock's sides. The mesh between corners is within a few cm.
	 */
	FISHTANK_API FVector3f RockPoint(const FVector3f& Radii, int32 Seed, float Roughness, int32 Detail, const FVector3f& Dir, float Undercut = 0.f);
	/**
	 * An arch: a ring of rock standing on edge, sunk into the floor so its opening is above the sand. Hole is the
	 * radius of the opening, Thick the radius of the rock around it.
	 */
	FISHTANK_API FSeaMesh Arch(float Hole, float Thick, int32 Seed);
	/**
	 * A cave: a tunnel of rock along Path, Radius wide inside, its walls Wall thick, seen from inside and out.
	 * The ends are open.
	 */
	FISHTANK_API FSeaMesh Tunnel(const TArray<FVector3f>& Path, float Radius, float Wall, int32 Seed);
	/** Kelp: one plant (a stalk and a crown of fronds), standing on the origin. Plant is its own number for its sway. */
	FISHTANK_API FSeaMesh KelpPlant(float Height, int32 Fronds, float Plant, int32 Seed);
	/** How a fish looks. Proportions are of its length; the colours and Pattern make the species. */
	struct FFishLook
	{
		float Length = 40.f;
		float Height = 0.32f;
		float Width = 0.12f;
		float Tail = 0.26f;       // tail fin height
		float Fin = 0.12f;        // dorsal fin height
		float FinStart = 0.35f;   // where the dorsal fin starts, from the nose
		float FinLength = 0.4f;   // how long the dorsal fin runs
		float Snout = 0.5f;       // 0 blunt to 1 pointed
		bool bCrescentTail = false; // a sickle tail (fast swimmers, sharks)
		FLinearColor Back = FLinearColor(0.6f, 0.3f, 0.3f);
		FLinearColor Belly = FLinearColor(0.9f, 0.85f, 0.8f);
		FLinearColor Marks = FLinearColor(0.2f, 0.4f, 0.9f);
		int32 Pattern = 0;        // 0 spots, 1 bars, 2 stripe along, 3 plain, 4 eye spot, 5 bands of the mark colour
		FLinearColor FinColour = FLinearColor(0.8f, 0.7f, 0.3f);
	};
	/** A fish (or a shark), nose along +X, tail at -X, centred on the origin. */
	FISHTANK_API FSeaMesh Fish(const FFishLook& Look);
	/** A ray: a flat diamond with a whip tail, nose along +X. */
	FISHTANK_API FSeaMesh Ray(float Span, const FLinearColor& Back, const FLinearColor& Marks);
	/** A wreck of a wooden coastal scow, broken across, about Length long, upright: the caller lays it on its side. */
	FISHTANK_API FSeaMesh Wreck(float Length, int32 Seed);

	/**
	 * 0.3.4: Staghorn (long slanting rods with pale tips), Plate (stepped plates with an upturned lip), Finger (soft
	 * finger coral, sways) and Whip (sea whips, sway) join the earlier kinds.
	 */
	/** 0.3.4: Grass is a low tuft of sea grass blades for the open sand. */
	enum class ECoral : uint8 { Branch, Table, Brain, Fan, Anemone, Tube, Sponge, Weed, Staghorn, Plate, Finger, Whip, Grass };
	/** One coral, sponge, anemone or clump of weed, Size across, standing on the origin, painted Colour. */
	FISHTANK_API FSeaMesh Coral(ECoral Kind, float Size, const FLinearColor& Colour, int32 Seed);
	/** A kina (sea urchin): a dark spiny ball. */
	FISHTANK_API FSeaMesh Kina(float Radius, int32 Seed);
	/** A crayfish (spiny rock lobster) or, with bCrab, a crab, nose along +X, about Length long. */
	FISHTANK_API FSeaMesh Crustacean(float Length, bool bCrab, const FLinearColor& Colour, int32 Seed);
	/** 0.2.4: an octopus, Span across its arms, eyes towards +X, arms swaying more towards the tips (UV0.y). */
	FISHTANK_API FSeaMesh Octopus(float Span, const FLinearColor& Colour, int32 Seed);
	/** 0.2.4: a five-armed sea star, Span across, lying flat on the origin. */
	FISHTANK_API FSeaMesh SeaStar(float Span, const FLinearColor& Colour, int32 Seed);
	/** A flat grid, for the sea's surface seen from below. */
	FISHTANK_API FSeaMesh Plane(float Size, int32 Cells);
}
