#include "FishPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "FishtankGameMode.h"
#include "FishtankSettings.h"
#include "GlassBoat.h"
#include "SeaLayout.h"
#include "Engine/World.h"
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

	// 0.3.1: the detailed fish. Not attached to Look (an instanced mesh), but turned with it each frame (Tick).
	HeroBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeroBody"));
	HeroBody->SetupAttachment(Body);
	HeroBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeroBody->SetCastShadow(true);
	HeroFins = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeroFins"));
	HeroFins->SetupAttachment(Body);
	HeroFins->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeroFins->SetCastShadow(false); // see-through fins, as on the -FTHero fish

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Body);
	// 0.3.3: the arm is turned in Tick for every view (where you look, plus the view's offset), not by the control
	// rotation directly, so views 0 and 1 can look down on the fish from behind (ViewOffset).
	Arm->TargetArmLength = 115.f;
	Arm->SocketOffset = FVector(0.f, 0.f, 14.f);
	Arm->bUsePawnControlRotation = false;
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
	// 0.3.3: about 2.3 lengths (was 5), so the fish takes up a fair part of the screen: about 1.15 m for the 50 cm
	// snapper the player is sized from.
	ArmLength = FMath::Clamp(Length * 2.3f, 90.f, 400.f);
	SetView(CameraView); // the camera's distance goes with the fish's size
	Look->ClearInstances();
	Look->SetStaticMesh(Mesh);
	Look->SetMaterial(0, Material);
	const int32 I = Look->AddInstance(FTransform::Identity);
	// The tail's beat comes from here (data 1), not from the material's clock (data 0 stays 0).
	Look->SetCustomDataValue(I, 0, 0.f, false);
	Look->SetCustomDataValue(I, 1, 0.f, false);
	Look->SetCustomDataValue(I, 2, Length * 0.07f, true);
}

void AFishPawn::SetHeroBody(UStaticMesh* BodyMesh, UMaterialInterface* BodyMaterial, UStaticMesh* FinMesh, UMaterialInterface* FinMaterial, float MeshLength)
{
	if (!BodyMesh || MeshLength <= 0.f)
	{
		return; // keep the plain fish
	}
	// The plain fish goes; Look stays as the pivot that Tick turns.
	Look->ClearInstances();
	const FVector Size(Length / MeshLength);
	HeroBody->SetStaticMesh(BodyMesh);
	HeroBody->SetMaterial(0, BodyMaterial);
	HeroBody->SetRelativeScale3D(Size);
	if (FinMesh)
	{
		HeroFins->SetStaticMesh(FinMesh);
		HeroFins->SetMaterial(0, FinMaterial);
		HeroFins->SetRelativeScale3D(Size);
	}
	HeroBody->SetWorldRotation(Look->GetComponentRotation());
	HeroFins->SetWorldRotation(Look->GetComponentRotation());
}

void AFishPawn::HoldAt(const FVector& Location, const FRotator& View)
{
	bHeld = true;
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	// 0.3.3: the camera looks exactly along View (so -FTCam shots keep their framing): where you look (the control
	// rotation) is View less the view's offset, and the camera adds the offset back. 0.3.4: views 0 and 1 have no yaw
	// offset, so the fish faces the way the camera looks.
	const FRotator Off = ViewOffset(CameraView);
	const FRotator Control(FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(View.Pitch - Off.Pitch)), -80.f, 80.f), View.Yaw - Off.Yaw, 0.f);
	if (AController* C = GetController())
	{
		C->SetControlRotation(Control);
	}
	Arm->bEnableCameraLag = false;
	Arm->bEnableCameraRotationLag = false;
	Movement->StopMovementImmediately();
	// Face the way you look, level, as a fish swimming that way would.
	BodyRot = FRotator(0.f, Control.Yaw, 0.f);
	if (CameraView <= 1)
	{
		Arm->SetWorldRotation(FollowArmRotation(Control));
	}
	// 0.3.2: drag steering heads that way too.
	SteerYaw = static_cast<float>(Control.Yaw);
	SteerPitch = 0.f;
	bSteerReady = true;
	bHoldZSet = false;
	Glide = 0.f;
}

const TCHAR* AFishPawn::ViewName(int32 Index)
{
	switch (Index)
	{
	case 1: return TEXT("Close up");
	case 2: return TEXT("Side-on");
	case 3: return TEXT("Slow orbit");
	default: return TEXT("Behind");
	}
}

float AFishPawn::ViewDistance(int32 View)
{
	switch (View)
	{
	case 1: return 0.7f;
	case 2: return 1.3f;
	case 3: return 1.15f; // 0.3.4: was 1.7, where the fish looked small
	default: return 1.f;
	}
}

