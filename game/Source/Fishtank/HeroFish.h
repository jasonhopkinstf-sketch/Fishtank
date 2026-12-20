#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SeaMesh.h"
#include "HeroFish.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/**
 * How a detailed fish looks: its body proportions, fin sizes and colour scheme. The shapes come from this; the
 * colours are painted by the two hero materials, which read the scheme from the mesh's vertex colour (blue).
 * Proportions are shares of the fish's length.
 *
 * Schemes (painted in FishtankAssetsCommandlet.cpp, HeroBodyCode and HeroFinCode):
 *  0 the test fish: deep blue with a maze of orange lines, a yellow face, orange and blue fins.
 *  1 blue and gold stripes along the body, gold fins edged in blue.
 *  2 orange with curved white bands edged in black.
 *  3 violet at the front fading to yellow behind, violet spots on the yellow.
 *  4 lime with pink spots edged in deep magenta, pink-edged fins.
 */
struct FHeroLook
{
	float Height = 0.42f;      // depth at the deepest point
	float Width = 0.15f;       // thickness at the thickest point
	float DeepestAt = 0.38f;   // where it is deepest: 0 nose, 1 tail root
	float TailRoot = 0.17f;    // depth at the tail root, as a share of the deepest
	float Nose = 0.62f;        // how the head fills out: lower is blunter
	float Eye = 0.03f;         // eye radius
	float EyeUp = 0.4f;        // how high the eye sits on the head: 0 middle, 1 top
	float Mouth = 1.f;         // lip size
	float TailFin = 1.f;       // fin sizes, 1 for the test fish's
	float Dorsal = 1.f;
	float Anal = 1.f;
	float SideFin = 1.f;
	float BellyFin = 1.f;
	float DorsalStart = 0.22f; // where the dorsal fin runs (0 nose, 1 tail root)
	float DorsalEnd = 0.9f;
	float AnalStart = 0.5f;    // the anal fin runs from here to 0.9
	float Fork = -0.04f;       // tail edge: above 0 forked, below 0 rounded
	int32 Scheme = 0;          // colour scheme, 0 to 4 (above)
};

/**
 * The detailed (close-view) fish. Jason, 19 December 2026: the first fish were "almost just like two tone"; he wants
 * close-up detail like his photos: intricate markings, see-through fins with every ray showing, scales that catch
 * the light and a glossy eye. The look is painted by two materials (M_HeroFishBody, M_HeroFishFin) from the mesh's
 * UVs and vertex colour, so it needs no texture files. The far-away swarm fish (SeaLife) stay as they are.
 *
 * Mesh layout, nose along +X, up +Z:
 *  - Body skin: UV0.x is how far from nose (0) to tail root (1); UV0.y the height on the body seen from the side
 *    (0 belly, 1 back), so markings paint on like a side view and match on both flanks. The eyes (domes on the
 *    head) and the lips (a small ring at the nose) are part of the body mesh with UVs of their own: an eye's UV0 is
 *    its own disc (0.5, 0.5 the middle, x toward the nose, y up); the lips' UV0.x runs round the mouth and UV0.y
 *    round the lip (0 and 1 outside, 0.5 inside the mouth).
 *  - Fins: UV0.x runs along the fin's root, UV0.y from root (0) to edge (1), so the rays run along UV0.y.
 *  - Vertex colour: R says which part (body: skin, lips, eye; fins: which fin), G is the distance along the body for
 *    the swim wave, B is the colour scheme. R and B hold one of five codes (0, 0.1, 0.4, 0.75, 1) that the
 *    materials read the same whether or not the colour is gamma-encoded on its way into the mesh.
 */
namespace HeroFishShapes
{
	/** How many species there are: 0 is the test fish, 1 to 4 the reef species. */
	FISHTANK_API int32 NumSpecies();
	/** Species N's look (N clamped to the list). */
	FISHTANK_API FHeroLook Species(int32 N);
	/** Species N's working name. */
	FISHTANK_API FString SpeciesName(int32 N);
	/** The built mesh's name for species N: HeroFish_Body, HeroFish_Fins for the test fish, HeroFish2_Body and so on. */
	FISHTANK_API FString MeshName(int32 N, bool bFins);

	FISHTANK_API FSeaMesh Body(const FHeroLook& Look, float Length);
	FISHTANK_API FSeaMesh Fins(const FHeroLook& Look, float Length);
	/** The test fish (species 0). */
	FISHTANK_API FSeaMesh Body(float Length);
	FISHTANK_API FSeaMesh Fins(float Length);

	/** How long (cm) the editor builds the meshes (FishtankAssetsCommandlet.cpp); a fish of another length is scaled. */
	constexpr float BuiltLength = 24.f;
	/**
	 * 0.3.1, so the player can swim as a detailed fish: species N's body and fin meshes and their two materials. The
	 * meshes are the editor's built ones, or are made now (BuiltLength long, owned by Outer) if it hasn't built them.
	 */
	FISHTANK_API void LoadParts(int32 Species, UObject* Outer, UStaticMesh*& OutBody, UStaticMesh*& OutFins, UMaterialInterface*& OutBodyMat, UMaterialInterface*& OutFinMat);
}

/** -FTHero (-FTHero=N for species N): a detailed fish, held side-on in front of the camera for a close-up screenshot. */
UCLASS()
class FISHTANK_API AHeroFish : public AActor
{
	GENERATED_BODY()

public:
	AHeroFish();
	/** Loads the built meshes and materials for species N, or makes the meshes now if the editor hasn't built them. */
	void Dress(float Length, int32 Species = 0);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> BodyPart;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> FinPart;
};
