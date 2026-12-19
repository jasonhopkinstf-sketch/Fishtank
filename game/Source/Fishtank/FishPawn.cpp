#include "FishPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "FishtankSettings.h"
#include "InputCoreTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/KismetSystemLibrary.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

AFishPawn::AFishPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	Body = CreateDefaultSubobject<USphereComponent>(TEXT("Body"));
	Body->InitSphereRadius(18.f);
	Body->SetCollisionProfileName(UCollisionProfile::Pawn_ProfileName);
	RootComponent = Body;

	Look = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Look"));
	Look->SetupAttachment(Body);
	Look->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Look->NumCustomDataFloats = 3;
	Look->SetCastShadow(true);

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Body);
	Arm->TargetArmLength = 260.f;
	Arm->SocketOffset = FVector(0.f, 0.f, 45.f);
	Arm->bUsePawnControlRotation = true;
	Arm->bEnableCameraLag = true;
	Arm->CameraLagSpeed = 6.f;
	Arm->bEnableCameraRotationLag = true;
	Arm->CameraRotationLagSpeed = 9.f;
	Arm->ProbeSize = 14.f;
	Arm->bDoCollisionTest = true;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
	Camera->SetFieldOfView(82.f);

	Movement = CreateDefaultSubobject<UFloatingPawnMovement>(TEXT("Movement"));
	Movement->UpdatedComponent = Body;
	Movement->MaxSpeed = BaseSpeed;
	Movement->Acceleration = 500.f;
	Movement->Deceleration = 350.f;
	Movement->TurningBoost = 4.f;
}

UPawnMovementComponent* AFishPawn::GetMovementComponent() const
{
	return Movement;
}

void AFishPawn::BeginPlay()
{
	Super::BeginPlay();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
		// 0.2.0: take the keyboard and the mouse or touchpad as soon as the game starts, so turning works without
		// first clicking into the window.
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
		}
	}
	// 0.2.3: start in a window you can move and resize; F11 switches to full screen and back. Test shots
	// (-FTShot) and the editor keep their own window. 0.2.7: a PC only. On the phone this set a PC-sized
	// resolution, which is the likely reason the thumb sticks were drawn half off their bases.
#if PLATFORM_DESKTOP
	if (!GIsEditor && !FParse::Param(FCommandLine::Get(), TEXT("fullscreen"))
		&& !FString(FCommandLine::Get()).Contains(TEXT("-FTShot=")))
	{
		SetWindowed(true);
	}
#endif
}

void AFishPawn::SetWindowed(bool bWindowed)
{
	UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!G)
	{
		return;
	}
	if (bWindowed)
	{
		const FIntPoint Desk = G->GetDesktopResolution();
		const FIntPoint Size(FMath::Min(1600, FMath::RoundToInt(Desk.X * 0.8f)), FMath::Min(900, FMath::RoundToInt(Desk.Y * 0.8f)));
		G->SetScreenResolution(Size.X > 0 && Size.Y > 0 ? Size : FIntPoint(1280, 720));
		G->SetFullscreenMode(EWindowMode::Windowed);
	}
	else
	{
		G->SetScreenResolution(G->GetDesktopResolution());
		G->SetFullscreenMode(EWindowMode::WindowedFullscreen);
	}
	G->ApplySettings(false);
}

void AFishPawn::SetBody(UStaticMesh* Mesh, UMaterialInterface* Material, float InLength, float Speed, float WiggleRate)
{
	Length = InLength;
	Wiggle = WiggleRate;
	// The player swims a little faster than the fish around them, so exploring doesn't drag.
	BaseSpeed = FMath::Max(Speed * 2.5f, 250.f);
	Movement->MaxSpeed = BaseSpeed;
	Body->SetSphereRadius(FMath::Clamp(Length * 0.28f, 8.f, 60.f));
	Arm->TargetArmLength = FMath::Clamp(Length * 5.f, 180.f, 600.f);
	Look->ClearInstances();
	Look->SetStaticMesh(Mesh);
	Look->SetMaterial(0, Material);
	const int32 I = Look->AddInstance(FTransform::Identity);
	// The tail's beat comes from here (data 1), not from the material's clock (data 0 stays 0).
	Look->SetCustomDataValue(I, 0, 0.f, false);
	Look->SetCustomDataValue(I, 1, 0.f, false);
	Look->SetCustomDataValue(I, 2, Length * 0.07f, true);
}

void AFishPawn::HoldAt(const FVector& Location, const FRotator& View)
{
	bHeld = true;
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = GetController())
	{
		C->SetControlRotation(View);
	}
	Arm->bEnableCameraLag = false;
	Arm->bEnableCameraRotationLag = false;
	Movement->StopMovementImmediately();
	// Face the way the camera looks, as a fish swimming that way would.
	BodyRot = FRotator(0.f, View.Yaw, 0.f);
}