FRotator AFishPawn::ViewOffset(int32 View)
{
	// Pitch below 0 looks down on the fish. Yaw is 0: the camera sits straight behind the fish and looks the way it
	// swims. 0.3.4 fix: the 0.3.3 three-quarter angle (35 degrees round, 38 close up) aimed the camera that far right
	// of the swim, so the fish always headed off toward the left of the screen and swimming seemed to pull left.
	// Side-on and the orbit still show the fish's flank.
	switch (View)
	{
	case 0: return FRotator(-16.f, 0.f, 0.f);
	case 1: return FRotator(-12.f, 0.f, 0.f);
	default: return FRotator::ZeroRotator;
	}
}

FRotator AFishPawn::FollowArmRotation(const FRotator& Control) const
{
	const FRotator Off = ViewOffset(CameraView);
	float Pitch = FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(Control.Pitch)) + static_cast<float>(Off.Pitch), -80.f, 80.f);
	Pitch = FMath::Max(Pitch, LowestPitch());
	return FRotator(Pitch, Control.Yaw + Off.Yaw, 0.f);
}

float AFishPawn::LowestPitch() const
{
	// Keep the camera under the surface: near the top it drops toward level with the fish (or below it), rather than
	// rising out of the water. The surface is about 30 cm above the highest the fish may swim (sea.json's bounds).
	const float Dist = FMath::Max(ViewDist, 1.f);
	const float Lift = static_cast<float>(Arm->SocketOffset.Z);
	const float Room = static_cast<float>(Bounds.Max.Z) + 15.f - static_cast<float>(GetActorLocation().Z) - Lift;
	return -FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Room / Dist, -1.f, 1.f)));
}

float AFishPawn::SightClear(const FRotator& ArmRot, float Want) const
{
	const FSeaLayout* L = LayoutNow();
	if (!L || Want <= 1.f)
	{
		return Want;
	}
	// The line from the fish to where the camera would be. The spring arm's own sweep (bDoCollisionTest) already
	// keeps it out of solid rock, the wreck and the arches; this also keeps the sight line clear of the coral on the
	// rocks (which has no collision) and just over the rocks' tops, from the layout's heights.
	const FVector Pivot = Arm->GetComponentLocation();
	const FVector Cam = Pivot - ArmRot.Vector() * Want + ArmRot.RotateVector(Arm->SocketOffset);
	const FVector Ray = Cam - Pivot;
	const float RayLen = static_cast<float>(Ray.Size());
	if (RayLen < 1.f)
	{
		return Want;
	}
	const FVector Dir = Ray / RayLen;
	const float Step = 15.f;
	const float Nearest = FMath::Min(FMath::Max(Length * 1.1f, 40.f), Want);
	// Not tested within the fish's own half length, where the line is still inside it.
	for (float S = FMath::Max(Length * 0.5f, 15.f); S <= RayLen; S += Step)
	{
		const FVector P = Pivot + Dir * S;
		const float X = static_cast<float>(P.X), Y = static_cast<float>(P.Y);
		const float Bed = L->SeabedZ(X, Y), Top = L->GroundZ(X, Y);
		// Over a rock, room for the coral on it (up to 45 cm, less near the fish); over sand, a little.
		const float Need = Top > Bed + 10.f ? Top + FMath::Min(45.f, 0.5f * S) : Bed + FMath::Min(12.f, 0.2f * S);
		if (static_cast<float>(P.Z) < Need)
		{
			const float Ok = FMath::Max(S - Step - 10.f, 0.f);
			return FMath::Clamp(Ok / RayLen * Want, Nearest, Want);
		}
	}
	return Want;
}

float AFishPawn::ReefScore(float LookYaw) const
{
	// 0.3.5: 0.3.4 measured rock only along one straight line out each side, a few points on it, so a field of
	// bommies a little ahead of or behind that line counted for nothing and side-on stayed over open sand (the 0.3.4
	// view2 and view3 shots). Now every rock near enough counts, by how much of the picture it would fill: its height
	// above the sand times its width, less with distance, and only within about 45 degrees of the way the camera looks
	// (a 90 degree picture), most near the middle.
	const FSeaLayout* L = LayoutNow();
	if (!L)
	{
		return 0.f;
	}
	const FVector P = GetActorLocation();
	const FVector Way = FRotator(0.f, LookYaw, 0.f).Vector();
	float Score = 0.f;
	for (const FSeaObstacle& O : L->GetObstacles())
	{
		const double Dx = O.Centre.X - P.X, Dy = O.Centre.Y - P.Y;
		const float D = static_cast<float>(FMath::Sqrt(Dx * Dx + Dy * Dy));
		if (D < 150.f || D > 2600.f)
		{
			continue;
		}
		const float Cos = static_cast<float>((Dx * Way.X + Dy * Way.Y) / D);
		const float InView = FMath::SmoothStep(0.6f, 0.95f, Cos);
		if (InView <= 0.f)
		{
			continue;
		}
		const float X = static_cast<float>(O.Centre.X), Y = static_cast<float>(O.Centre.Y);
		const float Height = FMath::Clamp(static_cast<float>(O.Centre.Z + O.Radii.Z) - L->SeabedZ(X, Y), 0.f, 500.f);
		const float Width = FMath::Min(static_cast<float>(O.Radii.X + O.Radii.Y), 800.f);
		Score += InView * Height * Width / (100.f * (1.f + D / 800.f));
	}
	return Score;
}

