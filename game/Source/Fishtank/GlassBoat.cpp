#include "GlassBoat.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "SeaLayout.h"
#include "SeaMesh.h"
#include "SeaMeshAsset.h"

namespace
{
	// Paint, carried in the vertex colours (M_SeaBoat paints with them).
	const FLinearColor TopsideBlue(0.08f, 0.25f, 0.55f);
	const FLinearColor HullWhite(0.85f, 0.86f, 0.82f);
	// 0.3.3: a bright painted coral-red (was a dark 0.45, 0.1, 0.08): from below the hull read as a dark slab.
	const FLinearColor Antifoul(0.85f, 0.24f, 0.18f);
	const FLinearColor Wood(0.42f, 0.28f, 0.16f);
	const FLinearColor SeatWood(0.6f, 0.45f, 0.3f);
	const FLinearColor CanopyWhite(0.92f, 0.92f, 0.88f);

	// The hull's plan: half its width at the deck and at the bottom, from the stern (-X) to the bow (+X). cm.
	const float DeckX[] = { -330.f, -150.f, 100.f, 250.f, 350.f };
	const float DeckW[] = { 120.f, 130.f, 130.f, 95.f, 0.f };
	const float KeelX[] = { -310.f, -150.f, 100.f, 230.f, 320.f };
	const float KeelW[] = { 90.f, 100.f, 100.f, 65.f, 0.f };
	constexpr int32 PlanPoints = 5;
	const float DeckZ = 60.f;     // the gunwale, above the water
	const float BottomZ = -90.f;  // the bottom of the hull, under the water
	const float FloorZ = -84.f;   // the floor inside
	const FVector2f Middle(10.f, 0.f);
	// The glass window in the floor (cm, boat's own X and Y).
	const FVector2f WindowMin(-180.f, -60.f);
	const FVector2f WindowMax(140.f, 60.f);
	// Where the camera sits when you're aboard: in the viewing well, below the waterline (Z = 0) so the sea's
	// surface is not between it and the glass.
	const FVector EyeSpot(-20.f, 0.f, -35.f);

	/** A quad with its own corners (so it shades flat), turned to face Out. */
	void Face(FSeaMesh& M, const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector3f& D, const FVector3f& Out, const FLinearColor& Colour)
	{
		const int32 a = M.Add(A, FVector2f::ZeroVector, Colour);
		const int32 b = M.Add(B, FVector2f::ZeroVector, Colour);
		const int32 c = M.Add(C, FVector2f::ZeroVector, Colour);
		const int32 d = M.Add(D, FVector2f::ZeroVector, Colour);
		// A sea mesh triangle faces the side (B - A) x (C - A) points to (see FSeaMesh::ComputeNormals).
		if (FVector3f::DotProduct(FVector3f::CrossProduct(B - A, C - A), Out) >= 0.f)
		{
			M.Quad(a, b, c, d);
		}
		else
		{
			M.Quad(a, d, c, b);
		}
	}

	/** A flat, convex shape at height Z (corners in order round it), facing Out (up or down). */
	void Flat(FSeaMesh& M, const TArray<FVector2f>& Corners, float Z, const FVector3f& Out, const FLinearColor& Colour)
	{
		TArray<int32> Ids;
		for (const FVector2f& C : Corners)
		{
			Ids.Add(M.Add(FVector3f(C.X, C.Y, Z), FVector2f::ZeroVector, Colour));
		}
		for (int32 k = 1; k + 1 < Ids.Num(); ++k)
		{
			const FVector3f A = M.P[Ids[0]], B = M.P[Ids[k]], C = M.P[Ids[k + 1]];
			if (FVector3f::DotProduct(FVector3f::CrossProduct(B - A, C - A), Out) >= 0.f)
			{
				M.Tri(Ids[0], Ids[k], Ids[k + 1]);
			}
			else
			{
				M.Tri(Ids[0], Ids[k + 1], Ids[k]);
			}
		}
	}

