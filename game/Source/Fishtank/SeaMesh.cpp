#include "SeaMesh.h"

// ---------------------------------------------------------------------------------------------------------------
// FSeaMesh

int32 FSeaMesh::Add(const FVector3f& Position, const FVector2f& Uv, const FLinearColor& Colour)
{
	P.Add(Position);
	N.Add(FVector3f::UpVector);
	UV.Add(Uv);
	C.Add(Colour);
	return P.Num() - 1;
}

void FSeaMesh::Tri(int32 A, int32 B, int32 Cc)
{
	I.Add(A);
	I.Add(B);
	I.Add(Cc);
}

void FSeaMesh::Quad(int32 A, int32 B, int32 Cc, int32 D)
{
	Tri(A, B, Cc);
	Tri(A, Cc, D);
}

void FSeaMesh::ComputeNormals()
{
	TArray<FVector3f> Sum;
	Sum.SetNumZeroed(P.Num());
	for (int32 k = 0; k + 2 < I.Num(); k += 3)
	{
		const FVector3f& A = P[I[k]];
		const FVector3f& B = P[I[k + 1]];
		const FVector3f& Cc = P[I[k + 2]];
		// Not normalised: bigger triangles count for more.
		const FVector3f Face = FVector3f::CrossProduct(B - A, Cc - A);
		Sum[I[k]] += Face;
		Sum[I[k + 1]] += Face;
		Sum[I[k + 2]] += Face;
	}
	for (int32 v = 0; v < P.Num(); ++v)
	{
		N[v] = Sum[v].GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
	}
}

void FSeaMesh::SmoothNormals(int32 Passes)
{
	for (int32 Pass = 0; Pass < Passes; ++Pass)
	{
		TArray<FVector3f> Sum = N;
		for (int32 k = 0; k + 2 < I.Num(); k += 3)
		{
			const int32 A = I[k], B = I[k + 1], Cc = I[k + 2];
			Sum[A] += N[B] + N[Cc];
			Sum[B] += N[A] + N[Cc];
			Sum[Cc] += N[A] + N[B];
		}
		for (int32 v = 0; v < P.Num(); ++v)
		{
			N[v] = Sum[v].GetSafeNormal(UE_SMALL_NUMBER, N[v]);
		}
	}
}

void FSeaMesh::Append(const FSeaMesh& Other)
{
	const int32 Base = P.Num();
	P.Append(Other.P);
	N.Append(Other.N);
	UV.Append(Other.UV);
	C.Append(Other.C);
	I.Reserve(I.Num() + Other.I.Num());
	for (int32 Index : Other.I)
	{
		I.Add(Base + Index);
	}
}