void AFishPawn::SetView(int32 Index)
{
	CameraView = ((Index % NumViews) + NumViews) % NumViews;
	// 0.3.3: every view's arm is turned in Tick. Behind and close up follow where you look (the
	// control rotation) plus their offset (ViewOffset); side-on and the orbit keep their angle to the fish whichever
	// way you look. The socket's lift puts the fish a little below the middle of the picture, so you see ahead.
	Arm->bUsePawnControlRotation = false;
	const float Dist = ArmLength * ViewDistance(CameraView);
	Arm->TargetArmLength = Dist;
	// 0.3.4: the distance wanted; Tick pulls the camera in from it when rock or coral would hide the fish.
	ViewDist = Dist;
	ShownDist = Dist;
	switch (CameraView)
	{
	case 1:
		Arm->SocketOffset = FVector(0.f, 0.f, Dist * 0.05f);
		break;
	case 2:
		// 0.3.4: lifted a little more (was 0.05), with the steeper look down, so the fish sits below the middle and the
		// reef beyond shows above it.
		Arm->SocketOffset = FVector(0.f, 0.f, Dist * 0.1f);
		SideCheck = 0.f; // pick the side with reef behind the fish at once
		SideTurn = 90.f;
		break;
	case 3:
		Arm->SocketOffset = FVector(0.f, 0.f, Dist * 0.06f);
		// 0.3.4: the orbit's swing starts at three-quarter behind, on the side with reef behind the fish.
		OrbitYaw = 0.f;
		OrbitPitch = -12.f;
		SideCheck = 0.f;
		break;
	default:
		Arm->SocketOffset = FVector(0.f, 0.f, Dist * 0.12f);
		break;
	}
}

const FSeaLayout* AFishPawn::LayoutNow() const
{
	const UWorld* World = GetWorld();
	const AFishtankGameMode* Mode = World ? World->GetAuthGameMode<AFishtankGameMode>() : nullptr;
	return Mode ? Mode->GetLayout() : nullptr;
}

AGlassBoat* AFishPawn::BoatNow() const
{
	const UWorld* World = GetWorld();
	const AFishtankGameMode* Mode = World ? World->GetAuthGameMode<AFishtankGameMode>() : nullptr;
	return Mode ? Mode->GetBoat() : nullptr;
}

FVector AFishPawn::SpotUnderBoat() const
{
	const AGlassBoat* Boat = Aboard.Get();
	if (!Boat)
	{
		return GetActorLocation();
	}
	const FVector B = Boat->GetActorLocation();
	// 2.5 m down, or higher off the floor where rock comes up under the boat, and always under the surface.
	float Z = -250.f;
	if (const FSeaLayout* L = LayoutNow())
	{
		Z = FMath::Max(Z, L->GroundZ(B.X, B.Y) + 120.f);
	}
	Z = FMath::Min(Z, static_cast<float>(Bounds.Max.Z) - 30.f);
	return FVector(FMath::Clamp(B.X, Bounds.Min.X, Bounds.Max.X), FMath::Clamp(B.Y, Bounds.Min.Y, Bounds.Max.Y), Z);
}

bool AFishPawn::IsAboard() const
{
	return Aboard.IsValid();
}

void AFishPawn::BoardBoat()
{
	AGlassBoat* Boat = BoatNow();
	if (!Boat || Aboard.IsValid())
	{
		return;
	}
	Aboard = Boat;
	bNearBoat = false;
	bTravelling = false;
	// The fish hides while you're aboard, or it would be in the way under the glass.
	bWasHidden = IsHidden();
	SetActorHiddenInGame(true);
	Movement->StopMovementImmediately();
	BoatYaw = 0.f;
	BoatPitch = -70.f; // looking down through the glass
	Boat->SetLook(BoatYaw, BoatPitch);
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetViewTargetWithBlend(Boat, 0.8f);
	}
}

void AFishPawn::LeaveBoat()
{
	AGlassBoat* Boat = Aboard.Get();
	if (!Boat)
	{
		Aboard = nullptr;
		return;
	}
	const FVector Spot = SpotUnderBoat();
	const float Yaw = static_cast<float>(Boat->GetActorRotation().Yaw) + BoatYaw;
	Aboard = nullptr;
	SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorHiddenInGame(bWasHidden);
	// Back in the water facing the way you were looking, a little downwards.
	BodyRot = FRotator(0.f, Yaw, 0.f);
	SteerYaw = Yaw; // 0.3.2: drag steering heads off that way
	SteerPitch = 0.f;
	bSteerReady = true;
	bHoldZSet = false;
	Glide = 0.f;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetControlRotation(FRotator(-25.f, Yaw, 0.f));
		PC->SetViewTargetWithBlend(this, 0.6f);
	}
}