	/** A box from Lo to Hi, facing out on all six sides. */
	void Box(FSeaMesh& M, const FVector3f& Lo, const FVector3f& Hi, const FLinearColor& Colour)
	{
		const FVector3f P[8] = {
			FVector3f(Lo.X, Lo.Y, Lo.Z), FVector3f(Hi.X, Lo.Y, Lo.Z), FVector3f(Hi.X, Hi.Y, Lo.Z), FVector3f(Lo.X, Hi.Y, Lo.Z),
			FVector3f(Lo.X, Lo.Y, Hi.Z), FVector3f(Hi.X, Lo.Y, Hi.Z), FVector3f(Hi.X, Hi.Y, Hi.Z), FVector3f(Lo.X, Hi.Y, Hi.Z),
		};
		Face(M, P[0], P[1], P[2], P[3], FVector3f(0.f, 0.f, -1.f), Colour);
		Face(M, P[4], P[5], P[6], P[7], FVector3f(0.f, 0.f, 1.f), Colour);
		Face(M, P[0], P[1], P[5], P[4], FVector3f(0.f, -1.f, 0.f), Colour);
		Face(M, P[3], P[2], P[6], P[7], FVector3f(0.f, 1.f, 0.f), Colour);
		Face(M, P[0], P[3], P[7], P[4], FVector3f(-1.f, 0.f, 0.f), Colour);
		Face(M, P[1], P[2], P[6], P[5], FVector3f(1.f, 0.f, 0.f), Colour);
	}

	/** The hull's outline at height Z, round from the stern up the right side to the bow and back down the left. */
	TArray<FVector3f> Outline(float Z, float Shrink)
	{
		const float T = (DeckZ - Z) / (DeckZ - BottomZ); // 0 at the deck, 1 at the bottom
		TArray<FVector3f> Ring;
		for (int32 i = 0; i < PlanPoints; ++i)
		{
			Ring.Add(FVector3f(FMath::Lerp(DeckX[i], KeelX[i], T), FMath::Lerp(DeckW[i], KeelW[i], T), Z));
		}
		for (int32 i = PlanPoints - 2; i >= 0; --i)
		{
			Ring.Add(FVector3f(Ring[i].X, -Ring[i].Y, Z));
		}
		// The inside of the hull: the same shape drawn in a little towards the middle.
		for (FVector3f& P : Ring)
		{
			P.X = Middle.X + (P.X - Middle.X) * Shrink;
			P.Y = Middle.Y + (P.Y - Middle.Y) * Shrink;
		}
		return Ring;
	}

	/** Half the bottom's width at X along the boat. */
	float BottomHalfWidth(float X)
	{
		for (int32 i = 0; i + 1 < PlanPoints; ++i)
		{
			if (X <= KeelX[i + 1])
			{
				const float A = FMath::Clamp((X - KeelX[i]) / (KeelX[i + 1] - KeelX[i]), 0.f, 1.f);
				return FMath::Lerp(KeelW[i], KeelW[i + 1], A);
			}
		}
		return 0.f;
	}