void AFishPawn::Tick(float Dt)
{
	Super::Tick(Dt);
	APlayerController* PC = Cast<APlayerController>(GetController());
	const UFishtankSettings* S = GetDefault<UFishtankSettings>();

	float Turn = 0.f;
	if (PC && !bHeld)
	{
		if (PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
			return;
		}
		if (PC->WasInputKeyJustPressed(EKeys::F11))
		{
			UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr;
			SetWindowed(G && G->GetFullscreenMode() != EWindowMode::Windowed);
		}
		float Dx = 0.f, Dy = 0.f;
		PC->GetInputMouseDelta(Dx, Dy);
		Dx *= S->MouseSensitivity;
		Dy *= S->MouseSensitivity * (S->bInvertMouseY ? -1.f : 1.f);
		// 0.2.0: turning from the keyboard too, for a laptop with no mouse. Left/Right arrows or Q/E turn,
		// Up/Down arrows look up and down. Degrees per second.
		const float KeyYaw = ((PC->IsInputKeyDown(EKeys::Right) || PC->IsInputKeyDown(EKeys::E)) ? 1.f : 0.f)
			- ((PC->IsInputKeyDown(EKeys::Left) || PC->IsInputKeyDown(EKeys::Q)) ? 1.f : 0.f);
		const float KeyPitch = (PC->IsInputKeyDown(EKeys::Up) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::Down) ? 1.f : 0.f);
		// 0.2.7: the phone's on-screen thumb sticks (and a game controller) arrive as the gamepad's sticks. The 0.2.6
		// phone build never read them, so the sticks did nothing. Right stick turns and looks up and down, left stick
		// swims; swimming the way you look takes you up or down.
		auto Stick = [PC](const FKey& K) { const float V = PC->GetInputAnalogKeyState(K); return FMath::Abs(V) < 0.12f ? 0.f : V; };
		const float PadYaw = Stick(EKeys::Gamepad_RightX);
		const float PadPitch = Stick(EKeys::Gamepad_RightY);
		Turn = Dx + KeyYaw * 4.f + PadYaw * 4.f;
		FRotator View = PC->GetControlRotation();
		View.Yaw += Dx * 1.2f + (KeyYaw + PadYaw) * 100.f * Dt;
		View.Pitch = FMath::ClampAngle(View.Pitch + Dy * 1.2f + (KeyPitch + PadPitch) * 60.f * Dt, -80.f, 80.f);
		View.Roll = 0.f;
		PC->SetControlRotation(View);

		const bool bBoost = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
		Movement->MaxSpeed = BaseSpeed * (bBoost ? 2.2f : 1.f);
		const FRotationMatrix R(View);
		const float Fwd = FMath::Clamp((PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftY), -1.f, 1.f);
		const float Side = FMath::Clamp((PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftX), -1.f, 1.f);
		const float Up = (PC->IsInputKeyDown(EKeys::SpaceBar) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::C) || PC->IsInputKeyDown(EKeys::LeftControl) ? 1.f : 0.f);
		AddMovementInput(R.GetUnitAxis(EAxis::X), Fwd);
		AddMovementInput(R.GetUnitAxis(EAxis::Y), Side);
		AddMovementInput(FVector::UpVector, Up);
	}

	// Stay in the sea: under the surface and inside the bay.
	FVector P = GetActorLocation();
	const FVector Clamped(FMath::Clamp(P.X, Bounds.Min.X, Bounds.Max.X), FMath::Clamp(P.Y, Bounds.Min.Y, Bounds.Max.Y), FMath::Clamp(P.Z, Bounds.Min.Z, Bounds.Max.Z));
	if (!Clamped.Equals(P))
	{
		SetActorLocation(Clamped, true);
	}

	// The body follows where it is swimming, nose first, and leans into turns.
	const FVector Vel = GetVelocity();
	const FRotator Want = Vel.SizeSquared() > 100.f ? Vel.Rotation() : FRotator(0.f, BodyRot.Yaw, 0.f);
	BodyRot = FMath::RInterpTo(BodyRot, FRotator(FMath::Clamp(Want.Pitch, -70.f, 70.f), Want.Yaw, 0.f), Dt, 5.f);
	Bank = FMath::FInterpTo(Bank, FMath::Clamp(-Turn * 6.f, -35.f, 35.f), Dt, 4.f);
	Look->SetWorldRotation(FRotator(BodyRot.Pitch, BodyRot.Yaw, Bank));
	// Beat the tail faster when swimming hard.
	if (Look->GetInstanceCount() > 0)
	{
		const float Pace = FMath::Clamp(Vel.Size() / FMath::Max(BaseSpeed, 1.f), 0.f, 2.2f);
		Phase = FMath::Fmod(Phase + Wiggle * (0.5f + 0.9f * Pace) * Dt, 2.f * PI * 1000.f);
		Look->SetCustomDataValue(0, 1, Phase, true);
	}
}
