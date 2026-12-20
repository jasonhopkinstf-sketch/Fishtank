#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "FishPawn.generated.h"

class UCameraComponent;
class UFloatingPawnMovement;
class UInstancedStaticMeshComponent;
class USphereComponent;
class USpringArmComponent;
class UStaticMesh;
class UMaterialInterface;
class APlayerController;
class FSeaLayout;

/**
 * The player: a fish. Mouse or touchpad turns, and so do the arrow keys or Q and E (0.2.0). W and S swim forward
 * and back, A and D sideways, Space up, C or Ctrl down, Shift for a burst of speed. Escape leaves. On a phone
 * (0.2.7) Unreal's on-screen thumb sticks drive it: left stick swims, right stick turns and looks up and down.
 */
UCLASS()
class FISHTANK_API AFishPawn : public APawn
{
	GENERATED_BODY()

public:
	AFishPawn();

	/** Dresses the fish as a species: its mesh, size, speed and tail beat. */
	/** 0.2.3: a movable, resizable window (true) or full screen (false); F11 switches. */
	void SetWindowed(bool bWindowed);

	void SetBody(UStaticMesh* Mesh, UMaterialInterface* Material, float Length, float Speed, float WiggleRate);
	/** Where the player may swim (cm). */
	void SetBounds(const FBox& InBounds) { Bounds = InBounds; }
	/** For screenshots: put the camera here and hold it. */
	void HoldAt(const FVector& Location, const FRotator& View);
	/** For a test run that swims (-FTMapGo): let go of the HoldAt hold, so the fish can move from that spot. */
	void LetGo() { bHeld = false; }

	/**
	 * 0.3.0: swim by itself to a spot picked on the big map (cm, world X and Y), at a steady speed, turning to face
	 * the way and keeping a safe height off the floor. Any stick or key stops it.
	 */
	void TravelTo(const FVector2D& Spot);
	void StopTravel() { bTravelling = false; }
	bool IsTravelling() const { return bTravelling; }
	/** Where it is swimming to (cm), while IsTravelling. */
	FVector2D GetTravelTarget() const { return TravelGoal; }

	/** 0.3.0 camera views: 0 behind (as before), 1 close behind, 2 side-on, 3 a slow orbit. V (or the View tap) cycles. */
	static constexpr int32 NumViews = 4;
	void SetView(int32 Index);
	void NextView() { SetView(View + 1); }
	int32 GetView() const { return View; }
	/** The view's name, for the HUD. */
	static const TCHAR* ViewName(int32 Index);

	virtual void Tick(float DeltaSeconds) override;
	virtual UPawnMovementComponent* GetMovementComponent() const override;

protected:
	virtual void BeginPlay() override;

private:
	/** 0.3.0: one frame of swimming by itself to the spot picked on the map. */
	void StepTravel(float Dt, APlayerController* PC);
	/** The sea's layout (for the floor's height), from the game mode; null if it didn't load. */
	const FSeaLayout* LayoutNow() const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Body;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> Look;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpringArmComponent> Arm;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFloatingPawnMovement> Movement;

	FBox Bounds = FBox(FVector(-1e6), FVector(1e6, 1e6, -30.0));
	float BaseSpeed = 300.f;
	float Wiggle = 8.f;
	float Length = 45.f;
	FRotator BodyRot = FRotator::ZeroRotator;
	float Bank = 0.f;
	float Phase = 0.f;
	bool bHeld = false;

	// 0.3.0 camera views.
	int32 View = 0;
	float ArmLength = 260.f; // the behind view's distance, from the fish's size
	float OrbitYaw = 0.f;    // the slow orbit's way round, degrees

	// 0.3.0 travel to a spot on the map.
	bool bTravelling = false;
	FVector2D TravelGoal = FVector2D::ZeroVector;
	float TravelZ = -300.f;   // the depth it set off at, kept where the floor allows
	float StuckTime = 0.f;    // seconds spent hardly moving (pressed against rock)
};
