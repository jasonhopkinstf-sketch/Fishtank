#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SeaMesh.h"
#include "HeroFish.generated.h"

class UStaticMeshComponent;

/**
 * The detail test fish (the round after 0.2.7). Jason, 19 December 2026: the first fish were "almost just like two
 * tone"; he wants close-up detail like his photos: intricate markings, see-through fins with every ray showing,
 * scales that catch the light and a glossy eye. One original fish, built first so he can judge a close-up before the
 * rest are made this way. The look is painted by its two materials (M_HeroFishBody, M_HeroFishFin) from the mesh's
 * UVs, so it needs no texture files.
 *
 * Mesh layout, nose along +X, up +Z:
 *  - Body: UV0.x is how far from nose (0) to tail root (1); UV0.y the height on the body seen from the side (0 belly,
 *    1 back), so markings paint on like a side view and match on both flanks. Colour G is the same distance along, for
 *    the swim wave; colour R is 0.
 *  - Fins: UV0.x runs along the fin's root, UV0.y from root (0) to edge (1), so the rays run along UV0.y. Colour R
 *    says which fin (0 tail, 0.25 dorsal, 0.5 anal, 0.75 side fins, 1 belly fins), G the distance along the body.
 */
namespace HeroFishShapes
{
	FISHTANK_API FSeaMesh Body(float Length);
	FISHTANK_API FSeaMesh Fins(float Length);
}

/** -FTHero: the detail fish, held side-on in front of the camera for a close-up screenshot. */
UCLASS()
class FISHTANK_API AHeroFish : public AActor
{
	GENERATED_BODY()

public:
	AHeroFish();
	/** Loads the built meshes and materials, or makes them now if the editor hasn't built them. */
	void Dress(float Length);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> BodyPart;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> FinPart;
};
