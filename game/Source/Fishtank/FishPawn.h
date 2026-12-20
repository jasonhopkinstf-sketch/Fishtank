#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "FishPawn.generated.h"

class UCameraComponent;
class UFloatingPawnMovement;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class USphereComponent;
class USpringArmComponent;
class UStaticMesh;
class UMaterialInterface;
class APlayerController;
class FSeaLayout;
class AGlassBoat;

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
	/**
	 * 0.3.1: swim as a detailed fish (HeroFish.h) in place of the plain one: its body and fins, built MeshLength
	 * long, are scaled to the length SetBody gave, so the fish's size, speed, collision and camera stay as they were.
	 * The swim wave is the hero materials' own. Call after SetBody.
	 */
	void SetHeroBody(UStaticMesh* BodyMesh, UMaterialInterface* BodyMaterial, UStaticMesh* FinMesh, UMaterialInterface* FinMaterial, float MeshLength);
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
	void NextView() { SetView(CameraView + 1); }
	int32 GetView() const { return CameraView; }
	/** The view's name, for the HUD. */
	static const TCHAR* ViewName(int32 Index);

	/**
	 * 0.3.0 glass-bottom boat. Near the surface under or beside it you can board (B since 0.3.1, or the HUD's tap);
	 * aboard, the camera is in the boat looking down through its glass floor, the mouse, arrow keys or right stick
	 * look round, and B (or the Leave boat tap) drops you back into the water under it.
	 */
	bool CanBoard() const { return bNearBoat; }
	bool IsAboard() const;
	void BoardBoat();
	void LeaveBoat();

	virtual void Tick(float DeltaSeconds) override;
	virtual UPawnMovementComponent* GetMovementComponent() const override;

protected:
	virtual void BeginPlay() override;

private:
	/** 0.3.0: one frame of swimming by itself to the spot picked on the map. */
	void StepTravel(float Dt, APlayerController* PC);
	/** The sea's layout (for the floor's height), from the game mode; null if it didn't load. */
	const FSeaLayout* LayoutNow() const;
	/** The glass-bottom boat, from the game mode; null if there isn't one. */
	AGlassBoat* BoatNow() const;
	/** 0.3.0: one frame aboard the boat: look around, or leave. */
	void StepAboard(float Dt, APlayerController* PC);
	/** Where the fish waits under the boat, and comes back into the water. */
	FVector SpotUnderBoat() const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Body;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> Look;

	/** 0.3.1: the detailed fish's body and fins (empty until SetHeroBody). They turn with Look. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> HeroBody;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> HeroFins;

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
	int32 CameraView = 0;
	float ArmLength = 260.f; // the behind view's distance, from the fish's size
	float OrbitYaw = 0.f;    // the slow orbit's way round, degrees

	// 0.3.0 the glass-bottom boat.
	TWeakObjectPtr<AGlassBoat> Aboard;
	bool bNearBoat = false;
	bool bWasHidden = false; // hidden before boarding (-FTOff=player), so leaving doesn't show it
	float BoatYaw = 0.f;     // where you look in the boat, from its bow (degrees)
	float BoatPitch = -70.f;

	// 0.3.0 travel to a spot on the map.
	bool bTravelling = false;
	FVector2D TravelGoal = FVector2D::ZeroVector;
	float TravelZ = -300.f;   // the depth it set off at, kept where the floor allows
	float StuckTime = 0.f;    // seconds spent hardly moving (pressed against rock)
};