	/** The boat without its glass: hull, floor round the window, seats along the sides and a canopy on posts. */
	FSeaMesh HullMesh()
	{
		FSeaMesh M;
		// The hull's sides, in bands of paint from the gunwale down: blue topsides, white, then dark red below the
		// waterline. Each band is drawn twice, outside and (in wood) inside, so it shows from in the boat even with
		// a one-sided material.
		struct FBand
		{
			float Top, Bottom;
			FLinearColor Colour;
		};
		const FBand Bands[] = { { DeckZ, 20.f, TopsideBlue }, { 20.f, -10.f, HullWhite }, { -10.f, BottomZ, Antifoul } };
		for (const FBand& Band : Bands)
		{
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const float Shrink = Side == 0 ? 1.f : 0.96f;
				const TArray<FVector3f> Up = Outline(Band.Top, Shrink), Down = Outline(Band.Bottom, Shrink);
				for (int32 i = 0; i < Up.Num(); ++i)
				{
					const int32 j = (i + 1) % Up.Num();
					const FVector3f Mid = (Up[i] + Up[j]) * 0.5f;
					FVector3f Out(Mid.X - Middle.X, Mid.Y - Middle.Y, 0.f);
					Out = Side == 0 ? Out : -Out;
					Face(M, Up[i], Up[j], Down[j], Down[i], Out, Side == 0 ? Band.Colour : Wood);
				}
			}
		}
		// The gunwale: the top edge between the outside and the inside.
		{
			const TArray<FVector3f> Outer = Outline(DeckZ, 1.f), Inner = Outline(DeckZ, 0.96f);
			for (int32 i = 0; i < Outer.Num(); ++i)
			{
				const int32 j = (i + 1) % Outer.Num();
				Face(M, Outer[i], Outer[j], Inner[j], Inner[i], FVector3f(0.f, 0.f, 1.f), Wood);
			}
		}
		// The bottom, with the window cut out of it: a piece at the stern, one at the bow, and a strip down each side
		// of the window. Each is drawn underneath (dark red) and as the floor inside (wood).
		TArray<TArray<FVector2f>> Pieces;
		const float Ws = BottomHalfWidth(WindowMin.X), Wb = BottomHalfWidth(WindowMax.X);
		Pieces.Add(TArray<FVector2f>{ FVector2f(KeelX[0], -KeelW[0]), FVector2f(WindowMin.X, -Ws), FVector2f(WindowMin.X, Ws), FVector2f(KeelX[0], KeelW[0]) });
		Pieces.Add(TArray<FVector2f>{ FVector2f(WindowMax.X, -Wb), FVector2f(KeelX[3], -KeelW[3]), FVector2f(KeelX[4], 0.f), FVector2f(KeelX[3], KeelW[3]), FVector2f(WindowMax.X, Wb) });
		const float StripX[] = { WindowMin.X, KeelX[1], KeelX[2], WindowMax.X };
		for (int32 k = 0; k + 1 < static_cast<int32>(UE_ARRAY_COUNT(StripX)); ++k)
		{
			const float X0 = StripX[k], X1 = StripX[k + 1];
			const float W0 = BottomHalfWidth(X0), W1 = BottomHalfWidth(X1);
			for (const float S : { 1.f, -1.f })
			{
				Pieces.Add(TArray<FVector2f>{ FVector2f(X0, WindowMax.Y * S), FVector2f(X1, WindowMax.Y * S), FVector2f(X1, W1 * S), FVector2f(X0, W0 * S) });
			}
		}
		for (const TArray<FVector2f>& Piece : Pieces)
		{
			Flat(M, Piece, BottomZ, FVector3f(0.f, 0.f, -1.f), Antifoul);
			Flat(M, Piece, FloorZ, FVector3f(0.f, 0.f, 1.f), Wood);
		}
		// The window's frame: its four edges, between the bottom and the floor, facing into the window.
		{
			const FVector3f A(WindowMin.X, WindowMin.Y, BottomZ), B(WindowMax.X, WindowMin.Y, BottomZ), C(WindowMax.X, WindowMax.Y, BottomZ), D(WindowMin.X, WindowMax.Y, BottomZ);
			const FVector3f Lift(0.f, 0.f, FloorZ - BottomZ);
			Face(M, A, B, B + Lift, A + Lift, FVector3f(0.f, 1.f, 0.f), Wood);
			Face(M, D, C, C + Lift, D + Lift, FVector3f(0.f, -1.f, 0.f), Wood);
			Face(M, A, D, D + Lift, A + Lift, FVector3f(1.f, 0.f, 0.f), Wood);
			Face(M, B, C, C + Lift, B + Lift, FVector3f(-1.f, 0.f, 0.f), Wood);
		}
		// Seats along both sides, looking in over the window.
		Box(M, FVector3f(-150.f, 66.f, -48.f), FVector3f(100.f, 104.f, -40.f), SeatWood);
		Box(M, FVector3f(-150.f, -104.f, -48.f), FVector3f(100.f, -66.f, -40.f), SeatWood);
		// A canopy on four posts, for the shade a tour boat would have.
		for (const float Px : { -200.f, 100.f })
		{
			for (const float Py : { -110.f, 110.f })
			{
				Box(M, FVector3f(Px - 3.f, Py - 3.f, DeckZ), FVector3f(Px + 3.f, Py + 3.f, 200.f), CanopyWhite);
			}
		}
		Box(M, FVector3f(-220.f, -125.f, 200.f), FVector3f(120.f, 125.f, 206.f), CanopyWhite);
		M.ComputeNormals();
		return M;
	}

	/** The glass in the window: a clear sheet, faced both ways. */
	FSeaMesh GlassMesh()
	{
		FSeaMesh M;
		const TArray<FVector2f> Sheet = { FVector2f(WindowMin.X, WindowMin.Y), FVector2f(WindowMax.X, WindowMin.Y), FVector2f(WindowMax.X, WindowMax.Y), FVector2f(WindowMin.X, WindowMax.Y) };
		Flat(M, Sheet, -86.5f, FVector3f(0.f, 0.f, 1.f), FLinearColor::White);
		Flat(M, Sheet, -87.5f, FVector3f(0.f, 0.f, -1.f), FLinearColor::White);
		M.ComputeNormals();
		return M;
	}
}