void FSeaMesh::Transform(const FTransform3f& T)
{
	for (int32 v = 0; v < P.Num(); ++v)
	{
		P[v] = T.TransformPosition(P[v]);
		N[v] = T.TransformVectorNoScale(N[v]).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
	}
	// A mirror (an odd number of negative scales) turns the triangles inside out: turn them back.
	const FVector3f S = T.GetScale3D();
	if (S.X * S.Y * S.Z < 0.f)
	{
		for (int32 k = 0; k + 2 < I.Num(); k += 3)
		{
			Swap(I[k + 1], I[k + 2]);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Noise

namespace SeaNoise
{
	float Hash(int32 X, int32 Y, int32 Z, int32 Seed)
	{
		uint32 h = static_cast<uint32>(X) * 0x8da6b343u ^ static_cast<uint32>(Y) * 0xd8163841u ^ static_cast<uint32>(Z) * 0xcb1ab31fu ^ static_cast<uint32>(Seed) * 0x9e3779b9u;
		h ^= h >> 13;
		h *= 0x5bd1e995u;
		h ^= h >> 15;
		return static_cast<float>(h & 0x00ffffffu) / static_cast<float>(0x01000000u);
	}

	float Rand(int32 N, int32 Seed)
	{
		return Hash(N, N * 7 + 3, N * 13 + 5, Seed);
	}

	static float Fade(float t)
	{
		return t * t * t * (t * (t * 6.f - 15.f) + 10.f);
	}

	float Value(const FVector3f& Point, int32 Seed)
	{
		const int32 X0 = FMath::FloorToInt(Point.X);
		const int32 Y0 = FMath::FloorToInt(Point.Y);
		const int32 Z0 = FMath::FloorToInt(Point.Z);
		const float fx = Fade(Point.X - X0);
		const float fy = Fade(Point.Y - Y0);
		const float fz = Fade(Point.Z - Z0);
		float Corner[2][2][2];
		for (int32 a = 0; a < 2; ++a)
		{
			for (int32 b = 0; b < 2; ++b)
			{
				for (int32 c = 0; c < 2; ++c)
				{
					Corner[a][b][c] = Hash(X0 + a, Y0 + b, Z0 + c, Seed);
				}
			}
		}
		const float x00 = FMath::Lerp(Corner[0][0][0], Corner[1][0][0], fx);
		const float x10 = FMath::Lerp(Corner[0][1][0], Corner[1][1][0], fx);
		const float x01 = FMath::Lerp(Corner[0][0][1], Corner[1][0][1], fx);
		const float x11 = FMath::Lerp(Corner[0][1][1], Corner[1][1][1], fx);
		const float y0 = FMath::Lerp(x00, x10, fy);
		const float y1 = FMath::Lerp(x01, x11, fy);
		return FMath::Lerp(y0, y1, fz) * 2.f - 1.f;
	}

	float Fbm(const FVector3f& Point, int32 Octaves, int32 Seed)
	{
		float Sum = 0.f;
		float Amp = 0.5f;
		float Total = 0.f;
		FVector3f Q = Point;
		for (int32 o = 0; o < Octaves; ++o)
		{
			Sum += Amp * Value(Q, Seed + o * 101);
			Total += Amp;
			Amp *= 0.5f;
			Q = Q * 2.03f + FVector3f(17.1f, 3.7f, 9.3f);
		}
		return Total > 0.f ? Sum / Total : 0.f;
	}

	float Ridged(const FVector3f& Point, int32 Octaves, int32 Seed)
	{
		float Sum = 0.f;
		float Amp = 0.5f;
		float Total = 0.f;
		FVector3f Q = Point;
		for (int32 o = 0; o < Octaves; ++o)
		{
			const float r = 1.f - FMath::Abs(Value(Q, Seed + o * 211));
			Sum += Amp * r * r;
			Total += Amp;
			Amp *= 0.5f;
			Q = Q * 2.1f + FVector3f(5.3f, 11.9f, 2.1f);
		}
		return Total > 0.f ? Sum / Total : 0.f;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Shapes

namespace
{
	using namespace SeaNoise;

	/** A unit sphere made of triangles, Detail times finer than an icosahedron. */
	FSeaMesh IcoSphere(int32 Detail)
	{
		FSeaMesh M;
		const float t = (1.f + FMath::Sqrt(5.f)) * 0.5f;
		const FVector3f Start[12] = {
			{ -1, t, 0 }, { 1, t, 0 }, { -1, -t, 0 }, { 1, -t, 0 },
			{ 0, -1, t }, { 0, 1, t }, { 0, -1, -t }, { 0, 1, -t },
			{ t, 0, -1 }, { t, 0, 1 }, { -t, 0, -1 }, { -t, 0, 1 },
		};
		for (const FVector3f& V : Start)
		{
			M.Add(V.GetSafeNormal());
		}
		// Winding throughout: a triangle A, B, C faces the side that (B - A) x (C - A) points to. Unreal draws a
		// triangle from the other side, (C - A) x (B - A), so SeaMeshAsset::ToMeshDescription and the game's
		// fallback in SeaWorld.cpp reverse each triangle on the way out. These faces all point outward.
		const int32 Faces[20][3] = {
			{ 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 },
			{ 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 },
			{ 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 },
			{ 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 },
		};
		TArray<int32> Tris;
		for (const auto& F : Faces)
		{
			Tris.Add(F[0]);
			Tris.Add(F[1]);
			Tris.Add(F[2]);
		}
		for (int32 d = 0; d < Detail; ++d)
		{
			TMap<uint64, int32> Middle;
			auto Mid = [&M, &Middle](int32 A, int32 B)
			{
				const uint64 Key = A < B ? (static_cast<uint64>(A) << 32) | static_cast<uint32>(B) : (static_cast<uint64>(B) << 32) | static_cast<uint32>(A);
				if (const int32* Found = Middle.Find(Key))
				{
					return *Found;
				}
				const int32 V = M.Add(((M.P[A] + M.P[B]) * 0.5f).GetSafeNormal());
				Middle.Add(Key, V);
				return V;
			};
			TArray<int32> Next;
			Next.Reserve(Tris.Num() * 4);
			for (int32 k = 0; k + 2 < Tris.Num(); k += 3)
			{
				const int32 A = Tris[k], B = Tris[k + 1], Cc = Tris[k + 2];
				const int32 AB = Mid(A, B), BC = Mid(B, Cc), CA = Mid(Cc, A);
				Next.Append({ A, AB, CA, B, BC, AB, Cc, CA, BC, AB, BC, CA });
			}
			Tris = MoveTemp(Next);
		}
		for (int32 k = 0; k + 2 < Tris.Num(); k += 3)
		{
			M.Tri(Tris[k], Tris[k + 1], Tris[k + 2]);
		}
		return M;
	}

	/** A tube from A to B, its radius going from R0 to R1, Sides round, open at the ends. Sway: the UV.y at each end. */
	void Tube(FSeaMesh& M, const FVector3f& A, const FVector3f& B, float R0, float R1, int32 Sides, const FLinearColor& C0, const FLinearColor& C1, float Phase = 0.f, float Sway0 = 0.f, float Sway1 = 0.f)
	{
		const FVector3f Axis = (B - A).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
		const FVector3f Side = (FMath::Abs(Axis.Z) < 0.9f ? FVector3f::CrossProduct(Axis, FVector3f::UpVector) : FVector3f::CrossProduct(Axis, FVector3f::ForwardVector)).GetSafeNormal();
		const FVector3f Side2 = FVector3f::CrossProduct(Axis, Side);
		const int32 Base = M.Num();
		for (int32 s = 0; s <= Sides; ++s)
		{
			const float a = 2.f * PI * s / Sides;
			const FVector3f Dir = Side * FMath::Cos(a) + Side2 * FMath::Sin(a);
			M.Add(A + Dir * R0, FVector2f(Phase, Sway0), C0);
			M.Add(B + Dir * R1, FVector2f(Phase, Sway1), C1);
		}
		for (int32 s = 0; s < Sides; ++s)
		{
			const int32 a0 = Base + s * 2, b0 = a0 + 1, a1 = a0 + 2, b1 = a0 + 3;
			M.Quad(a0, a1, b1, b0);
		}
	}

	FLinearColor Shade(const FLinearColor& C, float Amount)
	{
		return FLinearColor(C.R * Amount, C.G * Amount, C.B * Amount, C.A);
	}

	/**
	 * 0.3.4: a bent, tapering limb for coral, from A towards B, bowed through Ctrl (a quadratic curve), Steps rings
	 * along it, Sides round. With bCap the tip is closed with a short rounded point, so branches end in a bud rather
	 * than an open pipe. Colour goes from C0 at A to C1 at B (the cap is C1); UV.y (sway) from Sway0 to Sway1. The
	 * rings follow the curve without twisting, and face outward the same way Tube's do.
	 */
	void Limb(FSeaMesh& M, const FVector3f& A, const FVector3f& Ctrl, const FVector3f& B, float R0, float R1, int32 Steps, int32 Sides,
		const FLinearColor& C0, const FLinearColor& C1, float Phase, float Sway0, float Sway1, bool bCap)
	{
		Steps = FMath::Max(Steps, 1);
		Sides = FMath::Max(Sides, 3);
		auto At = [&](float t) { const float u = 1.f - t; return A * (u * u) + Ctrl * (2.f * u * t) + B * (t * t); };
		auto Along = [&](float t) { return ((Ctrl - A) * (2.f * (1.f - t)) + (B - Ctrl) * (2.f * t)).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector); };
		FVector3f Axis = Along(0.f);
		FVector3f Side = (FMath::Abs(Axis.Z) < 0.9f ? FVector3f::CrossProduct(Axis, FVector3f::UpVector) : FVector3f::CrossProduct(Axis, FVector3f::ForwardVector)).GetSafeNormal();
		const int32 Base = M.Num();
		for (int32 i = 0; i <= Steps; ++i)
		{
			const float t = static_cast<float>(i) / Steps;
			Axis = Along(t);
			// Carry the side vector along the curve, so the rings don't twist.
			Side = (Side - Axis * FVector3f::DotProduct(Side, Axis)).GetSafeNormal(UE_SMALL_NUMBER, Side);
			const FVector3f Side2 = FVector3f::CrossProduct(Axis, Side);
			const FVector3f C = At(t);
			const float R = FMath::Lerp(R0, R1, t);
			const FLinearColor Col = FMath::Lerp(C0, C1, t);
			const float Sway = FMath::Lerp(Sway0, Sway1, t);
			for (int32 s = 0; s <= Sides; ++s)
			{
				const float a = 2.f * PI * s / Sides;
				M.Add(C + (Side * FMath::Cos(a) + Side2 * FMath::Sin(a)) * R, FVector2f(Phase, Sway), Col);
			}
		}
		for (int32 i = 0; i < Steps; ++i)
		{
			for (int32 s = 0; s < Sides; ++s)
			{
				const int32 a0 = Base + i * (Sides + 1) + s, a1 = a0 + 1;
				const int32 b0 = a0 + Sides + 1, b1 = b0 + 1;
				M.Quad(a0, a1, b1, b0);
			}
		}
		if (bCap)
		{
			const int32 Last = Base + Steps * (Sides + 1);
			const int32 Tip = M.Add(B + Along(1.f) * R1 * 1.3f, FVector2f(Phase, Sway1), C1);
			for (int32 s = 0; s < Sides; ++s)
			{
				M.Tri(Last + s, Last + s + 1, Tip);
			}
		}
	}

	/** 0.3.4: turns V about the unit axis Axis by Angle (radians). */
	FVector3f Turned(const FVector3f& V, const FVector3f& Axis, float Angle)
	{
		return V * FMath::Cos(Angle) + FVector3f::CrossProduct(Axis, V) * FMath::Sin(Angle) + Axis * FVector3f::DotProduct(Axis, V) * (1.f - FMath::Cos(Angle));
	}
}

namespace SeaShapes
{
	using namespace SeaNoise;

	FVector3f RockPoint(const FVector3f& Radii, int32 Seed, float Roughness, int32 Detail, const FVector3f& Dir, float Undercut)
	{
		const FVector3f D = Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
		const FVector3f Offset(Rand(1, Seed) * 50.f, Rand(2, Seed) * 50.f, Rand(3, Seed) * 50.f);
		// Larger rocks get more, finer breaks: the noise is in metres of rock, not fractions of it.
		const float Largest = FMath::Max(Radii.X, FMath::Max(Radii.Y, Radii.Z));
		const float Scale = Largest / 100.f;
		// 0.3.4: tall, narrow rocks (the outcrops and pinnacles) were sharp faceted spikes: the noise was laid on the
		// sphere of directions, so on a rock three times taller than wide every lump was stretched into a vertical
		// ridge, and it pushed out along the stretched radius, so the top grew a spike as long as a third of the rock's
		// height. Tall is 0 for an ordinary rock (no change) and 1 for one more than about twice as tall as wide; for
		// those the noise follows the rock's own proportions (round lumps), pushes out across the surface by at most
		// a share of the narrow width, has fewer sharp breaks and more broad lumps, and the top is a blunt dome.
		const float Narrow = FMath::Max(FMath::Min(Radii.X, Radii.Y), 1.f);
		const float Tall = FMath::Clamp((Radii.Z / Narrow - 1.15f) / 0.85f, 0.f, 1.f);
		const FVector3f Shape = Radii / FMath::Max(Largest, 1.f);
		const FVector3f Q = FMath::Lerp(D, D * Shape, Tall) * (1.2f + 0.25f * Scale) + Offset;
		// 0.3.3: no noise finer than the triangles can show (it read as facets and spikes): one octave fewer for each
		// step less detail, and the sharp breaks are gentler on small, coarsely cut rocks.
		const int32 Detail1 = FMath::Clamp(Detail, 1, 6);
		const float Lumps = Fbm(Q, FMath::Clamp(Detail1, 2, 5), Seed);
		const float Breaks = Ridged(Q * 1.7f, Detail1 >= 5 ? 3 : 2, Seed + 7) - 0.5f;
		// Rock breaks in shelves: a little stepping in height reads as strata. 0.3.3: a soft notch, not a hard step
		// (the step was a crease in the light).
		const float Band = FMath::Frac(D.Z * (2.f + Rand(4, Seed) * 3.f));
		const float Shelf = -0.04f * FMath::Exp(-FMath::Square((Band - 0.07f) / 0.06f));
		const float LumpW = 0.7f + 0.25f * Tall;
		const float BreakW = (Detail1 >= 4 ? 0.55f : 0.4f) * (1.f - 0.75f * Tall);
		float r = 1.f + Roughness * (LumpW * Lumps + BreakW * Breaks) + Shelf * Roughness;
		r = FMath::Max(r, 0.35f);
		FVector3f Pos = D * Radii * r;
		if (Tall > 0.f)
		{
			// Out across the surface (along the smooth shape's normal) by up to about the narrow radius times the
			// noise, and a blunter, rounder top.
			const FVector3f Smooth = D * Radii;
			const FVector3f Across = (D / Radii).GetSafeNormal(UE_SMALL_NUMBER, D);
			FVector3f Lumpy = Smooth + Across * ((r - 1.f) * Narrow * 1.1f);
			const float Dome = 1.f + 0.3f * FMath::SmoothStep(0.25f, 0.9f, D.Z);
			Lumpy.X *= Dome;
			Lumpy.Y *= Dome;
			Lumpy.Z *= 1.f - 0.06f * FMath::SmoothStep(0.5f, 1.f, D.Z);
			Pos = FMath::Lerp(Pos, Lumpy, Tall);
		}
		if (Undercut > 0.f)
		{
			// Pulled in below the middle and a little wider just above it: a ledge with a hollow under it.
			const float In = 1.f - FMath::SmoothStep(-0.7f, 0.1f, D.Z);
			const float Lip = FMath::SmoothStep(-0.1f, 0.35f, D.Z) * (1.f - FMath::SmoothStep(0.45f, 0.95f, D.Z));
			const float Across = (1.f - Undercut * In) * (1.f + 0.3f * Undercut * Lip);
			Pos.X *= Across;
			Pos.Y *= Across;
		}
		return Pos;
	}

	FSeaMesh Rock(const FVector3f& Radii, int32 Seed, float Roughness, int32 Detail, float Undercut)
	{
		FSeaMesh M = IcoSphere(FMath::Clamp(Detail, 1, 6));
		for (int32 v = 0; v < M.Num(); ++v)
		{
			M.P[v] = RockPoint(Radii, Seed, Roughness, Detail, M.P[v], Undercut);
			// No sway: rocks, and the bodies of kina, sponges and the like, stay put.
			M.UV[v] = FVector2f::ZeroVector;
		}
		M.ComputeNormals();
		// 0.3.3: rougher rock is softened more in the light, so it reads as worn stone, not cut facets. 0.3.4: tall
		// outcrops one pass more, so they read as rounded lumps.
		const bool bTall = Radii.Z > 1.6f * FMath::Max(FMath::Min(Radii.X, Radii.Y), 1.f);
		M.SmoothNormals((Roughness >= 0.3f ? 2 : 1) + (bTall ? 1 : 0));
		return M;
	}

	FSeaMesh Arch(float Hole, float Thick, int32 Seed)
	{
		FSeaMesh M;
		const int32 U = 72, V = 24;
		const float R = Hole + Thick;
		// The layout sets the ring's centre this far above the sand (SeaLayout: Hole * 0.85).
		const float FloorZ = -0.85f * Hole;
		const FVector3f Offset(Rand(11, Seed) * 40.f, Rand(12, Seed) * 40.f, Rand(13, Seed) * 40.f);
		for (int32 u = 0; u <= U; ++u)
		{
			const float a = 2.f * PI * u / U;
			// Heavier at the foot, where the ring meets the floor.
			const float Foot = 1.f + 0.7f * FMath::Max(0.f, -FMath::Sin(a));
			const float r = Thick * Foot;
			const FVector3f Centre(FMath::Cos(a) * R, 0.f, FMath::Sin(a) * R);
			for (int32 v = 0; v <= V; ++v)
			{
				const float b = 2.f * PI * v / V;
				FVector3f Out = FVector3f(FMath::Cos(a) * FMath::Cos(b), 1.35f * FMath::Sin(b), FMath::Sin(a) * FMath::Cos(b));
				const FVector3f Raw = Centre + Out * r;
				const FVector3f Q = Raw / 160.f + Offset;
				// Near the sand the ridged shards stuck out of the floor at an angle. There the rock flares out
				// into a smooth skirt instead, so each foot settles into the sand like a mound.
				const float Sink = FMath::Clamp((FloorZ + Thick - Raw.Z) / (1.5f * Thick), 0.f, 1.f);
				const float Bump = 0.32f * (1.f - 0.75f * Sink) * Fbm(Q, 5, Seed) + 0.22f * (1.f - Sink) * (Ridged(Q * 1.6f, 3, Seed + 3) - 0.5f);
				FVector3f Pos = Centre + Out * r * (1.f + Bump);
				Pos.X += Out.X * r * 0.9f * Sink * Sink;
				Pos.Y += Out.Y * r * 0.9f * Sink * Sink;
				M.Add(Pos, FVector2f(Rand(5, Seed), 0.f));
			}
		}
		for (int32 u = 0; u < U; ++u)
		{
			for (int32 v = 0; v < V; ++v)
			{
				const int32 a0 = u * (V + 1) + v, a1 = (u + 1) * (V + 1) + v;
				M.Quad(a0, a0 + 1, a1 + 1, a1);
			}
		}
		M.ComputeNormals();
		M.SmoothNormals(1); // 0.3.3: worn stone, not facets
		return M;
	}

	FSeaMesh Tunnel(const TArray<FVector3f>& Path, float Radius, float Wall, int32 Seed)
	{
		FSeaMesh M;
		if (Path.Num() < 2)
		{
			return M;
		}
		// Catmull-Rom through the points, about every 40 cm.
		TArray<FVector3f> Line;
		for (int32 k = 0; k + 1 < Path.Num(); ++k)
		{
			const FVector3f P0 = Path[FMath::Max(k - 1, 0)], P1 = Path[k], P2 = Path[k + 1], P3 = Path[FMath::Min(k + 2, Path.Num() - 1)];
			const int32 Steps = FMath::Max(2, FMath::CeilToInt((P2 - P1).Size() / 40.f));
			for (int32 s = 0; s < Steps; ++s)
			{
				const float t = static_cast<float>(s) / Steps;
				const float t2 = t * t, t3 = t2 * t;
				Line.Add(0.5f * ((2.f * P1) + (-P0 + P2) * t + (2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * t2 + (-P0 + 3.f * P1 - 3.f * P2 + P3) * t3));
			}
		}
		Line.Add(Path.Last());

		const int32 S = 28;
		const FVector3f Offset(Rand(21, Seed) * 40.f, Rand(22, Seed) * 40.f, Rand(23, Seed) * 40.f);
		FVector3f B1 = FVector3f::ZeroVector;
		TArray<int32> InnerStart, OuterStart;
		for (int32 i = 0; i < Line.Num(); ++i)
		{
			const FVector3f T = (Line[FMath::Min(i + 1, Line.Num() - 1)] - Line[FMath::Max(i - 1, 0)]).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
			// Carry the frame along the tunnel so it does not twist.
			if (i == 0)
			{
				B1 = FVector3f::CrossProduct(T, FVector3f::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::RightVector);
			}
			B1 = (B1 - T * FVector3f::DotProduct(B1, T)).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::RightVector);
			const FVector3f B2 = FVector3f::CrossProduct(T, B1);
			InnerStart.Add(M.Num());
			for (int32 s = 0; s <= S; ++s)
			{
				const float a = 2.f * PI * s / S;
				const FVector3f Dir = B1 * FMath::Cos(a) + B2 * FMath::Sin(a);
				const FVector3f Q = (Line[i] + Dir * Radius) / 140.f + Offset;
				float r = Radius * (1.f + 0.28f * Fbm(Q, 4, Seed) + 0.15f * (Ridged(Q * 1.5f, 3, Seed + 1) - 0.5f));
				FVector3f Pos = Line[i] + Dir * r;
				// A floor of rubble: flatter underneath.
				const float Floor = Line[i].Z - Radius * 0.62f;
				Pos.Z = FMath::Max(Pos.Z, Floor + 6.f * Fbm(Q * 3.f, 2, Seed + 9));
				M.Add(Pos, FVector2f(Rand(5, Seed), 0.f));
			}
			OuterStart.Add(M.Num());
			for (int32 s = 0; s <= S; ++s)
			{
				const float a = 2.f * PI * s / S;
				const FVector3f Dir = B1 * FMath::Cos(a) + B2 * FMath::Sin(a);
				const FVector3f Q = (Line[i] + Dir * (Radius + Wall)) / 200.f + Offset * 1.3f;
				const float r = (Radius + Wall) * (1.f + 0.3f * Fbm(Q, 4, Seed + 4));
				M.Add(Line[i] + Dir * r, FVector2f(Rand(5, Seed), 0.f));
			}
		}
		for (int32 i = 0; i + 1 < Line.Num(); ++i)
		{
			for (int32 s = 0; s < S; ++s)
			{
				// Inside, the walls face the axis; outside, away from it.
				const int32 a = InnerStart[i] + s, b = InnerStart[i + 1] + s;
				M.Quad(a, b, b + 1, a + 1);
				const int32 c = OuterStart[i] + s, d = OuterStart[i + 1] + s;
				M.Quad(c, c + 1, d + 1, d);
			}
		}
		// The two mouths: rings joining the inside to the outside.
		const int32 Last = Line.Num() - 1;
		for (int32 s = 0; s < S; ++s)
		{
			M.Quad(InnerStart[0] + s, InnerStart[0] + s + 1, OuterStart[0] + s + 1, OuterStart[0] + s);
			M.Quad(InnerStart[Last] + s, OuterStart[Last] + s, OuterStart[Last] + s + 1, InnerStart[Last] + s + 1);
		}
		M.ComputeNormals();
		return M;
	}

	FSeaMesh KelpPlant(float Height, int32 Fronds, float Plant, int32 Seed)
	{
		FSeaMesh M;
		const float Total = Height * 1.8f;
		// 0.3.1: olive-green and gold rather than dark brown, which read as black against the bright water.
		const FLinearColor Stalk(0.42f, 0.36f, 0.12f);
		const FLinearColor Leaf = FLinearColor(0.5f, 0.58f, 0.16f) * (0.85f + 0.3f * Rand(1, Seed));
		// The stalk: two thin crossing strips, so it reads from every side.
		for (int32 k = 0; k < 2; ++k)
		{
			const FVector3f Across = k == 0 ? FVector3f(1.f, 0.f, 0.f) : FVector3f(0.f, 1.f, 0.f);
			const int32 Steps = 6;
			const int32 Base = M.Num();
			for (int32 s = 0; s <= Steps; ++s)
			{
				const float t = static_cast<float>(s) / Steps;
				const FVector3f Spine(Rand(2, Seed) * 6.f * t * t, Rand(3, Seed) * 6.f * t * t, Height * t);
				const float Sway = Spine.Z / Total;
				// Thick at the holdfast, tapering to the crown.
				const float Half = FMath::Lerp(4.5f, 2.5f, t);
				M.Add(Spine - Across * Half, FVector2f(Plant, Sway), Stalk);
				M.Add(Spine + Across * Half, FVector2f(Plant, Sway), Stalk);
			}
			for (int32 s = 0; s < Steps; ++s)
			{
				M.Quad(Base + s * 2, Base + s * 2 + 1, Base + s * 2 + 3, Base + s * 2 + 2);
			}
		}
		// The crown: broad fronds rising and drooping out from the top of the stalk.
		const FVector3f Top(Rand(2, Seed) * 6.f, Rand(3, Seed) * 6.f, Height);
		for (int32 f = 0; f < Fronds; ++f)
		{
			const float a = 2.f * PI * (f + 0.4f * Rand(10 + f, Seed)) / Fronds;
			const FVector3f Out(FMath::Cos(a), FMath::Sin(a), 0.f);
			const FVector3f Across(-Out.Y, Out.X, 0.f);
			const float Len = Height * (0.7f + 0.4f * Rand(30 + f, Seed));
			const float Width = 7.f + 5.f * Rand(40 + f, Seed);
			const int32 Steps = 8;
			const int32 Base = M.Num();
			FVector3f Pos = Top;
			for (int32 s = 0; s <= Steps; ++s)
			{
				const float t = static_cast<float>(s) / Steps;
				// Up first, then out, then drooping at the tip.
				const FVector3f Dir = (Out * (0.4f + t) + FVector3f(0.f, 0.f, 1.1f - 1.6f * t)).GetSafeNormal();
				if (s > 0)
				{
					Pos += Dir * (Len / Steps);
				}
				const float W = Width * FMath::Sin(PI * FMath::Clamp(0.15f + 0.85f * t, 0.f, 1.f)) + 1.f;
				const float Sway = FMath::Clamp(Pos.Z / Total + 0.25f * t, 0.f, 1.f);
				const FLinearColor Colour = Leaf * (0.9f + 0.25f * t);
				M.Add(Pos - Across * W, FVector2f(Plant, Sway), Colour);
				M.Add(Pos + Across * W, FVector2f(Plant, Sway), Colour);
			}
			for (int32 s = 0; s < Steps; ++s)
			{
				M.Quad(Base + s * 2, Base + s * 2 + 1, Base + s * 2 + 3, Base + s * 2 + 2);
			}
		}
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Fish(const FFishLook& L)
	{
		FSeaMesh M;
		const float Len = L.Length;
		const float BodyLen = Len * (1.f - L.Tail * 0.55f); // the tail fin takes the rest
		const float Nose = Len * 0.5f;
		const int32 Rings = 22, Round = 16;
		const float a = 0.25f + 0.55f * L.Snout;
		// Shape along the body: the deepest point about a third back, narrowing to the root of the tail.
		auto Profile = [a](float t)
		{
			const float g = FMath::Pow(FMath::Max(t, 0.f), a) * FMath::Pow(FMath::Max(1.f - t, 0.f), 0.85f);
			const float Peak = FMath::Pow(a / (a + 0.85f), a) * FMath::Pow(0.85f / (a + 0.85f), 0.85f);
			return FMath::Max(g / Peak, t > 0.05f ? 0.13f : 0.f);
		};
		auto Paint = [&L](float t, float Up, float SideY, float Seedish)
		{
			FLinearColor C = FMath::Lerp(L.Belly, L.Back, FMath::SmoothStep(-0.35f, 0.45f, Up));
			float Mark = 0.f;
			switch (L.Pattern)
			{
			case 0: // spots
			{
				const float u = t * 18.f, v = Up * 5.f + 3.f;
				const float d = FVector2f(FMath::Frac(u) - 0.5f, FMath::Frac(v) - 0.5f).Size();
				Mark = (Up > -0.2f && d < 0.22f && Rand(FMath::FloorToInt(u) * 31 + FMath::FloorToInt(v), 77) > 0.35f) ? 1.f : 0.f;
				break;
			}
			case 1: // bars across
				Mark = (t > 0.15f && t < 0.9f && FMath::Frac(t * 6.f) < 0.32f && Up > -0.5f) ? 1.f : 0.f;
				break;
			case 2: // a stripe along the side
				Mark = (FMath::Abs(Up - 0.05f) < 0.14f && t > 0.12f) ? 1.f : 0.f;
				break;
			case 4: // an eye spot near the tail
				Mark = (FVector2f((t - 0.78f) * 4.f, Up * 1.2f).Size() < 0.25f) ? 1.f : 0.f;
				break;
			case 5: // broad bands
				Mark = (t > 0.1f && FMath::Frac(t * 3.f + 0.2f) < 0.22f) ? 1.f : 0.f;
				break;
			default:
				break;
			}
			C = FMath::Lerp(C, L.Marks, Mark);
			// The eye: dark with a pale ring, on each side behind the snout.
			const float Eye = FVector2f((t - 0.11f) * 8.f, (Up - 0.25f) * 3.f).Size();
			if (FMath::Abs(SideY) > 0.3f && Eye < 0.5f)
			{
				C = Eye < 0.3f ? FLinearColor(0.02f, 0.02f, 0.02f) : FLinearColor(0.85f, 0.8f, 0.6f);
			}
			return C;
		};
		// The tip of the nose, then the rings back to the tail.
		const int32 Tip = M.Add(FVector3f(Nose, 0.f, 0.f), FVector2f(0.f, 0.f), Paint(0.f, 0.3f, 0.f, 0.f));
		TArray<int32> RingStart;
		for (int32 r = 1; r <= Rings; ++r)
		{
			const float t = static_cast<float>(r) / Rings;
			const float X = Nose - t * BodyLen;
			const float H = Len * L.Height * 0.5f * Profile(t);
			const float W = Len * L.Width * 0.5f * Profile(t);
			RingStart.Add(M.Num());
			for (int32 s = 0; s < Round; ++s)
			{
				const float Ang = 2.f * PI * s / Round;
				const float y = FMath::Cos(Ang), z = FMath::Sin(Ang);
				// Flatter belly, rounder back.
				const float Z = z > 0.f ? z * H : z * H * 0.85f;
				M.Add(FVector3f(X, y * W, Z), FVector2f(0.f, t * (BodyLen / Len)), Paint(t, z, y, 0.f));
			}
		}
		for (int32 s = 0; s < Round; ++s)
		{
			const int32 s1 = (s + 1) % Round;
			M.Tri(Tip, RingStart[0] + s, RingStart[0] + s1);
		}
		for (int32 r = 0; r + 1 < RingStart.Num(); ++r)
		{
			for (int32 s = 0; s < Round; ++s)
			{
				const int32 s1 = (s + 1) % Round;
				M.Quad(RingStart[r] + s, RingStart[r + 1] + s, RingStart[r + 1] + s1, RingStart[r] + s1);
			}
		}
		const FVector3f TailRoot(Nose - BodyLen, 0.f, 0.f);
		const int32 Back = M.Add(TailRoot, FVector2f(0.f, BodyLen / Len), Paint(1.f, 0.f, 0.f, 0.f));
		for (int32 s = 0; s < Round; ++s)
		{
			const int32 s1 = (s + 1) % Round;
			M.Tri(Back, RingStart.Last() + s1, RingStart.Last() + s);
		}

		// Fins are thin plates, drawn on both faces.
		auto Plate = [&M, Len](const TArray<FVector3f>& Outline, const FLinearColor& Colour, float Thick, float SwayFrom, float SwayTo, float X0, float X1)
		{
			// A fan from the first point. Thick: how far apart the two faces are.
			// Paper-thin fins break into streaks under the renderer's frame smoothing when seen edge-on, so give them
			// some body: at least 1.2% of the fish's length apart at the root (the outline's first point), tapering
			// to a third of that at the tips so they don't look like square slabs.
			const float T = FMath::Max(Thick, Len * 0.012f);
			float Reach = 1.f;
			for (const FVector3f& Q : Outline)
			{
				Reach = FMath::Max(Reach, (Q - Outline[0]).Size());
			}
			auto Half = [&](const FVector3f& Q) { return T * (1.f - 0.55f * FMath::Clamp((Q - Outline[0]).Size() / Reach, 0.f, 1.f)); };
			for (int32 Face = 0; Face < 2; ++Face)
			{
				const float Sign = Face == 0 ? -1.f : 1.f;
				const int32 Base = M.Num();
				for (const FVector3f& Q : Outline)
				{
					const float k = FMath::Clamp((Q.X - X0) / (X1 - X0), 0.f, 1.f);
					M.Add(Q + FVector3f(0.f, Sign * Half(Q), 0.f), FVector2f(0.f, FMath::Lerp(SwayFrom, SwayTo, k)), Colour);
				}
				for (int32 k = 1; k + 1 < Outline.Num(); ++k)
				{
					if (Face == 0)
					{
						M.Tri(Base, Base + k, Base + k + 1);
					}
					else
					{
						M.Tri(Base, Base + k + 1, Base + k);
					}
				}
			}
			// Close the rim between the two faces. Without it, a fin seen edge-on is two paper-thin sheets with
			// a gap between, which the renderer breaks into streaks. The material is two-sided, so one winding
			// does. The rim has its own vertices so it doesn't soften the shading of the faces.
			const int32 N = Outline.Num();
			for (int32 k = 0; k < N; ++k)
			{
				const FVector3f& Q0 = Outline[k];
				const FVector3f& Q1 = Outline[(k + 1) % N];
				const float k0 = FMath::Clamp((Q0.X - X0) / (X1 - X0), 0.f, 1.f), k1 = FMath::Clamp((Q1.X - X0) / (X1 - X0), 0.f, 1.f);
				const FVector2f U0(0.f, FMath::Lerp(SwayFrom, SwayTo, k0)), U1(0.f, FMath::Lerp(SwayFrom, SwayTo, k1));
				const int32 A = M.Add(Q0 + FVector3f(0.f, -Half(Q0), 0.f), U0, Colour);
				const int32 B = M.Add(Q1 + FVector3f(0.f, -Half(Q1), 0.f), U1, Colour);
				const int32 C = M.Add(Q1 + FVector3f(0.f, Half(Q1), 0.f), U1, Colour);
				const int32 D = M.Add(Q0 + FVector3f(0.f, Half(Q0), 0.f), U0, Colour);
				M.Quad(A, B, C, D);
			}
		};
		const float TailLen = Len * L.Tail;
		const float TailEnd = TailRoot.X - TailLen * 0.9f;
		const float TailSway0 = BodyLen / Len;
		TArray<FVector3f> Tail;
		Tail.Add(TailRoot + FVector3f(Len * 0.03f, 0.f, 0.f));
		if (L.bCrescentTail)
		{
			Tail.Append({ TailRoot + FVector3f(-TailLen * 0.25f, 0.f, TailLen * 0.35f), FVector3f(TailEnd, 0.f, TailLen * 0.62f), FVector3f(TailRoot.X - TailLen * 0.38f, 0.f, 0.f),
				FVector3f(TailEnd + TailLen * 0.1f, 0.f, -TailLen * 0.5f), TailRoot + FVector3f(-TailLen * 0.25f, 0.f, -TailLen * 0.3f) });
		}
		else
		{
			Tail.Append({ TailRoot + FVector3f(-TailLen * 0.1f, 0.f, TailLen * 0.2f), FVector3f(TailEnd, 0.f, TailLen * 0.48f), FVector3f(TailRoot.X - TailLen * 0.68f, 0.f, 0.f),
				FVector3f(TailEnd, 0.f, -TailLen * 0.48f), TailRoot + FVector3f(-TailLen * 0.1f, 0.f, -TailLen * 0.2f) });
		}
		Plate(Tail, L.FinColour, 0.4f, TailSway0, 1.f, TailRoot.X, TailEnd);

		// The fin along the back.
		const float F0 = Nose - BodyLen * L.FinStart, F1 = Nose - BodyLen * (L.FinStart + L.FinLength);
		const float Top0 = Len * L.Height * 0.5f * Profile(L.FinStart) * 0.9f;
		const float Top1 = Len * L.Height * 0.5f * Profile(L.FinStart + L.FinLength) * 0.9f;
		TArray<FVector3f> Dorsal = { FVector3f(F0, 0.f, Top0), FVector3f(F0 - (F0 - F1) * 0.25f, 0.f, Top0 + Len * L.Fin), FVector3f(F1, 0.f, Top1 + Len * L.Fin * 0.35f), FVector3f(F1, 0.f, Top1) };
		Plate(Dorsal, L.FinColour, 0.3f, L.FinStart * BodyLen / Len, (L.FinStart + L.FinLength) * BodyLen / Len, F0, F1);
		// A fin underneath, smaller, towards the tail.
		const float A0 = Nose - BodyLen * 0.62f, A1 = Nose - BodyLen * 0.85f;
		const float Bot0 = -Len * L.Height * 0.5f * Profile(0.62f) * 0.8f, Bot1 = -Len * L.Height * 0.5f * Profile(0.85f) * 0.8f;
		TArray<FVector3f> Anal = { FVector3f(A0, 0.f, Bot0), FVector3f(A1, 0.f, Bot1), FVector3f(A1, 0.f, Bot1 - Len * L.Fin * 0.5f), FVector3f(A0 - (A0 - A1) * 0.3f, 0.f, Bot0 - Len * L.Fin * 0.6f) };
		Plate(Anal, L.FinColour, 0.3f, 0.62f, 0.85f, A0, A1);
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Ray(float Span, const FLinearColor& Back, const FLinearColor& Marks)
	{
		FSeaMesh M;
		const int32 Rows = 16, Cols = 20;
		const float Front = Span * 0.42f, Rear = -Span * 0.38f;
		// UV.x = 1 tells the material this is a ray: its wings flap, rather than its tail sweeping.
		for (int32 Face = 0; Face < 2; ++Face)
		{
			const int32 Base = M.Num();
			for (int32 r = 0; r <= Rows; ++r)
			{
				const float t = static_cast<float>(r) / Rows;
				const float X = FMath::Lerp(Front, Rear, t);
				// A diamond: widest a third of the way back.
				const float Half = Span * 0.5f * (t < 0.33f ? FMath::Sin(t / 0.33f * HALF_PI) : FMath::Cos((t - 0.33f) / 0.67f * HALF_PI)) + 1.f;
				for (int32 c = 0; c <= Cols; ++c)
				{
					const float u = static_cast<float>(c) / Cols * 2.f - 1.f;
					const float Y = u * Half;
					const float Thick = Span * 0.05f * (1.f - u * u) * (1.f - 0.6f * t);
					const float Z = Face == 0 ? Thick : -Thick * 0.4f;
					const float Spot = (Face == 0 && Rand(r * 41 + c, 9) > 0.86f) ? 1.f : 0.f;
					const FLinearColor Colour = Face == 0 ? FMath::Lerp(Back, Marks, Spot) : FLinearColor(0.85f, 0.85f, 0.82f);
					M.Add(FVector3f(X, Y, Z), FVector2f(1.f, FMath::Abs(u)), Colour);
				}
			}
			for (int32 r = 0; r < Rows; ++r)
			{
				for (int32 c = 0; c < Cols; ++c)
				{
					const int32 a0 = Base + r * (Cols + 1) + c, a1 = a0 + Cols + 1;
					if (Face == 0)
					{
						M.Quad(a0, a0 + 1, a1 + 1, a1);
					}
					else
					{
						M.Quad(a0, a1, a1 + 1, a0 + 1);
					}
				}
			}
		}
		// The whip of a tail.
		Tube(M, FVector3f(Rear + 2.f, 0.f, 0.f), FVector3f(Rear - Span * 0.9f, 0.f, 0.f), Span * 0.03f, 0.3f, 5, Back, Back, 1.f, 0.f, 0.f);
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Wreck(float Length, int32 Seed)
	{
		FSeaMesh M;
		const float L = Length, B = L * 0.28f, D = L * 0.15f;
		const int32 NL = FMath::Max(20, FMath::CeilToInt(L / 40.f)), NS = 16;
		const float BreakX = L * 0.18f;
		// The bow has broken away, slewed round and settled lower.
		const FTransform3f BowMove(FRotator3f(-4.f, 16.f, 9.f), FVector3f(L * 0.04f, B * 0.35f, -D * 0.12f));
		auto Width = [L](float X)
		{
			const float h = X / (L * 0.5f);
			return X > 0.f ? FMath::Pow(FMath::Max(1.f - FMath::Pow(h, 2.2f), 0.f), 0.5f) : 1.f - 0.12f * h * h;
		};
		auto HullPoint = [&](float X, float Phi)
		{
			const float s = FMath::Sin(Phi);
			const FVector3f Pt(X, -B * 0.5f * Width(X) * FMath::Cos(Phi), D * (1.f - FMath::Pow(FMath::Max(s, 0.f), 0.4f)));
			return X > BreakX ? BowMove.TransformPosition(Pt) : Pt;
		};
		auto InBreach = [&](float X, float Y, float Z)
		{
			// A hole in the starboard side big enough to swim in, and the gap at the break.
			return (Y > 0.f && X > -L * 0.12f && X < L * 0.06f && Z > D * 0.2f && Z < D * 0.92f);
		};
		const int32 HullBase = M.Num();
		for (int32 i = 0; i <= NL; ++i)
		{
			const float X = -L * 0.5f + L * i / NL;
			for (int32 j = 0; j <= NS; ++j)
			{
				const float Phi = PI * j / NS;
				const FVector3f Pt = HullPoint(X, Phi);
				M.Add(Pt, FVector2f(Rand(i * 31 + j, Seed), FMath::Clamp(Pt.Z / D, 0.f, 1.f)));
			}
		}
		for (int32 i = 0; i < NL; ++i)
		{
			const float X = -L * 0.5f + L * (i + 0.5f) / NL;
			for (int32 j = 0; j < NS; ++j)
			{
				const float Phi = PI * (j + 0.5f) / NS;
				const float Y = -B * 0.5f * FMath::Cos(Phi);
				const float Z = D * (1.f - FMath::Pow(FMath::Sin(Phi), 0.4f));
				// The ragged edge at the break, and a few planks sprung elsewhere.
				const bool bBreak = FMath::Abs(X - BreakX) < L / NL * (1.2f + 2.5f * Rand(j, Seed + 3));
				const bool bSprung = Z > D * 0.45f && Rand(i * 97 + j, Seed + 5) > 0.93f;
				if (bBreak || bSprung || InBreach(X, Y, Z))
				{
					continue;
				}
				const int32 a = HullBase + i * (NS + 1) + j, b = a + NS + 1;
				M.Quad(a, a + 1, b + 1, b);
			}
		}
		// Frames showing through the hole and either side of the break.
		for (float X = -L * 0.5f + 60.f; X < L * 0.5f - 60.f; X += 70.f)
		{
			const bool bShow = (X > -L * 0.14f && X < L * 0.08f) || FMath::Abs(X - BreakX) < 120.f;
			if (!bShow)
			{
				continue;
			}
			const int32 Base = M.Num();
			for (int32 j = 0; j <= NS; ++j)
			{
				const float Phi = PI * j / NS;
				const FVector3f Outer = HullPoint(X, Phi);
				const FVector3f Inward = (FVector3f(Outer.X, 0.f, D * 0.6f) - Outer).GetSafeNormal() * 9.f;
				M.Add(Outer + Inward + FVector3f(-4.f, 0.f, 0.f), FVector2f(0.3f, Outer.Z / D));
				M.Add(Outer + Inward + FVector3f(4.f, 0.f, 0.f), FVector2f(0.3f, Outer.Z / D));
			}
			for (int32 j = 0; j < NS; ++j)
			{
				M.Quad(Base + j * 2, Base + j * 2 + 1, Base + j * 2 + 3, Base + j * 2 + 2);
			}
		}
		// Deck on the bow, and the beams where the deck aft has rotted away.
		{
			const int32 Cols = 8;
			const int32 Base = M.Num();
			const int32 Steps = 12;
			for (int32 i = 0; i <= Steps; ++i)
			{
				const float X = FMath::Lerp(BreakX + 40.f, L * 0.48f, static_cast<float>(i) / Steps);
				for (int32 c = 0; c <= Cols; ++c)
				{
					const float Y = (static_cast<float>(c) / Cols - 0.5f) * B * Width(X) * 0.96f;
					M.Add(BowMove.TransformPosition(FVector3f(X, Y, D)), FVector2f(0.6f, 1.f));
				}
			}
			for (int32 i = 0; i < Steps; ++i)
			{
				for (int32 c = 0; c < Cols; ++c)
				{
					if (Rand(i * 13 + c, Seed + 8) > 0.86f)
					{
						continue;
					}
					const int32 a = Base + i * (Cols + 1) + c, b = a + Cols + 1;
					M.Quad(a, b, b + 1, a + 1);
				}
			}
		}
		for (float X = -L * 0.45f; X < BreakX - 50.f; X += 140.f)
		{
			if (Rand(FMath::FloorToInt(X), Seed + 11) > 0.7f)
			{
				continue;
			}
			const float Hw = B * 0.5f * Width(X) * 0.95f;
			Tube(M, FVector3f(X, -Hw, D - 6.f), FVector3f(X, Hw, D - 6.f), 7.f, 7.f, 4, FLinearColor::White, FLinearColor::White, 0.5f, 1.f, 1.f);
		}
		// The wheelhouse, still standing on the stern, its door and windows open.
		{
			const float X0 = -L * 0.42f, X1 = -L * 0.26f, Hw = B * 0.32f, Z0 = D - 10.f, Z1 = D + L * 0.11f;
			auto Wall = [&M](const FVector3f& A, const FVector3f& Bv, float Z0w, float Z1w, bool bDoor)
			{
				const int32 Cols = 6, RowsW = 5;
				const int32 Base = M.Num();
				for (int32 r = 0; r <= RowsW; ++r)
				{
					for (int32 c = 0; c <= Cols; ++c)
					{
						const FVector3f Pt = FMath::Lerp(A, Bv, static_cast<float>(c) / Cols) + FVector3f(0.f, 0.f, FMath::Lerp(Z0w, Z1w, static_cast<float>(r) / RowsW));
						M.Add(Pt, FVector2f(0.7f, 1.f));
					}
				}
				for (int32 r = 0; r < RowsW; ++r)
				{
					for (int32 c = 0; c < Cols; ++c)
					{
						const bool bWindow = r == RowsW - 2 && (c == 1 || c == 4);
						const bool bDoorway = bDoor && (c == 2 || c == 3) && r < RowsW - 1;
						if (bWindow || bDoorway)
						{
							continue;
						}
						const int32 a = Base + r * (Cols + 1) + c, b = a + Cols + 1;
						M.Quad(a, a + 1, b + 1, b);
					}
				}
			};
			Wall(FVector3f(X0, -Hw, 0.f), FVector3f(X1, -Hw, 0.f), Z0, Z1, false);
			Wall(FVector3f(X1, Hw, 0.f), FVector3f(X0, Hw, 0.f), Z0, Z1, false);
			Wall(FVector3f(X1, -Hw, 0.f), FVector3f(X1, Hw, 0.f), Z0, Z1, true);
			Wall(FVector3f(X0, Hw, 0.f), FVector3f(X0, -Hw, 0.f), Z0, Z1, false);
		}
		// The mast, fallen across the side and into the sand.
		Tube(M, FVector3f(L * 0.05f, B * 0.2f, D), FVector3f(L * 0.05f + L * 0.1f, B * 0.5f + L * 0.45f, -D * 0.6f), 13.f, 8.f, 8, FLinearColor::White, FLinearColor::White, 0.5f, 1.f, 0.f);
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Coral(ECoral Kind, float Size, const FLinearColor& Colour, int32 Seed)
	{
		FSeaMesh M;
		// 0.3.3: the tips are a brighter, still saturated version of the colour (they were lifted towards white, which
		// read as pastel), and the bases and undersides are deeper (Deep), so each piece has shape and depth.
		const FLinearColor Tip = FLinearColor(FMath::Min(Colour.R * 1.45f + 0.03f, 1.f), FMath::Min(Colour.G * 1.45f + 0.03f, 1.f), FMath::Min(Colour.B * 1.45f + 0.03f, 1.f));
		const FLinearColor Deep = Shade(Colour, 0.42f);
		// From the base (0) through the colour (0.5) to the tip (1).
		auto Grade = [&Colour, &Tip, &Deep](float t)
		{
			return t < 0.5f ? FMath::Lerp(Deep, Colour, t * 2.f) : FMath::Lerp(Colour, Tip, t * 2.f - 1.f);
		};
		switch (Kind)
		{
		case ECoral::Branch:
		{
			// Antler coral: each branch splits in two or three, a little thinner each time.
			// 0.3.4: the branches are bowed (each bends out and then up again, as growing coral turns to the light), the
			// forks are Y-shaped with the two arms splayed in the branch's own plane, the trunk splits low into several
			// stems so the colony is a rounded bush rather than one tree, and each tip ends in a rounded bright bud.
			struct FBranch { FVector3f From; FVector3f Dir; float Len; float R; int32 Depth; };
			TArray<FBranch> Todo;
			const int32 Stems = 3 + FMath::FloorToInt(Rand(1, Seed) * 3.f);
			for (int32 k = 0; k < Stems; ++k)
			{
				const float Yaw = 2.f * PI * (k + 0.5f * Rand(k + 3, Seed)) / Stems;
				const FVector3f Out(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f);
				Todo.Add({ Out * Size * 0.04f, (FVector3f::UpVector + Out * (0.45f + 0.35f * Rand(k + 5, Seed))).GetSafeNormal(), Size * 0.2f, Size * 0.045f, 0 });
			}
			int32 Count = 0;
			while (Todo.Num() && Count < 180)
			{
				const FBranch Br = Todo.Pop(EAllowShrinking::No);
				const FVector3f To = Br.From + Br.Dir * Br.Len;
				// Bowed outward from the colony's middle, then turning up.
				const FVector3f Outward = FVector3f(Br.Dir.X, Br.Dir.Y, 0.f).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
				const FVector3f Ctrl = (Br.From + To) * 0.5f + Outward * Br.Len * 0.12f - FVector3f::UpVector * Br.Len * 0.05f;
				const float t0 = Br.Depth / 4.f, t1 = (Br.Depth + 1) / 4.f;
				const bool bEnd = Br.Depth >= 3;
				Limb(M, Br.From, Ctrl, To, Br.R, Br.R * 0.74f, 2, 6, Grade(t0 * 0.8f), bEnd ? Tip : Grade(t1 * 0.8f), 0.f, 0.f, 0.f, bEnd);
				++Count;
				if (!bEnd)
				{
					// A Y fork: two arms either side of the branch, splayed by 25 to 45 degrees, sometimes a third up the middle.
					const FVector3f Across = FVector3f::CrossProduct(Br.Dir, FMath::Abs(Br.Dir.Z) < 0.95f ? FVector3f::UpVector : FVector3f::ForwardVector).GetSafeNormal();
					const FVector3f Plane = Turned(Across, Br.Dir, 2.f * PI * Rand(Count * 13, Seed));
					const float Splay = 0.45f + 0.35f * Rand(Count * 17, Seed);
					for (const float S : { 1.f, -1.f })
					{
						const FVector3f Dir = (Br.Dir * FMath::Cos(Splay) + Plane * (S * FMath::Sin(Splay)) + FVector3f(0.f, 0.f, 0.2f)).GetSafeNormal();
						Todo.Add({ To, Dir, Br.Len * (0.8f + 0.15f * Rand(Count * 19 + (S > 0.f ? 1 : 0), Seed)), Br.R * 0.74f, Br.Depth + 1 });
					}
					if (Rand(Count * 23, Seed) > 0.7f)
					{
						Todo.Add({ To, (Br.Dir + FVector3f(0.f, 0.f, 0.3f)).GetSafeNormal(), Br.Len * 0.7f, Br.R * 0.7f, Br.Depth + 1 });
					}
				}
			}
			break;
		}
		case ECoral::Staghorn:
		{
			// 0.3.4: staghorn: long, straight-ish cylinders rising at a slant from a shared base, a few with a side branch
			// part way up, all ending in pale pointed tips (where real staghorn grows, it has no colour yet).
			const FLinearColor Pale = FMath::Lerp(Tip, FLinearColor(1.f, 0.95f, 0.85f), 0.35f);
			const int32 Count = 6 + FMath::FloorToInt(Rand(1, Seed) * 5.f);
			for (int32 k = 0; k < Count; ++k)
			{
				const float Yaw = 2.f * PI * (k + 0.6f * Rand(k + 7, Seed)) / Count;
				const float Lean = 0.35f + 0.55f * Rand(k + 9, Seed);
				const FVector3f Out(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f);
				const FVector3f Dir = (FVector3f::UpVector * FMath::Cos(Lean) + Out * FMath::Sin(Lean)).GetSafeNormal();
				const float Len = Size * (0.55f + 0.45f * Rand(k + 11, Seed));
				const FVector3f From = Out * Size * 0.05f;
				const FVector3f To = From + Dir * Len;
				const float R = Size * (0.028f + 0.01f * Rand(k + 13, Seed));
				Limb(M, From, (From + To) * 0.5f + Out * Len * 0.06f, To, R, R * 0.55f, 3, 6, Deep, Pale, 0.f, 0.f, 0.f, true);
				if (Rand(k + 15, Seed) > 0.45f)
				{
					// A side branch from a third to two thirds of the way up.
					const float At = 0.35f + 0.3f * Rand(k + 17, Seed);
					const FVector3f From2 = From + Dir * Len * At;
					const FVector3f Side = Turned(Out, FVector3f::UpVector, (Rand(k + 19, Seed) > 0.5f ? 1.f : -1.f) * 0.9f);
					const FVector3f Dir2 = (Dir + Side * 0.7f + FVector3f(0.f, 0.f, 0.25f)).GetSafeNormal();
					const float Len2 = Len * (0.35f + 0.2f * Rand(k + 21, Seed));
					Limb(M, From2, From2 + Dir2 * Len2 * 0.5f, From2 + Dir2 * Len2, R * 0.75f, R * 0.45f, 2, 5, Grade(0.4f + 0.3f * At), Pale, 0.f, 0.f, 0.f, true);
				}
			}
			break;
		}
		case ECoral::Plate:
		{
			// 0.3.4: plate coral: two or three thin plates stepping up on a short stem, each most of a circle, gently rippled,
			// turned up at the rim into a bright lip, deeper underneath. Broad plates catch the light down the reef slope.
			const int32 Tiers = 2 + (Rand(2, Seed) > 0.5f ? 1 : 0);
			// The stem reaches the top plate.
			const float StemTop = Size * (0.12f + 0.11f * (Tiers - 1));
			Limb(M, FVector3f::ZeroVector, FVector3f(0.f, 0.f, StemTop * 0.5f), FVector3f(0.f, 0.f, StemTop), Size * 0.06f, Size * 0.045f, 2, 8, Deep, Shade(Colour, 0.7f), 0.f, 0.f, 0.f, false);
			for (int32 Tier = 0; Tier < Tiers; ++Tier)
			{
				const float Reach = Size * (0.55f - 0.12f * Tier) * (0.85f + 0.3f * Rand(Tier + 30, Seed));
				const float H = Size * (0.12f + 0.11f * Tier);
				const float Start = 2.f * PI * Rand(Tier + 32, Seed);
				const float Span = 2.f * PI * (0.6f + 0.3f * Rand(Tier + 34, Seed));
				const FVector2f Off(Size * 0.08f * (Rand(Tier + 36, Seed) - 0.5f), Size * 0.08f * (Rand(Tier + 38, Seed) - 0.5f));
				const int32 Rings = 6, Round = 28;
				const float Thick = FMath::Max(Size * 0.012f, 0.6f);
				for (int32 Face = 0; Face < 2; ++Face)
				{
					const int32 Base = M.Num();
					for (int32 r = 0; r <= Rings; ++r)
					{
						const float u = static_cast<float>(r) / Rings;
						for (int32 s = 0; s <= Round; ++s)
						{
							const float a = Start + Span * s / Round;
							const float Ripple = 1.f + 0.1f * Fbm(FVector3f(FMath::Cos(a) * 2.f, FMath::Sin(a) * 2.f, Tier * 3.f), 2, Seed);
							const float Rad = Reach * (0.12f + 0.88f * u) * Ripple;
							// Flat across, then curling up at the rim (the lip), with a slow wave round the edge.
							const float Lip = FMath::Square(FMath::Max(u - 0.72f, 0.f) / 0.28f) * Size * 0.09f;
							const float Wave = Size * 0.025f * u * FMath::Sin(a * 3.f + Tier);
							const float Z = H + Lip + Wave - Size * 0.03f * u + (Face == 0 ? Thick : -Thick);
							const FLinearColor Col = Face == 0 ? (u > 0.8f ? FMath::Lerp(Grade(0.75f), Tip, (u - 0.8f) / 0.2f) : Grade(0.35f + 0.5f * u)) : Shade(Colour, 0.4f);
							M.Add(FVector3f(Off.X + FMath::Cos(a) * Rad, Off.Y + FMath::Sin(a) * Rad, Z), FVector2f::ZeroVector, Col);
						}
					}
					for (int32 r = 0; r < Rings; ++r)
					{
						for (int32 s = 0; s < Round; ++s)
						{
							const int32 a0 = Base + r * (Round + 1) + s, a1 = a0 + 1;
							const int32 b0 = a0 + Round + 1, b1 = b0 + 1;
							if (Face == 0)
							{
								M.Quad(a0, b0, b1, a1);
							}
							else
							{
								M.Quad(a0, a1, b1, b0);
							}
						}
					}
				}
			}
			break;
		}
		case ECoral::Finger:
		{
			// 0.3.4: soft finger coral (it sways): a short fleshy trunk opening into a crown of plump, round-tipped fingers,
			// paler towards the tips where the polyps are.
			const FVector3f Top(0.f, 0.f, Size * 0.25f);
			Limb(M, FVector3f::ZeroVector, FVector3f(0.f, 0.f, Size * 0.12f), Top, Size * 0.13f, Size * 0.1f, 2, 8, Deep, Colour, Rand(3, Seed), 0.f, 0.15f, false);
			const int32 Fingers = 7 + FMath::FloorToInt(Rand(4, Seed) * 7.f);
			for (int32 k = 0; k < Fingers; ++k)
			{
				const float Yaw = 2.f * PI * (k + 0.7f * Rand(k + 40, Seed)) / Fingers;
				const float Lean = 0.25f + 0.75f * Rand(k + 42, Seed);
				const FVector3f Out(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f);
				const FVector3f From = Top + Out * Size * 0.06f * Rand(k + 44, Seed);
				const FVector3f Dir = (FVector3f::UpVector * FMath::Cos(Lean) + Out * FMath::Sin(Lean)).GetSafeNormal();
				const float Len = Size * (0.3f + 0.25f * Rand(k + 46, Seed));
				const FVector3f To = From + Dir * Len + FVector3f(0.f, 0.f, Len * 0.15f);
				const float R = Size * (0.045f + 0.02f * Rand(k + 48, Seed));
				Limb(M, From, From + Dir * Len * 0.55f, To, R, R * 0.85f, 3, 7, Colour, Tip, Rand(k + 50, Seed), 0.15f, 1.f, true);
			}
			break;
		}
		case ECoral::Whip:
		{
			// 0.3.4: sea whips (they sway): a few long, thin, gently curving rods from one holdfast, some forking once,
			// bright to the tip.
			const int32 Count = 3 + FMath::FloorToInt(Rand(5, Seed) * 5.f);
			for (int32 k = 0; k < Count; ++k)
			{
				const float Yaw = 2.f * PI * (k + Rand(k + 60, Seed)) / Count;
				const float Lean = 0.1f + 0.4f * Rand(k + 62, Seed);
				const FVector3f Out(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f);
				const FVector3f Dir = (FVector3f::UpVector * FMath::Cos(Lean) + Out * FMath::Sin(Lean)).GetSafeNormal();
				const float Len = Size * (0.8f + 0.6f * Rand(k + 64, Seed));
				const FVector3f To = Dir * Len;
				const FVector3f Ctrl = Dir * Len * 0.5f + Out * Len * (0.1f + 0.15f * Rand(k + 66, Seed));
				const float R = FMath::Max(Size * 0.014f, 0.5f);
				const float Phase = Rand(k + 68, Seed);
				Limb(M, FVector3f::ZeroVector, Ctrl, To, R, R * 0.5f, 5, 5, Deep, Tip, Phase, 0.f, 1.f, true);
				if (Rand(k + 70, Seed) > 0.55f)
				{
					// A fork about halfway up (on the curve), leaning the other way.
					const float u = 0.5f, v = 0.5f;
					const FVector3f Mid = Ctrl * (2.f * u * v) + To * (u * u);
					const FVector3f Dir2 = (FVector3f::UpVector - Out * 0.4f).GetSafeNormal();
					Limb(M, Mid, Mid + Dir2 * Len * 0.25f, Mid + Dir2 * Len * 0.45f, R * 0.8f, R * 0.45f, 3, 5, Grade(0.55f), Tip, Phase, 0.5f, 1.f, true);
				}
			}
			break;
		}
		case ECoral::Table:
		{
			Tube(M, FVector3f::ZeroVector, FVector3f(0.f, 0.f, Size * 0.28f), Size * 0.07f, Size * 0.05f, 8, Deep, Shade(Colour, 0.7f));
			const int32 Rings = 10, Round = 36;
			for (int32 Face = 0; Face < 2; ++Face)
			{
				const int32 Base = M.Num();
				for (int32 r = 0; r <= Rings; ++r)
				{
					for (int32 s = 0; s < Round; ++s)
					{
						const float a = 2.f * PI * s / Round;
						const float Rad = Size * 0.5f * r / Rings * (1.f + 0.12f * Fbm(FVector3f(FMath::Cos(a), FMath::Sin(a), 0.f) * 2.f, 3, Seed));
						const float Z = Size * 0.28f + Size * 0.06f * (r / static_cast<float>(Rings)) * (r / static_cast<float>(Rings)) + (Face == 0 ? 3.f : -3.f);
						M.Add(FVector3f(FMath::Cos(a) * Rad, FMath::Sin(a) * Rad, Z), FVector2f::ZeroVector, Face == 0 ? Grade(0.3f + 0.7f * r / Rings) : Shade(Colour, 0.35f));
					}
				}
				for (int32 r = 0; r < Rings; ++r)
				{
					for (int32 s = 0; s < Round; ++s)
					{
						const int32 a0 = Base + r * Round + s, a1 = Base + r * Round + (s + 1) % Round;
						const int32 b0 = a0 + Round, b1 = a1 + Round;
						if (Face == 0)
						{
							M.Quad(a0, b0, b1, a1);
						}
						else
						{
							M.Quad(a0, a1, b1, b0);
						}
					}
				}
			}
			break;
		}
		case ECoral::Brain:
		{
			// 0.3.1: smaller brains are cut less finely (1,280 triangles rather than 5,120).
			// 0.3.4: the grooves are cut into the shape, not only painted: winding ridges stand out from the dome and the
			// valleys between them sink in (about 3% of its size), so the light catches them. Cut finer from 70 cm across
			// so the grooves can show. The valleys are deep colour, the ridge crests bright.
			const FVector3f Radii(Size * 0.5f, Size * 0.5f, Size * 0.36f);
			M = Rock(Radii, Seed, 0.06f, Size >= 70.f ? 4 : 3);
			for (int32 v = 0; v < M.Num(); ++v)
			{
				// Winding grooves, a little bent by a slower noise so they meander.
				const FVector3f Q = M.P[v] / (Size * 0.11f) + FVector3f(Fbm(M.P[v] / (Size * 0.3f), 2, Seed + 3)) * 0.6f;
				const float g = Ridged(Q, 2, Seed);
				const FVector3f Out = (M.P[v] / Radii).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
				M.P[v] += Out * (Size * 0.03f * (FMath::SmoothStep(0.35f, 0.8f, g) - 0.5f));
				M.C[v] = FMath::Lerp(Shade(Deep, 0.8f), Tip, FMath::SmoothStep(0.45f, 0.85f, g));
			}
			break;
		}
		case ECoral::Fan:
		{
			// A sea fan: a flat net of branches across the current. Both faces are drawn by the material.
			// 0.3.3: from a distance the bare net of thin twigs read as a pale see-through triangle (the build PC's
			// "pale triangles at the foot of the far reef"). Now a fine web fills the fan behind its twigs, a deeper shade
			// of its colour, so it reads as a solid lace fan; the twigs are a little thicker and sit just in front of and
			// behind the web (so the two never flicker against each other), deeper at the trunk and bright at the edge.
			struct FTwig { FVector2f From; FVector2f Dir; float Len; float W; int32 Depth; };
			TArray<FTwig> Todo = { { FVector2f(0.f, 0.f), FVector2f(0.f, 1.f), Size * 0.3f, Size * 0.032f, 0 } };
			TArray<FVector2f> Tips;
			const float Gap = FMath::Max(Size * 0.006f, 0.4f);
			int32 Count = 0;
			while (Todo.Num() && Count < 300)
			{
				const FTwig Tw = Todo.Pop(EAllowShrinking::No);
				const FVector2f To = Tw.From + Tw.Dir * Tw.Len;
				const FVector2f Side(-Tw.Dir.Y * Tw.W, Tw.Dir.X * Tw.W);
				const float Sway0 = Tw.From.Y / Size, Sway1 = To.Y / Size;
				const FLinearColor C0 = Grade(0.2f + 0.8f * Tw.Depth / 7.f), C1 = Grade(0.2f + 0.8f * (Tw.Depth + 1) / 7.f);
				for (const float X : { Gap, -Gap })
				{
					const int32 a = M.Add(FVector3f(X, Tw.From.X - Side.X, Tw.From.Y - Side.Y), FVector2f(0.f, Sway0 * 0.3f), C0);
					const int32 b = M.Add(FVector3f(X, Tw.From.X + Side.X, Tw.From.Y + Side.Y), FVector2f(0.f, Sway0 * 0.3f), C0);
					const int32 c = M.Add(FVector3f(X, To.X + Side.X * 0.7f, To.Y + Side.Y * 0.7f), FVector2f(0.f, Sway1 * 0.3f), C1);
					const int32 d = M.Add(FVector3f(X, To.X - Side.X * 0.7f, To.Y - Side.Y * 0.7f), FVector2f(0.f, Sway1 * 0.3f), C1);
					M.Quad(a, b, c, d);
				}
				++Count;
				if (Tw.Depth < 6)
				{
					for (int32 k = 0; k < 2; ++k)
					{
						const float Turn = (k == 0 ? -1.f : 1.f) * (0.3f + 0.3f * Rand(Count * 5 + k, Seed));
						const FVector2f Dir(Tw.Dir.X * FMath::Cos(Turn) - Tw.Dir.Y * FMath::Sin(Turn), Tw.Dir.X * FMath::Sin(Turn) + Tw.Dir.Y * FMath::Cos(Turn));
						Todo.Add({ To, Dir.GetSafeNormal(), Tw.Len * 0.8f, Tw.W * 0.75f, Tw.Depth + 1 });
					}
				}
				else
				{
					Tips.Add(To);
				}
			}
			// The web: a fan of triangles from the top of the trunk out to the twigs' tips, in order round it (the angle
			// is measured from straight up, so the order only wraps round below the trunk, where no tip grows).
			const FVector2f Hub(0.f, Size * 0.3f);
			Tips.Sort([&Hub](const FVector2f& A, const FVector2f& B)
			{
				return FMath::Atan2(A.X - Hub.X, A.Y - Hub.Y) < FMath::Atan2(B.X - Hub.X, B.Y - Hub.Y);
			});
			if (Tips.Num() >= 2)
			{
				// 0.3.4: solid lace. The web is cut into three bands out from the hub, each its own shade (deep, a brighter
				// lace band, then the colour), so the fan reads as patterned and opaque.
				const FLinearColor WebIn = Shade(Deep, 0.9f), WebOut = Shade(Colour, 0.75f);
				const float Ring[] = { 0.f, 0.45f, 0.72f, 0.93f };
				const FLinearColor RingCol[] = { WebIn, Shade(Colour, 0.55f), Shade(Tip, 0.85f), WebOut };
				TArray<int32> Prev;
				for (int32 t = 0; t < Tips.Num(); ++t)
				{
					TArray<int32> Here;
					for (int32 r = 0; r < 4; ++r)
					{
						const FVector2f E = Hub + (Tips[t] - Hub) * Ring[r];
						Here.Add(M.Add(FVector3f(0.f, E.X, E.Y), FVector2f(0.f, E.Y / Size * 0.3f), RingCol[r]));
					}
					if (Prev.Num() == 4)
					{
						M.Tri(Prev[0], Prev[1], Here[1]);
						for (int32 r = 1; r < 3; ++r)
						{
							M.Quad(Prev[r], Prev[r + 1], Here[r + 1], Here[r]);
						}
					}
					Prev = MoveTemp(Here);
				}
			}
			break;
		}
		case ECoral::Anemone:
		{
			M = Rock(FVector3f(Size * 0.22f, Size * 0.22f, Size * 0.12f), Seed, 0.05f, 2);
			for (FLinearColor& Col : M.C)
			{
				Col = Deep;
			}
			const int32 Arms = 48;
			for (int32 k = 0; k < Arms; ++k)
			{
				const float a = 2.f * PI * k / Arms + Rand(k, Seed);
				const float Rad = Size * 0.18f * FMath::Sqrt(Rand(k + 100, Seed));
				const FVector3f Base(FMath::Cos(a) * Rad, FMath::Sin(a) * Rad, Size * 0.1f);
				const FVector3f Dir = (FVector3f(FMath::Cos(a), FMath::Sin(a), 0.f) * 0.6f + FVector3f(0.f, 0.f, 1.f)).GetSafeNormal();
				Tube(M, Base, Base + Dir * Size * (0.3f + 0.15f * Rand(k + 200, Seed)), Size * 0.018f, Size * 0.006f, 4, Colour, Tip, Rand(k, Seed + 1), 0.1f, 1.f);
			}
			break;
		}
		case ECoral::Tube:
		{
			const int32 Count = 3 + FMath::FloorToInt(Rand(1, Seed) * 4.f);
			for (int32 k = 0; k < Count; ++k)
			{
				const float a = 2.f * PI * k / Count;
				const FVector3f Base(FMath::Cos(a) * Size * 0.12f, FMath::Sin(a) * Size * 0.12f, 0.f);
				const float H = Size * (0.4f + 0.6f * Rand(k + 10, Seed));
				const FVector3f Lean(FMath::Cos(a) * H * 0.15f, FMath::Sin(a) * H * 0.15f, H);
				Tube(M, Base, Base + Lean, Size * 0.07f, Size * 0.09f, 10, Deep, Tip, Rand(k, Seed), 0.f, 0.15f);
				// 0.3.4: a rolled rim and a dark throat, so each reads as a hollow tube sponge rather than an open pipe.
				const FVector3f Up = Lean.GetSafeNormal();
				const FVector3f Mouth = Base + Lean;
				Tube(M, Mouth, Mouth + Up * Size * 0.015f, Size * 0.09f, Size * 0.075f, 10, Tip, Tip, Rand(k, Seed), 0.15f, 0.15f);
				Tube(M, Mouth + Up * Size * 0.015f, Mouth - Up * H * 0.35f, Size * 0.075f, Size * 0.06f, 10, Shade(Deep, 0.5f), Shade(Deep, 0.25f), Rand(k, Seed), 0.15f, 0.1f);
			}
			break;
		}
		case ECoral::Sponge:
		{
			M = Rock(FVector3f(Size * 0.45f, Size * 0.4f, Size * 0.5f), Seed, 0.18f, 3);
			for (int32 v = 0; v < M.Num(); ++v)
			{
				// 0.3.4: a barrel sponge: the top is pressed down into a deep crater (the dark opening), with a rim round it.
				const float Up = M.P[v].Z / (Size * 0.5f);
				const float Crater = FMath::SmoothStep(0.55f, 0.95f, Up);
				M.P[v].Z -= Crater * Size * 0.55f;
				M.P[v].X *= 1.f + 0.12f * FMath::SmoothStep(0.3f, 0.6f, Up) * (1.f - Crater);
				M.P[v].Y *= 1.f + 0.12f * FMath::SmoothStep(0.3f, 0.6f, Up) * (1.f - Crater);
				M.P[v].Z += Size * 0.25f;
				// Deeper low down, the colour higher up, the tip colour in the pores' rims, dark inside the opening.
				M.C[v] = FMath::Lerp(Grade(FMath::Clamp(M.P[v].Z / (Size * 0.9f), 0.f, 0.5f)), Tip, 0.3f * (1.f + Fbm(M.P[v] / (Size * 0.1f), 2, Seed)));
				M.C[v] = FMath::Lerp(M.C[v], Shade(Deep, 0.3f), FMath::SmoothStep(0.75f, 0.95f, Up));
				M.UV[v] = FVector2f(0.f, 0.f);
			}
			break;
		}
		case ECoral::Grass:
		{
			// 0.3.4: a tuft of sea grass for the open sand: thin bent blades, each a narrow ribbon of a few quads, so a
			// patch costs a few dozen triangles. Swaying from nothing at the root to most at the tip.
			const int32 Blades = 9 + FMath::FloorToInt(Rand(1, Seed) * 6.f);
			for (int32 k = 0; k < Blades; ++k)
			{
				const float a = 2.f * PI * Rand(k + 10, Seed);
				const FVector3f Out(FMath::Cos(a), FMath::Sin(a), 0.f);
				const FVector3f Root = Out * Size * 0.12f * FMath::Sqrt(Rand(k + 20, Seed));
				const float H = Size * (0.55f + 0.45f * Rand(k + 30, Seed));
				const float Lean = 0.15f + 0.45f * Rand(k + 40, Seed);
				const FVector3f Across = Turned(FVector3f(-Out.Y, Out.X, 0.f), FVector3f::UpVector, 0.6f * (Rand(k + 50, Seed) - 0.5f));
				const float W0 = Size * (0.025f + 0.015f * Rand(k + 60, Seed));
				const int32 Steps = 3;
				const int32 First = M.Num();
				for (int32 i = 0; i <= Steps; ++i)
				{
					const float t = static_cast<float>(i) / Steps;
					// Up first, then bending out more towards the tip.
					const FVector3f C = Root + FVector3f::UpVector * (H * t) + Out * (H * Lean * t * t);
					const float W = W0 * (1.f - 0.85f * t);
					const FLinearColor Col = Grade(0.25f + 0.75f * t);
					M.Add(C - Across * W, FVector2f(Rand(k, Seed), t), Col);
					M.Add(C + Across * W, FVector2f(Rand(k, Seed), t), Col);
				}
				for (int32 i = 0; i < Steps; ++i)
				{
					M.Quad(First + i * 2, First + i * 2 + 1, First + i * 2 + 3, First + i * 2 + 2);
				}
			}
			break;
		}
		case ECoral::Weed:
		{
			const int32 Count = 4 + FMath::FloorToInt(Rand(2, Seed) * 4.f);
			for (int32 k = 0; k < Count; ++k)
			{
				FSeaMesh Plant = KelpPlant(Size * (0.4f + 0.4f * Rand(k, Seed)), 5, Rand(k + 50, Seed), Seed + k);
				const float a = 2.f * PI * k / Count;
				Plant.Transform(FTransform3f(FRotator3f(0.f, Rand(k + 9, Seed) * 360.f, 0.f), FVector3f(FMath::Cos(a), FMath::Sin(a), 0.f) * Size * 0.2f));
				for (FLinearColor& Col : Plant.C)
				{
					Col = FMath::Lerp(Col, Colour, 0.6f);
				}
				M.Append(Plant);
			}
			break;
		}
		}
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Kina(float Radius, int32 Seed)
	{
		FSeaMesh M = Rock(FVector3f(Radius, Radius, Radius * 0.75f), Seed, 0.05f, 2);
		const FLinearColor Body(0.08f, 0.04f, 0.08f), Spine(0.12f, 0.05f, 0.14f);
		for (FLinearColor& Col : M.C)
		{
			Col = Body;
		}
		FSeaMesh Dirs = IcoSphere(1);
		for (int32 k = 0; k < Dirs.Num(); ++k)
		{
			const FVector3f D = Dirs.P[k];
			if (D.Z < -0.3f)
			{
				continue;
			}
			const FVector3f Root = D * FVector3f(Radius, Radius, Radius * 0.75f);
			Tube(M, Root, Root + D * Radius * (1.6f + 0.6f * Rand(k, Seed)), Radius * 0.07f, 0.1f, 3, Spine, Spine);
		}
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Crustacean(float Length, bool bCrab, const FLinearColor& Colour, int32 Seed)
	{
		FSeaMesh M;
		const FLinearColor Dark = Shade(Colour, 0.55f);
		auto Blob = [&M](const FVector3f& At, const FVector3f& Radii, const FLinearColor& Col, int32 S)
		{
			FSeaMesh Part = Rock(Radii, S, 0.03f, 2);
			for (FLinearColor& C : Part.C)
			{
				C = Col;
			}
			Part.Transform(FTransform3f(At));
			M.Append(Part);
		};
		if (bCrab)
		{
			Blob(FVector3f(0.f, 0.f, Length * 0.15f), FVector3f(Length * 0.35f, Length * 0.5f, Length * 0.14f), Colour, Seed);
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				for (int32 k = 0; k < 4; ++k)
				{
					const float X = Length * (0.15f - 0.12f * k);
					const FVector3f Hip(X, Side * Length * 0.4f, Length * 0.12f);
					const FVector3f Knee = Hip + FVector3f(-Length * 0.05f, Side * Length * 0.3f, Length * 0.12f);
					const FVector3f Foot = Knee + FVector3f(-Length * 0.05f, Side * Length * 0.15f, -Length * 0.25f);
					// 0.2.4: the legs sway (more at the foot) so a walking crab's legs move.
					Tube(M, Hip, Knee, Length * 0.035f, Length * 0.03f, 4, Colour, Colour, 0.f, 0.f, 0.5f);
					Tube(M, Knee, Foot, Length * 0.03f, Length * 0.01f, 4, Colour, Dark, 0.f, 0.5f, 1.f);
				}
				// A claw.
				const FVector3f Arm(Length * 0.3f, Side * Length * 0.35f, Length * 0.15f);
				Tube(M, Arm, Arm + FVector3f(Length * 0.2f, Side * Length * 0.1f, 0.f), Length * 0.05f, Length * 0.06f, 5, Colour, Colour);
				Blob(Arm + FVector3f(Length * 0.32f, Side * Length * 0.12f, 0.f), FVector3f(Length * 0.14f, Length * 0.08f, Length * 0.07f), Dark, Seed + Side);
			}
		}
		else
		{
			// A crayfish: a spiny shell in front, a fanned tail behind, and long feelers.
			Blob(FVector3f(Length * 0.12f, 0.f, Length * 0.1f), FVector3f(Length * 0.22f, Length * 0.12f, Length * 0.1f), Colour, Seed);
			for (int32 k = 0; k < 5; ++k)
			{
				Blob(FVector3f(-Length * (0.12f + 0.09f * k), 0.f, Length * 0.08f), FVector3f(Length * 0.06f, Length * (0.1f - 0.01f * k), Length * 0.07f), k % 2 ? Colour : Dark, Seed + k);
			}
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const FVector3f Root(Length * 0.33f, Side * Length * 0.05f, Length * 0.14f);
				const FVector3f Mid = Root + FVector3f(Length * 0.35f, Side * Length * 0.25f, Length * 0.2f);
				Tube(M, Root, Mid, Length * 0.025f, Length * 0.015f, 4, Colour, Colour, Rand(Side + 2, Seed), 0.f, 0.5f);
				Tube(M, Mid, Mid + FVector3f(Length * 0.3f, Side * Length * 0.45f, -Length * 0.05f), Length * 0.015f, 0.2f, 3, Colour, Dark, Rand(Side + 2, Seed), 0.5f, 1.f);
				for (int32 k = 0; k < 4; ++k)
				{
					const FVector3f Hip(Length * (0.2f - 0.07f * k), Side * Length * 0.1f, Length * 0.06f);
					Tube(M, Hip, Hip + FVector3f(0.f, Side * Length * 0.15f, -Length * 0.08f), Length * 0.015f, Length * 0.008f, 3, Dark, Dark);
				}
			}
			// The tail fan.
			const FVector3f Fan(-Length * 0.6f, 0.f, Length * 0.05f);
			Blob(Fan, FVector3f(Length * 0.08f, Length * 0.12f, Length * 0.02f), Dark, Seed + 9);
		}
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Octopus(float Span, const FLinearColor& Colour, int32 Seed)
	{
		FSeaMesh M;
		const FLinearColor Dark = Shade(Colour, 0.6f), Pale = Shade(Colour, 1.35f);
		auto Blob = [&M](const FVector3f& At, const FVector3f& Radii, const FLinearColor& Col, int32 S)
		{
			FSeaMesh Part = Rock(Radii, S, 0.06f, 2);
			for (int32 k = 0; k < Part.C.Num(); ++k)
			{
				// Mottled: a little lighter or darker here and there.
				Part.C[k] = Shade(Col, 0.8f + 0.4f * Rand(k, S));
			}
			Part.Transform(FTransform3f(At));
			M.Append(Part);
		};
		// The mantle (the bag behind the eyes) sits up and back; the arms spread from under the eyes.
		Blob(FVector3f(-Span * 0.12f, 0.f, Span * 0.16f), FVector3f(Span * 0.17f, Span * 0.13f, Span * 0.12f), Colour, Seed);
		Blob(FVector3f(Span * 0.03f, 0.f, Span * 0.07f), FVector3f(Span * 0.09f, Span * 0.1f, Span * 0.06f), Colour, Seed + 1);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Blob(FVector3f(Span * 0.05f, Side * Span * 0.06f, Span * 0.11f), FVector3f(Span * 0.025f), Pale, Seed + 2 + Side);
		}
		// Eight arms, each curling as it goes, in three pieces that sway more towards the tip.
		for (int32 a = 0; a < 8; ++a)
		{
			float Dir = 2.f * PI * (a + 0.5f) / 8.f + (Rand(a, Seed) - 0.5f) * 0.4f;
			const float Curl = (Rand(a + 10, Seed) - 0.5f) * 1.2f;
			FVector3f At(Span * 0.03f + FMath::Cos(Dir) * Span * 0.06f, FMath::Sin(Dir) * Span * 0.06f, Span * 0.04f);
			float Thick = Span * 0.035f;
			const float Reach = Span * (0.36f + 0.1f * Rand(a + 20, Seed));
			for (int32 k = 0; k < 3; ++k)
			{
				Dir += Curl * (0.3f + 0.4f * k);
				const float Len = Reach * (k == 0 ? 0.4f : (k == 1 ? 0.35f : 0.25f));
				const FVector3f To = At + FVector3f(FMath::Cos(Dir) * Len, FMath::Sin(Dir) * Len, k == 2 ? Span * 0.03f : -At.Z * 0.6f);
				const float Next = Thick * 0.55f;
				Tube(M, At, To, Thick, Next, 5, k == 0 ? Colour : Dark, Dark, 0.f, k / 3.f, (k + 1) / 3.f);
				At = To;
				Thick = Next;
			}
		}
		M.ComputeNormals();
		return M;
	}

	FSeaMesh SeaStar(float Span, const FLinearColor& Colour, int32 Seed)
	{
		FSeaMesh M;
		const FLinearColor Tip = Shade(Colour, 0.7f);
		FSeaMesh Disc = Rock(FVector3f(Span * 0.12f, Span * 0.12f, Span * 0.05f), Seed, 0.05f, 2);
		for (FLinearColor& C : Disc.C)
		{
			C = Colour;
		}
		Disc.Transform(FTransform3f(FVector3f(0.f, 0.f, Span * 0.04f)));
		M.Append(Disc);
		for (int32 a = 0; a < 5; ++a)
		{
			const float Dir = 2.f * PI * a / 5.f + (Rand(a, Seed) - 0.5f) * 0.25f;
			const float Bend = (Rand(a + 5, Seed) - 0.5f) * 0.5f;
			const FVector3f Root(FMath::Cos(Dir) * Span * 0.08f, FMath::Sin(Dir) * Span * 0.08f, Span * 0.04f);
			const FVector3f Mid = Root + FVector3f(FMath::Cos(Dir) * Span * 0.2f, FMath::Sin(Dir) * Span * 0.2f, -Span * 0.01f);
			const FVector3f End = Mid + FVector3f(FMath::Cos(Dir + Bend) * Span * 0.2f, FMath::Sin(Dir + Bend) * Span * 0.2f, -Span * 0.015f);
			Tube(M, Root, Mid, Span * 0.07f, Span * 0.045f, 5, Colour, Colour);
			Tube(M, Mid, End, Span * 0.045f, Span * 0.012f, 5, Colour, Tip);
		}
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Plane(float Size, int32 Cells)
	{
		FSeaMesh M;
		for (int32 y = 0; y <= Cells; ++y)
		{
			for (int32 x = 0; x <= Cells; ++x)
			{
				M.Add(FVector3f((x / static_cast<float>(Cells) - 0.5f) * Size, (y / static_cast<float>(Cells) - 0.5f) * Size, 0.f), FVector2f(x / static_cast<float>(Cells), y / static_cast<float>(Cells)));
			}
		}
		for (int32 y = 0; y < Cells; ++y)
		{
			for (int32 x = 0; x < Cells; ++x)
			{
				const int32 a = y * (Cells + 1) + x, b = a + Cells + 1;
				M.Quad(a, b, b + 1, a + 1);
			}
		}
		M.ComputeNormals();
		return M;
	}
}
