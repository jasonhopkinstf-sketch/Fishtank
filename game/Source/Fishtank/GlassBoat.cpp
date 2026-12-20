#include "GlassBoat.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "SeaLayout.h"
#include "SeaMesh.h"
#include "SeaMeshAsset.h"
#include "Templates/Function.h"

namespace
{
	// Paint, carried in the vertex colours (M_SeaBoat paints with them).
	const FLinearColor TopsideBlue(0.08f, 0.25f, 0.55f);
	const FLinearColor HullWhite(0.85f, 0.86f, 0.82f);
	// 0.3.4: a dark navy stripe along the waterline (a boot-top), between the white and the red bottom.
	const FLinearColor BootTop(0.03f, 0.06f, 0.16f);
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
	// 0.3.4: sheer, how much the gunwale rises above DeckZ at each point (higher at the bow).
	const float Sheer[] = { 6.f, 0.f, 0.f, 12.f, 28.f };
	constexpr int32 PlanPoints = 5;
	const float DeckZ = 60.f;     // the gunwale, above the water
	const float BottomZ = -90.f;  // the bottom of the hull, under the water
	const float FloorZ = -84.f;   // the floor inside
	// 0.3.4: how far the bottom rises towards the bow (rocker), from nothing at the window's front edge to this at the
	// stem, so from below and from the side the hull has a boat's line rather than a box's.
	const float BowRise = 50.f;
	// 0.3.4: two bilge keels under the bottom, either side of the window (cm, boat's own Y; how deep below the bottom).
	const float BilgeKeelY = 80.f;
	const float BilgeKeelDepth = 14.f;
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

