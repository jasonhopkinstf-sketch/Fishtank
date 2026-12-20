#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GlassBoat.generated.h"

class FSeaLayout;
class UCameraComponent;
class UStaticMeshComponent;

/**
 * 0.3.0: a glass-bottom boat. It floats at the surface (Z = 0, the top of the sea in SeaLayout.h) and slowly loops
 * round the cove. Swim up under or beside it and you can board: the camera goes into the boat, below the waterline in
 * its viewing well, looking down through the glass floor, and the fish waits hidden under the boat until you leave.
 * Built in code like the rest of the sea (no art files). Its materials, M_SeaBoat, M_SeaGlass and (0.3.4) M_SeaFoam, come from
 * the editor's build (Tools\build-assets.cmd); until they are built the hull is plain grey and the floor is left open.
 */
UCLASS()
class FISHTANK_API AGlassBoat : public AActor
{
	GENERATED_BODY()

public:
	AGlassBoat();
	/** Makes the boat and picks its loop: round the middle of the cove, where the water is deep enough. */
	void Build(const FSeaLayout& Layout);
	virtual void Tick(float DeltaSeconds) override;

	/** True when a fish at Spot (cm) is close enough to board: near the surface, under or beside the boat. */
	bool CanBoardFrom(const FVector& Spot) const;
	/** Points the camera in the boat: degrees, yaw from the bow, pitch down negative. */
	void SetLook(float Yaw, float Pitch);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Base;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Hull;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Glass;

	/** 0.3.4: foam round the hull at the waterline and the wake behind it (M_SeaFoam). */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Foam;

	/** The camera while you're aboard, in the viewing well above the glass. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Eye;

	// The loop: an ellipse round Centre (cm), Angle the way round it (radians), Speed along it (cm/s).
	FVector2D Centre = FVector2D(0.0, 1500.0);
	FVector2D Radii = FVector2D(4200.0, 3200.0);
	float Angle = -0.5f * PI; // starts on the beach side, nearest where you start
	float Speed = 150.f;
	float Clock = 0.f;
	/** Moves the boat to where it is on the loop now, rocking gently. */
	void Place();
};