AGlassBoat::AGlassBoat()
{
	PrimaryActorTick.bCanEverTick = true;
	Base = CreateDefaultSubobject<USceneComponent>(TEXT("Base"));
	RootComponent = Base;

	Hull = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hull"));
	Hull->SetupAttachment(Base);
	Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 0.3.3: no shadow. Its hard-edged rectangle on the sand looked like a slab lying there, and through the glass the
	// boat's own shadow framed the view; its painted underside now shows where it is from below.
	Hull->SetCastShadow(false);

	Glass = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glass"));
	Glass->SetupAttachment(Base);
	Glass->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Glass->SetCastShadow(false);

	Eye = CreateDefaultSubobject<UCameraComponent>(TEXT("Eye"));
	Eye->SetupAttachment(Base);
	Eye->SetRelativeLocation(EyeSpot);
	Eye->SetFieldOfView(90.f);
}

void AGlassBoat::Build(const FSeaLayout& Layout)
{
	// The loop goes round the middle of the cove. If any of it is over water shallower than 3 m (the floor itself,
	// not counting rock on it), it is drawn in a little and checked again.
	for (int32 Try = 0; Try < 5; ++Try)
	{
		bool bDeep = true;
		for (int32 k = 0; k < 48 && bDeep; ++k)
		{
			const float A = 2.f * PI * k / 48.f;
			bDeep = Layout.SeabedZ(Centre.X + Radii.X * FMath::Cos(A), Centre.Y + Radii.Y * FMath::Sin(A)) < -300.f;
		}
		if (bDeep)
		{
			break;
		}
		Radii *= 0.85;
	}

	UMaterialInterface* HullMaterial = SeaMeshAsset::LoadMaterial(TEXT("M_SeaBoat"));
	UMaterialInterface* GlassMaterial = SeaMeshAsset::LoadMaterial(TEXT("M_SeaGlass"));
	Hull->SetStaticMesh(SeaMeshAsset::MakeTransient(HullMesh(), HullMaterial, this, false));
	Hull->SetMaterial(0, HullMaterial);
	Glass->SetStaticMesh(SeaMeshAsset::MakeTransient(GlassMesh(), GlassMaterial, this, false));
	Glass->SetMaterial(0, GlassMaterial);
	// Before the editor has built M_SeaGlass, LoadMaterial hands back the engine's plain grey, which is solid and
	// would hide the sea. Then the window is left open instead.
	Glass->SetVisibility(GlassMaterial != UMaterial::GetDefaultMaterial(MD_Surface));
	Place();
}

void AGlassBoat::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	// Along the loop at a steady speed: how far round the ellipse that is depends on how stretched it is here.
	const FVector2D Along(-Radii.X * FMath::Sin(Angle), Radii.Y * FMath::Cos(Angle));
	Angle = FMath::Fmod(Angle + Speed * Dt / FMath::Max(static_cast<float>(Along.Size()), 1.f), 2.f * PI);
	Place();
}

void AGlassBoat::Place()
{
	const FVector2D At(Centre.X + Radii.X * FMath::Cos(Angle), Centre.Y + Radii.Y * FMath::Sin(Angle));
	const FVector2D Along(-Radii.X * FMath::Sin(Angle), Radii.Y * FMath::Cos(Angle));
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Along.Y), static_cast<float>(Along.X)));
	// Riding the swell a little: up and down a few centimetres, and a slow roll and pitch.
	const float Bob = 2.5f * FMath::Sin(Clock * 0.8f);
	const FRotator Rock(1.f * FMath::Sin(Clock * 0.6f), Yaw, 1.5f * FMath::Sin(Clock * 0.75f + 1.f));
	SetActorLocationAndRotation(FVector(At.X, At.Y, Bob), Rock);
}

bool AGlassBoat::CanBoardFrom(const FVector& Spot) const
{
	// Within 3 m of the surface, and within 6 m of the boat's middle across the water.
	const float Reach = 600.f;
	return Spot.Z > -300.f && FVector::DistSquared2D(Spot, GetActorLocation()) < Reach * Reach;
}

void AGlassBoat::SetLook(float Yaw, float Pitch)
{
	Eye->SetRelativeRotation(FRotator(Pitch, Yaw, 0.f));
}