	/**
	 * A flat, convex shape at height Z (corners in order round it), facing Out (up or down). 0.3.4: Lift(X) is added to
	 * each corner's height, for the bottom and floor rising towards the bow.
	 */
	void Flat(FSeaMesh& M, const TArray<FVector2f>& Corners, float Z, const FVector3f& Out, const FLinearColor& Colour, TFunctionRef<float(float)> Lift = [](float) { return 0.f; })
	{
		TArray<int32> Ids;
		for (const FVector2f& C : Corners)
		{
			Ids.Add(M.Add(FVector3f(C.X, C.Y, Z + Lift(C.X)), FVector2f::ZeroVector, Colour));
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

	/** 0.3.4: the bottom's height at X along the boat: flat under the window and aft, rising towards the bow. */
	float BottomAt(float X)
	{
		const float t = FMath::Clamp((X - 150.f) / (KeelX[PlanPoints - 1] - 150.f), 0.f, 1.f);
		return BottomZ + BowRise * FMath::Pow(t * t * (3.f - 2.f * t), 1.5f);
	}

	/** 0.3.4: how far down the side from the gunwale (0) to the bottom (1) height Z is at plan point i. */
	float DownAt(int32 i, float Z)
	{
		const float Top = DeckZ + Sheer[i], Bottom = BottomAt(KeelX[i]);
		return FMath::Clamp((Top - Z) / FMath::Max(Top - Bottom, 1.f), 0.f, 1.f);
	}

	/**
	 * The hull's outline A of the way from height ZTop down to ZBottom, round from the stern up the right side to the
	 * bow and back down the left. 0.3.4: heights are taken at each plan point (a Z above the gunwale gives the gunwale,
	 * which rises to the bow; below the bottom, the bottom, which rises too), so a ring between two heights follows the
	 * sheer and the rocker; the sides stay full most of the way down, then turn in under a rounded bilge.
	 */
	TArray<FVector3f> OutlineBetween(float ZTop, float ZBottom, float A, float Shrink)
	{
		TArray<FVector3f> Ring;
		for (int32 i = 0; i < PlanPoints; ++i)
		{
			const float T = FMath::Lerp(DownAt(i, ZTop), DownAt(i, ZBottom), A); // 0 at the gunwale, 1 at the bottom
			const float Top = DeckZ + Sheer[i], Bottom = BottomAt(KeelX[i]);
			Ring.Add(FVector3f(FMath::Lerp(DeckX[i], KeelX[i], T), FMath::Lerp(DeckW[i], KeelW[i], T * T), FMath::Lerp(Top, Bottom, T)));
		}
		for (int32 i = PlanPoints - 2; i >= 0; --i)
		{
			Ring.Add(FVector3f(Ring[i].X, -Ring[i].Y, Ring[i].Z));
		}
		// The inside of the hull: the same shape drawn in a little towards the middle.
		for (FVector3f& P : Ring)
		{
			P.X = Middle.X + (P.X - Middle.X) * Shrink;
			P.Y = Middle.Y + (P.Y - Middle.Y) * Shrink;
		}
		return Ring;
	}

	/** The hull's outline at height Z (see OutlineBetween). */
	TArray<FVector3f> Outline(float Z, float Shrink)
	{
		return OutlineBetween(Z, Z, 0.f, Shrink);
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
		// 0.3.4: a navy boot-top stripe at the waterline, and each band cut into steps, so the bilge turns in round.
		// Above (Up) and Below (Down) mean the gunwale and the bottom, which rise towards the bow.
		const float Up = 1000.f, Down = -1000.f;
		struct FBand
		{
			float Top, Bottom;
			FLinearColor Colour;
			int32 Steps;
		};
		const FBand Bands[] = { { Up, 20.f, TopsideBlue, 1 }, { 20.f, 2.f, HullWhite, 1 }, { 2.f, -12.f, BootTop, 1 }, { -12.f, Down, Antifoul, 4 } };
		for (const FBand& Band : Bands)
		{
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const float Shrink = Side == 0 ? 1.f : 0.96f;
				// The band's rings, by how far down each plan point they are, so the steps follow the sheer and rocker
				// and the bilge turns in round.
				TArray<TArray<FVector3f>> Rings;
				for (int32 k = 0; k <= Band.Steps; ++k)
				{
					Rings.Add(OutlineBetween(Band.Top, Band.Bottom, static_cast<float>(k) / Band.Steps, Shrink));
				}
				for (int32 k = 0; k < Band.Steps; ++k)
				{
					const TArray<FVector3f>& Above = Rings[k];
					const TArray<FVector3f>& Below = Rings[k + 1];
					for (int32 i = 0; i < Above.Num(); ++i)
					{
						const int32 j = (i + 1) % Above.Num();
						const FVector3f Mid = (Above[i] + Above[j]) * 0.5f;
						FVector3f Out(Mid.X - Middle.X, Mid.Y - Middle.Y, 0.f);
						Out = Side == 0 ? Out : -Out;
						Face(M, Above[i], Above[j], Below[j], Below[i], Out, Side == 0 ? Band.Colour : Wood);
					}
				}
			}
		}
		// 0.3.4: two bilge keels along the bottom, either side of the window, so from below it reads as a boat's bottom.
		for (const float S : { 1.f, -1.f })
		{
			const float Y0 = S * BilgeKeelY - 3.f, Y1 = S * BilgeKeelY + 3.f;
			Box(M, FVector3f(-260.f, FMath::Min(Y0, Y1), BottomZ - BilgeKeelDepth), FVector3f(120.f, FMath::Max(Y0, Y1), BottomZ + 1.f), FLinearColor(Antifoul.R * 0.7f, Antifoul.G * 0.7f, Antifoul.B * 0.7f));
		}
		// The gunwale: the top edge between the outside and the inside.
		{
			const TArray<FVector3f> Outer = Outline(Up, 1.f), Inner = Outline(Up, 0.96f);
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
		// 0.3.4: the bottom and the floor over it rise towards the bow with the rocker.
		auto Rise = [](float X) { return BottomAt(X) - BottomZ; };
		for (const TArray<FVector2f>& Piece : Pieces)
		{
			Flat(M, Piece, BottomZ, FVector3f(0.f, 0.f, -1.f), Antifoul, Rise);
			Flat(M, Piece, FloorZ, FVector3f(0.f, 0.f, 1.f), Wood, Rise);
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

	/**
	 * 0.3.4: foam at the waterline and the boat's wake, just under the surface (Z = 0): a band round the hull, and
	 * behind the stern two arms spreading back and a churned strip down the middle. The colour's red is how solid the
	 * foam is (M_SeaFoam): most at the hull, fading out to nothing at the far edges and the wake's end.
	 * 0.3.5: green marks the wake (1) from the ring round the hull (0), so M_SeaFoam can fade the wake out from afar and
	 * when seen at a low angle. The wake is short (arms 3.5 m, was 9; the churn 2.5 m, was 4.5), fades out steadily
	 * along its length, and each strip is soft at its sides (clear at both edges, most down its middle) instead of a
	 * hard-edged ribbon, which from the start read as a long thin white streak off the stern.
	 */
	FSeaMesh FoamMesh()
	{
		FSeaMesh M;
		const float Z = -2.f;
		const FLinearColor Solid(0.85f, 0.f, 0.f), Clear(0.f, 0.f, 0.f);
		const FLinearColor Thin(0.4f, 1.f, 0.f);
		// The band: the hull's outline at the waterline, and the same pushed out about 35 cm.
		const TArray<FVector3f> Ring = Outline(0.f, 1.f);
		const int32 Base = M.Num();
		for (const FVector3f& P : Ring)
		{
			const FVector3f Out = FVector3f(P.X - Middle.X, P.Y - Middle.Y, 0.f).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
			M.Add(FVector3f(P.X, P.Y, Z), FVector2f::ZeroVector, Solid);
			M.Add(FVector3f(P.X, P.Y, Z) + Out * 35.f, FVector2f::ZeroVector, Clear);
		}
		for (int32 i = 0; i < Ring.Num(); ++i)
		{
			const int32 j = (i + 1) % Ring.Num();
			M.Quad(Base + i * 2, Base + j * 2, Base + j * 2 + 1, Base + i * 2 + 1);
		}
		// A strip from From going back along Dir, Len long, Width0 to Width1 wide, in Steps, fading out along it and to
		// nothing at both sides (three points across: an edge, the middle, the other edge).
		auto Strip = [&M, Z](const FVector2f& From, const FVector2f& Dir, float Len, float Width0, float Width1, const FLinearColor& Start)
		{
			const int32 Steps = 6;
			const FVector2f D = Dir.GetSafeNormal();
			const FVector2f Side(-D.Y, D.X);
			const FLinearColor Edge(0.f, Start.G, 0.f);
			const int32 First = M.Num();
			for (int32 k = 0; k <= Steps; ++k)
			{
				const float t = static_cast<float>(k) / Steps;
				const FVector2f C = From + D * (Len * t);
				const float W = FMath::Lerp(Width0, Width1, t) * 0.5f;
				const FLinearColor Col(Start.R * (1.f - t) * (1.f - 0.5f * t), Start.G, 0.f);
				M.Add(FVector3f(C.X - Side.X * W, C.Y - Side.Y * W, Z), FVector2f::ZeroVector, Edge);
				M.Add(FVector3f(C.X, C.Y, Z), FVector2f::ZeroVector, Col);
				M.Add(FVector3f(C.X + Side.X * W, C.Y + Side.Y * W, Z), FVector2f::ZeroVector, Edge);
			}
			for (int32 k = 0; k < Steps; ++k)
			{
				const int32 A = First + k * 3, B = A + 3;
				M.Quad(A, A + 1, B + 1, B);
				M.Quad(A + 1, A + 2, B + 2, B + 1);
			}
		};
		// The wake: from each stern quarter, spreading back about 10 degrees out, and the churn down the middle.
		const float Stern = DeckX[0];
		for (const float S : { 1.f, -1.f })
		{
			Strip(FVector2f(Stern + 20.f, S * DeckW[0] * 0.85f), FVector2f(-1.f, S * 0.18f), 350.f, 40.f, 110.f, Thin);
		}
		Strip(FVector2f(Stern + 10.f, 0.f), FVector2f(-1.f, 0.f), 250.f, 160.f, 220.f, Thin);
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

	// 0.3.4: foam at the waterline and the wake. It is see-through, as the sea's surface is; drawn after the surface
	// (a higher sort priority), since from below it lies just in front of it.
	Foam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Foam"));
	Foam->SetupAttachment(Base);
	Foam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Foam->SetCastShadow(false);
	Foam->SetTranslucentSortPriority(1);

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
	// 0.3.4: the foam, likewise left out until M_SeaFoam is built.
	UMaterialInterface* FoamMaterial = SeaMeshAsset::LoadMaterial(TEXT("M_SeaFoam"));
	Foam->SetStaticMesh(SeaMeshAsset::MakeTransient(FoamMesh(), FoamMaterial, this, false));
	Foam->SetMaterial(0, FoamMaterial);
	Foam->SetVisibility(FoamMaterial != UMaterial::GetDefaultMaterial(MD_Surface));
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