void AFishPawn::StepAboard(float Dt, APlayerController* PC)
{
	AGlassBoat* Boat = Aboard.Get();
	if (PC && !bHeld)
	{
		// 0.3.1: B leaves (E did, but E also turns right).
		if (PC->WasInputKeyJustPressed(EKeys::B))
		{
			LeaveBoat();
			return;
		}
		// Looking round: the mouse or touchpad, the arrow keys, or the right stick (as when swimming).
		const UFishtankSettings* S = GetDefault<UFishtankSettings>();
		float Dx = 0.f, Dy = 0.f;
		if (!PC->bShowMouseCursor)
		{
			PC->GetInputMouseDelta(Dx, Dy);
		}
		Dx *= S->MouseSensitivity;
		Dy *= S->MouseSensitivity * (S->bInvertMouseY ? -1.f : 1.f);
		auto Stick = [PC](const FKey& K) { const float V = PC->GetInputAnalogKeyState(K); return FMath::Abs(V) < 0.12f ? 0.f : V; };
		const float KeyYaw = (PC->IsInputKeyDown(EKeys::Right) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::Left) ? 1.f : 0.f);
		const float KeyPitch = (PC->IsInputKeyDown(EKeys::Up) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::Down) ? 1.f : 0.f);
		// 0.3.2: on a phone, a drag anywhere (off the Leave boat tap) looks round: sideways turns, up and down tilts.
		float Gx = 0.f, Gy = 0.f;
		if (UsesDragSteer() && DragNow(Gx, Gy))
		{
			Gx = DragAxis(Gx);
			Gy = -DragAxis(Gy);
		}
		BoatYaw = FMath::Fmod(BoatYaw + Dx * 1.2f + (KeyYaw + Stick(EKeys::Gamepad_RightX) + Gx) * 80.f * Dt, 360.f);
		BoatPitch = FMath::Clamp(BoatPitch + Dy * 1.2f + (KeyPitch + Stick(EKeys::Gamepad_RightY) + Gy) * 50.f * Dt, -89.f, 15.f);
	}
	Boat->SetLook(BoatYaw, BoatPitch);
	// The fish waits under the boat as it moves, so leaving puts you in the water right there.
	SetActorLocation(SpotUnderBoat(), false, nullptr, ETeleportType::TeleportPhysics);
	Movement->StopMovementImmediately();
}

void AFishPawn::TravelTo(const FVector2D& Spot)
{
	// A spot picked while aboard: back into the water first, then off.
	if (Aboard.IsValid())
	{
		LeaveBoat();
	}
	// Inside the part of the sea you may swim in.
	TravelGoal = FVector2D(FMath::Clamp(Spot.X, Bounds.Min.X, Bounds.Max.X), FMath::Clamp(Spot.Y, Bounds.Min.Y, Bounds.Max.Y));
	TravelZ = static_cast<float>(GetActorLocation().Z);
	StuckTime = 0.f;
	bTravelling = true;
}

void AFishPawn::StepTravel(float Dt, APlayerController* PC)
{
	const FVector P = GetActorLocation();
	const FVector2D To(TravelGoal.X - P.X, TravelGoal.Y - P.Y);
	const float Dist = To.Size();
	if (Dist < 150.f)
	{
		bTravelling = false; // there
		return;
	}
	const FVector2D Dir2 = To / Dist;
	// How high the floor (or rock on it) is here and a little ahead, so the fish rises before a rock, not into it.
	const float SafeHeight = 250.f;
	float Ground = static_cast<float>(Bounds.Min.Z);
	if (const FSeaLayout* L = LayoutNow())
	{
		for (const float Ahead : { 0.f, 300.f, 700.f })
		{
			Ground = FMath::Max(Ground, L->GroundZ(P.X + Dir2.X * Ahead, P.Y + Dir2.Y * Ahead));
		}
	}
	// Keep the depth it set off at, unless the floor comes up; never above the surface.
	const float WantZ = FMath::Min(FMath::Max(TravelZ, Ground + SafeHeight), static_cast<float>(Bounds.Max.Z) - 60.f);
	float Climb = FMath::Clamp((WantZ - P.Z) / 300.f, -0.7f, 0.7f);
	// Pressed against rock it barely moves: go up and over.
	const float Speed = GetVelocity().Size();
	StuckTime = Speed < BaseSpeed * 0.25f ? StuckTime + Dt : FMath::Max(0.f, StuckTime - Dt);
	if (StuckTime > 1.5f)
	{
		Climb = 0.9f;
	}
	if (StuckTime > 8.f)
	{
		bTravelling = false; // can't get there; stop rather than push at the rock for ever
		return;
	}
	const FVector Dir = FVector(Dir2.X, Dir2.Y, Climb).GetSafeNormal();
	// A steady speed, easing off over the last few metres so it stops on the spot.
	Movement->MaxSpeed = BaseSpeed * 1.4f;
	AddMovementInput(Dir, FMath::Clamp(Dist / 400.f, 0.3f, 1.f));
	// Turn the view to face the way it is going, so you see where you're headed.
	if (PC)
	{
		const FRotator Way = Dir.Rotation();
		FRotator View = FMath::RInterpTo(PC->GetControlRotation(), FRotator(FMath::Clamp(Way.Pitch, -30.f, 30.f), Way.Yaw, 0.f), Dt, 2.5f);
		View.Roll = 0.f;
		PC->SetControlRotation(View);
	}
}

