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
 * and back, A and D sideways, Space up, C or Ctrl down, Shift for a burst of speed. Escape leaves.
 * 0.3.2, on a phone: put a finger down anywhere and drag. The drag from where it went down steers: left or right
 * turns (harder the further you drag), up or down climbs or dives gently, and how far sets the speed. Let go and the
 * fish glides to a stop. The camera follows behind by itself. The HUD reads the finger and passes the drag here
 * (SetTouchDrag), since it knows which touches were taps on its boxes. Unreal's thumb sticks (0.2.7) come back with
 * the setting bTouchSticks or -FTSticks.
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
	/** 0.3.4: the fish's length (cm), for the HUD to keep its drag drawing off the fish. */
	float GetLength() const { return Length; }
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

	/**
	 * 0.3.0 camera views: 0 behind, 1 close behind, 2 side-on, 3 a slow orbit. V (or the View tap) cycles.
	 * 0.3.3: 0 (now "Three-quarter") and 1 ("Close up") sit a little above and to the fish's left, looking at it from
	 * about a three-quarter angle, so its patterned side shows (from straight behind a slim fish was only a sliver).
	 * All four are closer, so the fish fills more of the screen.
	 * 0.3.4: close up is the three-quarter view nearer (it showed mostly the back); side-on looks from the side with
	 * reef behind the fish; the orbit is closer and looks from higher up past rock; and every view comes in closer
	 * when rock or coral would hide the fish (SightClear).
	 */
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

	/**
	 * 0.3.2 drag steering. The HUD calls this every frame on a phone: bDown while a finger that started off its tap
	 * boxes is on the glass, Drag from where it went down to where it is now, in screen heights (x right, y down).
	 */
	void SetTouchDrag(bool bDown, const FVector2D& Drag);
	/**
	 * -FTDrag=dx,dy (screen heights): a drag held all the time, for screenshots and tests on a PC. 0.3.3: Seconds above
	 * 0 (-FTDragFor) lets go after that long, so the fish glides to a stop.
	 */
	void SetFakeDrag(const FVector2D& Drag, float Seconds = 0.f);
	/** Whether -FTDrag is held now (false once -FTDragFor has run out). */
	bool HasFakeDrag() const { return bFakeDrag && !bFakeDragLifted; }
	FVector2D GetFakeDrag() const { return FVector2D(FakeDragX, FakeDragY); }
	/** Whether drag steering is in use: a phone without the thumb sticks, or -FTDrag. */
	bool UsesDragSteer() const;
	/** Whether a drag has moved the fish yet (the HUD's first hint goes away then). */
	bool HasSteered() const { return bHasSteered; }
	/** A drag shorter than this (screen heights) does nothing; at SteerFull the fish swims (or turns) flat out. */
	static constexpr float SteerDead = 0.015f;
	static constexpr float SteerFull = 0.12f;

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
	/** 0.3.2: one frame of drag steering (UsesDragSteer). Turn is set for the fish's lean into the turn. */
	void StepDragSteer(float Dt, APlayerController* PC, float& Turn);
	/** 0.3.2: the drag now (screen heights), and whether a finger (or -FTDrag) is down. */
	bool DragNow(float& X, float& Y) const;
	/** 0.3.2: a drag's part along one way, from -1 to 1, past the dead zone and full at SteerFull. */
	static float DragAxis(float V);
	/** 0.3.3: how far the camera is from the fish in view View, as a share of ArmLength. */
	static float ViewDistance(int32 View);
	/** 0.3.3: views 0 and 1 look at the fish this much down (Pitch, degrees, below 0) and round to its left (Yaw) from
	 *  where you look (the control rotation); other views 0. */
	static FRotator ViewOffset(int32 View);
	/** 0.3.3: the camera arm's turn for views 0 and 1: where you look plus the view's offset, kept so the camera stays
	 *  under the surface. */
	FRotator FollowArmRotation(const FRotator& Control) const;
	/** 0.3.4: the lowest pitch (degrees, below 0 looks down) that keeps the camera, ViewDist away, under the surface. */
	float LowestPitch() const;
	/**
	 * 0.3.4: how far (cm, at most Want) the camera can be along an arm turned ArmRot with the sight line from it to
	 * the fish clear of rock and the coral on it (from the layout's heights; the spring arm's own sweep keeps the
	 * camera out of solid things).
	 */
	float SightClear(const FRotator& ArmRot, float Want) const;
	/**
	 * 0.3.5: how much reef a camera looking along LookYaw (degrees) past the fish would have in the picture: the rocks
	 * (and the coral on them) within about 26 m and 45 degrees of that way, bigger and nearer counting more.
	 */
	float ReefScore(float LookYaw) const;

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
	float ArmLength = 115.f; // the behind view's distance, from the fish's size (0.3.3: closer; was 5 lengths)
	float OrbitYaw = 0.f;    // the slow orbit's way round, degrees (0.3.4: the phase of its swing along one side)
	float OrbitPitch = -12.f; // 0.3.4: the orbit's look down, steeper while rock is in the way
	float ViewDist = 115.f;  // 0.3.4: the view's camera distance (cm), before coming in for rock
	float ShownDist = 115.f; // 0.3.4: the distance now, eased in and out
	int32 SideSign = 1;      // 0.3.4 side-on and orbit: 1 the camera on the fish's left, -1 on its right
	float SideCheck = 0.f;   // 0.3.4 side-on: seconds until the sides are compared again
	float SideTurn = 90.f;   // 0.3.5 side-on: how far round from the fish's heading the camera looks (65 to 115, at most 50 to 130)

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

	// 0.3.2 drag steering.
	bool bTouchDown = false;
	float TouchDragX = 0.f, TouchDragY = 0.f; // screen heights, from where the finger went down
	bool bFakeDrag = false;                   // -FTDrag
	float FakeDragX = 0.f, FakeDragY = 0.f;
	float FakeDragLeft = 0.f;                 // 0.3.3 -FTDragFor: seconds left to hold it (0 or less: for ever)
	bool bFakeDragLifted = false;             // 0.3.3: -FTDragFor has run out; the fish glides to a stop
	float HoldZ = 0.f;                        // 0.3.3: the depth a level drag keeps (cm), set when a climb or dive ends
	bool bHoldZSet = false;
	bool bHasSteered = false;
	bool bSteerReady = false;                 // SteerYaw has been taken from the view once
	float SteerYaw = 0.f;                     // the way the fish is heading (degrees)
	float SteerPitch = 0.f;                   // climbing (+) or diving (-), degrees, eased toward the drag's
	float Glide = 0.f;                        // what's left of the glide after the finger lifts, 1 to 0
	float GlideFrom = 0.f;                    // the speed (0 to 1) it was swimming at when the finger lifted
};
