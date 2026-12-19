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

	virtual void Tick(float DeltaSeconds) override;
	virtual UPawnMovementComponent* GetMovementComponent() const override;

protected:
	virtual void BeginPlay() override;

private:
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
};