bool AFishPawn::UsesDragSteer() const
{
	return bFakeDrag || (FishtankPhone::IsPhone() && !FishtankPhone::UseSticks());
}

void AFishPawn::SetTouchDrag(bool bDown, const FVector2D& Drag)
{
	bTouchDown = bDown;
	TouchDragX = bDown ? static_cast<float>(Drag.X) : 0.f;
	TouchDragY = bDown ? static_cast<float>(Drag.Y) : 0.f;
}

void AFishPawn::SetFakeDrag(const FVector2D& Drag, float Seconds)
{
	bFakeDrag = true;
	bFakeDragLifted = false;
	FakeDragLeft = Seconds;
	FakeDragX = static_cast<float>(Drag.X);
	FakeDragY = static_cast<float>(Drag.Y);
}

bool AFishPawn::DragNow(float& X, float& Y) const
{
	if (bFakeDrag && !bFakeDragLifted)
	{
		X = FakeDragX;
		Y = FakeDragY;
		return true;
	}
	X = bTouchDown ? TouchDragX : 0.f;
	Y = bTouchDown ? TouchDragY : 0.f;
	return bTouchDown;
}

float AFishPawn::DragAxis(float V)
{
	const float A = FMath::Abs(V);
	if (A <= SteerDead)
	{
		return 0.f;
	}
	return (V < 0.f ? -1.f : 1.f) * FMath::Clamp((A - SteerDead) / (SteerFull - SteerDead), 0.f, 1.f);
}

void AFishPawn::StepDragSteer(float Dt, APlayerController* PC, float& Turn)
{
	if (!bSteerReady)
	{
		bSteerReady = true;
		SteerYaw = static_cast<float>(PC->GetControlRotation().Yaw);
		SteerPitch = 0.f;
	}
	// What the finger asks for. How far it is from where it went down sets the speed (nothing inside the dead zone,
	// flat out at SteerFull, about an eighth of the screen's height); its sideways part turns, its up or down part
	// climbs or dives.
	float Dx = 0.f, Dy = 0.f;
	float Speed = 0.f, TurnAxis = 0.f, ClimbAxis = 0.f;
	if (DragNow(Dx, Dy))
	{
		const float Len = FMath::Sqrt(Dx * Dx + Dy * Dy);
		Speed = FMath::Clamp((Len - SteerDead) / (SteerFull - SteerDead), 0.f, 1.f);
		TurnAxis = DragAxis(Dx);
		ClimbAxis = -DragAxis(Dy); // up the screen climbs
	}
	const bool bFinger = Speed > 0.f || TurnAxis != 0.f || ClimbAxis != 0.f;
	// Keys and a game controller's left stick work the same way, so -FTPhone can be tried on a PC: W swims, the
	// arrows, Q and E or A and D turn, Space climbs, C or Ctrl dives, Shift is faster.
	auto Stick = [PC](const FKey& K) { const float V = PC->GetInputAnalogKeyState(K); return FMath::Abs(V) < 0.12f ? 0.f : V; };
	const float KeyTurn = FMath::Clamp(((PC->IsInputKeyDown(EKeys::Right) || PC->IsInputKeyDown(EKeys::E) || PC->IsInputKeyDown(EKeys::D)) ? 1.f : 0.f)
		- ((PC->IsInputKeyDown(EKeys::Left) || PC->IsInputKeyDown(EKeys::Q) || PC->IsInputKeyDown(EKeys::A)) ? 1.f : 0.f)
		+ Stick(EKeys::Gamepad_LeftX), -1.f, 1.f);
	const float KeyFwd = FMath::Clamp((PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftY), 0.f, 1.f);
	const float KeyClimb = (PC->IsInputKeyDown(EKeys::SpaceBar) ? 1.f : 0.f) - ((PC->IsInputKeyDown(EKeys::C) || PC->IsInputKeyDown(EKeys::LeftControl)) ? 1.f : 0.f);
	if (FMath::Abs(KeyTurn) > FMath::Abs(TurnAxis))
	{
		TurnAxis = KeyTurn;
	}
	if (KeyClimb != 0.f)
	{
		ClimbAxis = KeyClimb;
	}
	// 0.3.3: a climb levels off just under the surface, and a dive just above the floor, so the fish doesn't press its
	// nose into either (the 0.3.2 -FTDrag test climbed to the top and stayed nose up).
	const FVector P = GetActorLocation();
	if (ClimbAxis > 0.f)
	{
		ClimbAxis *= FMath::Clamp((static_cast<float>(Bounds.Max.Z) - 20.f - static_cast<float>(P.Z)) / 100.f, 0.f, 1.f);
	}
	else if (ClimbAxis < 0.f)
	{
		float Floor = static_cast<float>(Bounds.Min.Z);
		if (const FSeaLayout* L = LayoutNow())
		{
			Floor = FMath::Max(Floor, L->GroundZ(static_cast<float>(P.X), static_cast<float>(P.Y)));
		}
		ClimbAxis *= FMath::Clamp((static_cast<float>(P.Z) - Floor - 60.f) / 100.f, 0.f, 1.f);
	}
	Speed = FMath::Max(Speed, KeyFwd);
	if (Speed > 0.f || TurnAxis != 0.f || ClimbAxis != 0.f)
	{
		bHasSteered = bHasSteered || bFinger;
		bTravelling = false; // 0.3.0: any drag (or key) stops a trip picked on the map
	}
	if (bTravelling)
	{
		Glide = 0.f;
		return; // StepTravel steers; Tick takes the heading from it after
	}
	// Turning: gentle for a short drag, up to 100 degrees a second at the full drag.
	const float YawRate = 100.f * TurnAxis * (0.35f + 0.65f * FMath::Abs(TurnAxis));
	SteerYaw = FMath::Fmod(SteerYaw + YawRate * Dt, 360.f);
	Turn = YawRate / 25.f; // the fish leans into it as for a keyboard turn
	// Climbing and diving: the nose eases toward up to 35 degrees up or down, and back to level when the drag is
	// sideways or the finger lifts, so the fish can't end up pointing straight up or down.
	// 0.3.3: with no climb or dive asked for (a sideways drag, or -FTDrag=dx,0), the fish holds its depth: once the
	// nose is back to level it keeps that depth, nudging up or down a little (12 degrees at most) when a rock or the
	// floor has pushed it off.
	float WantPitch = ClimbAxis * 35.f;
	if (ClimbAxis != 0.f)
	{
		bHoldZSet = false;
	}
	else if (bHoldZSet)
	{
		WantPitch = FMath::Clamp((HoldZ - static_cast<float>(P.Z)) * 0.15f, -12.f, 12.f);
	}
	else if (FMath::Abs(SteerPitch) < 2.f)
	{
		HoldZ = static_cast<float>(P.Z);
		bHoldZSet = true;
	}
	SteerPitch = FMath::FInterpTo(SteerPitch, WantPitch, Dt, 2.5f);
	// Swim the way it heads. When the finger lifts, the swim fades out over about a second (quickly at first, as
	// water slows a fish), so it glides to a stop. Deceleration is raised so the speed can follow the fade.
	const bool bBoost = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
	Movement->MaxSpeed = BaseSpeed * (bBoost ? 2.2f : 1.f);
	Movement->Deceleration = FMath::Max(350.f, Movement->MaxSpeed * 2.5f);
	float Go = Speed;
	if (Speed > 0.f)
	{
		Glide = 1.f;
		GlideFrom = Speed;
	}
	else
	{
		Glide = FMath::Max(0.f, Glide - Dt); // 1 to 0 in a second
		Go = GlideFrom * Glide * Glide;
	}
	const FRotator Heading(SteerPitch, SteerYaw, 0.f);
	if (Go > 0.f)
	{
		AddMovementInput(Heading.Vector(), Go);
	}
	// The camera follows behind by itself: it eases round to the way the fish heads, tipping half as far up or down as
	// the fish is climbing or diving. The look down on the fish comes from the view (ViewOffset); 0.3.4: the camera
	// stays straight behind. Side-on and the orbit (View) turn themselves.
	FRotator View = FMath::RInterpTo(PC->GetControlRotation(), FRotator(SteerPitch * 0.5f, SteerYaw, 0.f), Dt, 3.f);
	View.Roll = 0.f;
	PC->SetControlRotation(View);
}

void AFishPawn::Tick(float Dt)
{
	Super::Tick(Dt);
	APlayerController* PC = Cast<APlayerController>(GetController());
	const UFishtankSettings* S = GetDefault<UFishtankSettings>();

	// 0.3.2: Unreal puts its two thumb sticks on a touch screen as the game starts (DefaultInput.ini). On a phone
	// that steers by dragging they're taken away again. Every frame, as it costs next to nothing, in case Unreal
	// makes them after the first.
	if (PC && FishtankPhone::IsPhone() && !FishtankPhone::UseSticks())
	{
		PC->ActivateTouchInterface(nullptr);
	}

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
	}
	// 0.3.0: aboard the glass-bottom boat the fish waits, hidden, under it; looking round is all there is to do.
	if (Aboard.IsValid())
	{
		StepAboard(Dt, PC);
		return;
	}
	AGlassBoat* Boat = BoatNow();
	bNearBoat = Boat && Boat->CanBoardFrom(GetActorLocation());
	if (PC && !bHeld)
	{
		// 0.3.0: at the surface by the boat, a key goes aboard. 0.3.1: B, not E, which also turns right, so turning
		// near the boat no longer boards it.
		if (bNearBoat && PC->WasInputKeyJustPressed(EKeys::B))
		{
			BoardBoat();
			return;
		}
		// 0.3.0: V changes the camera view.
		if (PC->WasInputKeyJustPressed(EKeys::V))
		{
			NextView();
		}
	}
	// 0.3.3 -FTDragFor: the held test drag lets go after that many seconds.
	if (bFakeDrag && !bFakeDragLifted && FakeDragLeft > 0.f && !bHeld)
	{
		FakeDragLeft -= Dt;
		bFakeDragLifted = FakeDragLeft <= 0.f;
	}
	if (PC && !bHeld && UsesDragSteer())
	{
		StepDragSteer(Dt, PC, Turn);
	}
	else if (PC && !bHeld)
	{
		float Dx = 0.f, Dy = 0.f;
		// 0.3.0: while the pointer is showing (the big map is open, to click a spot) the mouse moves the pointer, not you.
		if (!PC->bShowMouseCursor)
		{
			PC->GetInputMouseDelta(Dx, Dy);
		}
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
		// 0.3.2: swimming forward goes at most 50 degrees up or down, however far you look, so the fish never ends up
		// nose straight up or down (Space and C still go straight up and down).
		const FRotationMatrix R(FRotator(FMath::Clamp(View.Pitch, -50.f, 50.f), View.Yaw, 0.f));
		const float Fwd = FMath::Clamp((PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftY), -1.f, 1.f);
		const float Side = FMath::Clamp((PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftX), -1.f, 1.f);
		const float Up = (PC->IsInputKeyDown(EKeys::SpaceBar) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::C) || PC->IsInputKeyDown(EKeys::LeftControl) ? 1.f : 0.f);
		AddMovementInput(R.GetUnitAxis(EAxis::X), Fwd);
		AddMovementInput(R.GetUnitAxis(EAxis::Y), Side);
		AddMovementInput(FVector::UpVector, Up);
		// 0.3.0: any stick or key that swims or turns stops a trip picked on the map.
		if (bTravelling && (Fwd != 0.f || Side != 0.f || Up != 0.f || KeyYaw != 0.f || KeyPitch != 0.f || PadYaw != 0.f || PadPitch != 0.f))
		{
			bTravelling = false;
		}
	}
	if (bTravelling && !bHeld)
	{
		StepTravel(Dt, PC);
		// 0.3.2: drag steering carries on from the way the trip was heading, when it ends or a drag stops it.
		if (PC)
		{
			SteerYaw = static_cast<float>(PC->GetControlRotation().Yaw);
			SteerPitch = 0.f;
			bSteerReady = true;
			bHoldZSet = false;
		}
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
	// 0.3.2: the body's nose goes at most 50 degrees up or down (was 70), and it never rolls past its lean into a
	// turn, which eases back to level, so it can't end up on its back or stood on its nose or tail.
	BodyRot = FMath::RInterpTo(BodyRot, FRotator(FMath::Clamp(Want.Pitch, -50.f, 50.f), Want.Yaw, 0.f), Dt, 5.f);
	Bank = FMath::FInterpTo(Bank, FMath::Clamp(-Turn * 6.f, -35.f, 35.f), Dt, 4.f);
	const FRotator Pose(BodyRot.Pitch, BodyRot.Yaw, Bank);
	Look->SetWorldRotation(Pose);
	// 0.3.1: the detailed fish, when the player is one, turns the same way (nose along +X, as the plain fish).
	if (HeroBody->GetStaticMesh())
	{
		HeroBody->SetWorldRotation(Pose);
		HeroFins->SetWorldRotation(Pose);
	}
	// 0.3.3: behind and close up: where you look, plus the view's offset (FollowArmRotation).
	// 0.3.0: side-on looks at the fish's flank, a little from above; the orbit circles it slowly (0.3.4: swings along one
	// side). The arm's rotation lag smooths all of them as the fish turns.
	FRotator ArmRot = FRotator(0.f, BodyRot.Yaw, 0.f);
	if (CameraView <= 1)
	{
		ArmRot = FollowArmRotation(PC ? PC->GetControlRotation() : FRotator(0.f, BodyRot.Yaw, 0.f));
	}
	else if (CameraView == 2 || CameraView == 3)
	{
		// 0.3.4: from whichever side has reef behind the fish (checked every second and a half, and only changed when
		// the other side is clearly better, so it doesn't flip back and forth). The orbit picks its side when you
		// choose it and keeps it, so it never swings round behind or in front of the fish to change sides.
		// 0.3.5: side-on may also turn up to 25 degrees (at a pinch 40) toward the front or back of the fish, whichever
		// puts the most reef in the picture (ReefScore), still showing the fish's flank; straight across is preferred.
		// The orbit weighs each side by the reef along its whole swing.
		SideCheck -= Dt;
		if (SideCheck <= 0.f)
		{
			const float Yaw0 = static_cast<float>(BodyRot.Yaw);
			if (CameraView == 2)
			{
				SideCheck = 1.5f;
				const float Here = ReefScore(Yaw0 + SideTurn * SideSign);
				float Best = -1.f;
				int32 BestSign = SideSign;
				float BestTurn = SideTurn;
				for (const int32 Sign : { 1, -1 })
				{
					for (const float Turn : { 90.f, 65.f, 115.f, 50.f, 130.f })
					{
						const float Prefer = Turn == 90.f ? 1.f : ((Turn == 65.f || Turn == 115.f) ? 0.85f : 0.7f);
						const float Score = ReefScore(Yaw0 + Turn * Sign) * Prefer;
						if (Score > Best)
						{
							Best = Score;
							BestSign = Sign;
							BestTurn = Turn;
						}
					}
				}
				if (Best > Here * 1.3f + 60.f)
				{
					SideSign = BestSign;
					SideTurn = BestTurn;
				}
			}
			else
			{
				float OnSide[2] = { 0.f, 0.f };
				for (int32 i = 0; i < 2; ++i)
				{
					for (const float Turn : { 55.f, 90.f, 125.f })
					{
						OnSide[i] += ReefScore(Yaw0 + Turn * (i == 0 ? 1.f : -1.f));
					}
				}
				const float Here = SideSign > 0 ? OnSide[0] : OnSide[1];
				const float There = SideSign > 0 ? OnSide[1] : OnSide[0];
				if (There > Here * 1.3f + 60.f)
				{
					SideSign = -SideSign;
				}
				// Once the sea is there to measure, the orbit keeps the side it chose.
				SideCheck = LayoutNow() ? 1.0e9f : 0.5f;
			}
		}
		if (CameraView == 2)
		{
			// Side-on, 0.3.4 second round: from a little above, looking 17 degrees down at the fish (was 5), so the reef
			// and the sand round it are in the picture rather than the fish alone against open sand.
			ArmRot = FRotator(FMath::Max(-17.f, LowestPitch()), BodyRot.Yaw + SideTurn * SideSign, 0.f);
		}
		else
		{
			// The orbit, 0.3.4 second round: it went right round the fish, so for part of each turn it looked at it from
			// straight behind or in front and the fish was a thin sliver. Now it swings slowly along one side, from
			// three-quarter behind (35 degrees round from behind) to three-quarter in front (145) and back, about 40
			// seconds there and back, lingering at the three-quarter angles. When rock or coral is in the way, it looks
			// from higher up before it comes in closer (below), so the fish is never hidden.
			OrbitYaw = FMath::Fmod(OrbitYaw + 9.f * Dt, 360.f);
			const float Round = 90.f - 55.f * FMath::Cos(FMath::DegreesToRadians(OrbitYaw));
			const float Yaw = static_cast<float>(BodyRot.Yaw) + Round * SideSign;
			const FRotator Low(-12.f, Yaw, 0.f), High(-32.f, Yaw, 0.f);
			const float LowClear = SightClear(Low, ViewDist);
			const float WantPitch = (LowClear >= ViewDist * 0.8f || LowClear >= SightClear(High, ViewDist)) ? -12.f : -32.f;
			OrbitPitch = FMath::FInterpTo(OrbitPitch, WantPitch, Dt, 1.5f);
			ArmRot = FRotator(FMath::Max(OrbitPitch, LowestPitch()), Yaw, 0.f);
		}
	}
	Arm->SetWorldRotation(ArmRot);
	// 0.3.4: every view comes in closer where rock or coral would hide the fish (quickly), and goes back out when the
	// way is clear (slowly).
	const float Clear = SightClear(ArmRot, ViewDist);
	ShownDist = FMath::FInterpTo(ShownDist, Clear, Dt, Clear < ShownDist ? 10.f : 2.f);
	Arm->TargetArmLength = ShownDist;
	// Beat the tail faster when swimming hard.
	if (Look->GetInstanceCount() > 0)
	{
		const float Pace = FMath::Clamp(Vel.Size() / FMath::Max(BaseSpeed, 1.f), 0.f, 2.2f);
		Phase = FMath::Fmod(Phase + Wiggle * (0.5f + 0.9f * Pace) * Dt, 2.f * PI * 1000.f);
		Look->SetCustomDataValue(0, 1, Phase, true);
	}
}
