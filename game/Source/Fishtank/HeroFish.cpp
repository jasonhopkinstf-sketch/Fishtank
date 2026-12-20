#include "HeroFish.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "SeaMeshAsset.h"

namespace
{
	/**
	 * The codes the materials read from vertex colour R and B. Unreal may store vertex colour gamma-encoded, which
	 * moves 0.1 to about 0.35, 0.4 to about 0.66 and 0.75 to about 0.88; 0 and 1 stay put. The materials split at
	 * 0.05, 0.38, 0.7 and 0.95, so each code reads the same either way.
	 */
	constexpr float Codes[5] = { 0.f, 0.1f, 0.4f, 0.75f, 1.f };
	float Code(int32 N)
	{
		return Codes[FMath::Clamp(N, 0, 4)];
	}
	// Fins (colour R on the fins).
	constexpr int32 FinTail = 0, FinDorsal = 1, FinAnal = 2, FinSide = 3, FinBelly = 4;
	// Parts of the body (colour R on the body): skin, lips, eye.
	constexpr float PartSkin = 0.f, PartLips = 0.4f, PartEye = 1.f;

	/**
	 * Where the gill cover's back edge is, from nose (0) to tail root (1), at height Up on the head (-1 belly, 1 back):
	 * furthest back at the middle, curving forward above and below. HeroBodyCode paints its line from the same curve
	 * (0.225 - 0.08 x height squared), so keep the two together.
	 */
	float GillT(float Up)
	{
		return 0.225f - 0.08f * Up * Up;
	}

	/** How full the body is at T (0 nose, 1 tail root): a rounded head, deepest at DeepestAt, a slim tail root. */
	float Fullness(float T, const FHeroLook& K)
	{
		const float D = FMath::Clamp(K.DeepestAt, 0.2f, 0.6f);
		if (T < D)
		{
			return FMath::Pow(FMath::Sin(FMath::Max(T, 0.f) / D * HALF_PI), K.Nose);
		}
		const float S = FMath::SmoothStep(D, 1.f, T);
		return FMath::Lerp(1.f, K.TailRoot, S);
	}

	/** The middle of the body's height at T: the belly sits a little lower than the back is high, and the head tips
	 *  down to the mouth (squared, so the dip blends in with no crease where it starts). */
	float MidOf(float T, const FHeroLook& K, float H)
	{
		const float F = FMath::Max(Fullness(T, K), 0.001f);
		const float Dip = FMath::Max(0.15f - T, 0.f);
		return -0.04f * H * F - Dip * Dip / 0.15f * 0.25f * H;
	}

	/** 1 along a fin's run (A to B, 0 nose to 1 tail root), easing to 0 just outside it. */
	float FinRun(float T, float A, float B)
	{
		return FMath::SmoothStep(A - 0.03f, A + 0.04f, T) * (1.f - FMath::SmoothStep(B - 0.04f, B + 0.03f, T));
	}

	/** A low ridge along the back under the dorsal fin, and along the belly under the anal fin, so each fin grows out
	 *  of the body instead of standing on it. */
	float KeelTop(float T, const FHeroLook& K, float L)
	{
		return 0.018f * L * FinRun(T, K.DorsalStart, K.DorsalEnd);
	}

	float KeelBottom(float T, const FHeroLook& K, float L)
	{
		return 0.015f * L * FinRun(T, K.AnalStart, 0.9f);
	}

	/**
	 * A point on the body's skin at T (0 nose, 1 tail root) and Ang round the body (0 the back, PI/2 the +Y flank,
	 * PI the belly).
	 */
	FVector3f Skin(const FHeroLook& K, float L, float T, float Ang)
	{
		const float H = K.Height * L, W = K.Width * L;
		const float X = L * 0.5f - T * L * 0.78f;
		const float F = FMath::Max(Fullness(T, K), 0.001f);
		const float Up = FMath::Cos(Ang), Side = FMath::Sin(Ang);
		// Flatter flanks, rounder back and belly (Up squared, so there is no crease down the flank).
		float Y = Side * W * 0.5f * F * (0.75f + 0.25f * Up * Up);
		float Z = MidOf(T, K, H) + Up * H * 0.5f * F;
		// The keels: sharp (a high power of Up), so only the line under each fin rises.
		Z += KeelTop(T, K, L) * FMath::Pow(FMath::Max(Up, 0.f), 16.f);
		Z -= KeelBottom(T, K, L) * FMath::Pow(FMath::Max(-Up, 0.f), 16.f);
		// The gill cover: a plate on each side of the head, a little proud, ending in a small step at its back edge.
		const float G = T - GillT(Up);
		const float Plate = FMath::SmoothStep(-0.09f, -0.02f, G) * (1.f - FMath::SmoothStep(-0.006f, 0.004f, G));
		Y *= 1.f + 0.07f * Plate * Side * Side;
		return FVector3f(X, Y, Z);
	}

	/** The skin's outward normal at T, Ang (from the shape itself, so it matches the mesh). */
	FVector3f SkinNormal(const FHeroLook& K, float L, float T, float Ang)
	{
		const FVector3f DT = Skin(K, L, T + 0.002f, Ang) - Skin(K, L, T - 0.002f, Ang);
		const FVector3f DA = Skin(K, L, T, Ang + 0.01f) - Skin(K, L, T, Ang - 0.01f);
		FVector3f N = FVector3f::CrossProduct(DA, DT).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::RightVector);
		const FVector3f P = Skin(K, L, T, Ang);
		const FVector3f Mid(P.X, 0.f, MidOf(T, K, K.Height * L));
		if (FVector3f::DotProduct(N, P - Mid) < 0.f)
		{
			N = -N;
		}
		return N;
	}

	/**
	 * An eye: a smooth dome standing a little proud of the head, with a short skirt that runs back into the head so
	 * no gap shows at its rim. UV0 is the eye's own disc (0.5, 0.5 the middle, x toward the nose, y up), which the
	 * body material paints as iris, pupil and catch lights.
	 */
	FSeaMesh EyeDome(const FVector3f& Centre, const FVector3f& Nrm, float Rc, float Along, float Scheme)
	{
		FSeaMesh M;
		const FVector3f T1 = (FVector3f::ForwardVector - Nrm * Nrm.X).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
		const FVector3f T2 = FVector3f::CrossProduct(Nrm, T1);
		const FVector3f UpDir = T2.Z >= 0.f ? T2 : -T2;
		// A piece of a sphere: its rim Rc across, its top 0.44 Rc above the rim; the rim sits a touch inside the skin.
		const float Rs = Rc * 1.35f;
		const float ThetaMax = FMath::Asin(Rc / Rs);
		const FVector3f Base = Centre - Nrm * (0.05f * Rc);
		const FVector3f SphereC = Base - Nrm * (Rs * FMath::Cos(ThetaMax));
		const FLinearColor Colour(PartEye, Along, Scheme, 1.f);
		auto Put = [&](const FVector3f& P)
		{
			const FVector3f Off = P - Centre;
			const FVector2f Uv(0.5f + 0.5f * FVector3f::DotProduct(Off, T1) / Rc, 0.5f + 0.5f * FVector3f::DotProduct(Off, UpDir) / Rc);
			return M.Add(P, Uv, Colour);
		};
		const int32 Rings = 12, Around = 48;
		const int32 Tip = Put(SphereC + Nrm * Rs);
		TArray<int32> Start;
		for (int32 k = 1; k <= Rings + 1; ++k)
		{
			Start.Add(M.Num());
			const float Th = ThetaMax * FMath::Min(k, Rings) / Rings;
			for (int32 a = 0; a < Around; ++a)
			{
				const float Phi = 2.f * PI * a / Around;
				const FVector3f Dir = T1 * FMath::Cos(Phi) + T2 * FMath::Sin(Phi);
				FVector3f P = SphereC + Rs * (Nrm * FMath::Cos(Th) + Dir * FMath::Sin(Th));
				if (k == Rings + 1)
				{
					P -= Nrm * (0.6f * Rc); // the skirt, back into the head
				}
				Put(P);
			}
		}
		// Winding (SeaMesh.cpp): a triangle faces the side (B - A) x (C - A) points to. T1 x T2 = Nrm, so going round
		// with Phi and out from the middle faces outward.
		for (int32 a = 0; a < Around; ++a)
		{
			M.Tri(Tip, Start[0] + a, Start[0] + (a + 1) % Around);
		}
		for (int32 k = 0; k + 1 < Start.Num(); ++k)
		{
			for (int32 a = 0; a < Around; ++a)
			{
				const int32 b = (a + 1) % Around;
				M.Quad(Start[k] + a, Start[k + 1] + a, Start[k + 1] + b, Start[k] + b);
			}
		}
		M.ComputeNormals();
		return M;
	}

	/**
	 * Lips: a soft flattened ring at the nose, its upper and lower halves pressed together so a dark crease (the
	 * closed mouth) runs between them. Ay and Az are the ring's half width and half height, R the lip's thickness.
	 */
	FSeaMesh Lips(const FVector3f& C, float Ay, float Az, float R, float Scheme)
	{
		FSeaMesh M;
		const int32 NPhi = 32, NPsi = 12;
		const FLinearColor Colour(PartLips, 0.f, Scheme, 1.f);
		for (int32 i = 0; i <= NPhi; ++i)
		{
			const float Phi = 2.f * PI * i / NPhi;
			const FVector3f E(0.f, Ay * FMath::Cos(Phi), Az * FMath::Sin(Phi));
			const FVector3f Out = FVector3f(0.f, Az * FMath::Cos(Phi), Ay * FMath::Sin(Phi)).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::RightVector);
			for (int32 j = 0; j <= NPsi; ++j)
			{
				const float Psi = 2.f * PI * j / NPsi;
				const FVector3f P = C + E + R * (Out * FMath::Cos(Psi) + FVector3f::ForwardVector * FMath::Sin(Psi));
				M.Add(P, FVector2f(static_cast<float>(i) / NPhi, static_cast<float>(j) / NPsi), Colour);
			}
		}
		// Going round the ring (Phi) then round the lip (Psi) faces outward: at Phi 0, Psi 0 that is +Z x +X = +Y.
		for (int32 i = 0; i < NPhi; ++i)
		{
			for (int32 j = 0; j < NPsi; ++j)
			{
				const int32 V = i * (NPsi + 1) + j;
				M.Quad(V, V + NPsi + 1, V + NPsi + 2, V + 1);
			}
		}
		M.ComputeNormals();
		return M;
	}

	FLinearColor FinColour(int32 Which, float Along, float Scheme)
	{
		return FLinearColor(Code(Which), FMath::Clamp(Along, 0.f, 1.2f), Scheme, 1.f);
	}

	/**
	 * A fin as a sheet: Root(a) and Edge(a) give the root and edge points for a in 0..1. Two-sided material, so one
	 * sheet; the rays run root to edge. Roots start inside the body, so a fin grows out of it with no seam.
	 */
	template <typename RootFn, typename EdgeFn>
	void FinSheet(FSeaMesh& M, int32 Which, float Scheme, float Length, int32 Across, int32 Out, RootFn Root, EdgeFn Edge)
	{
		const int32 Base = M.Num();
		for (int32 i = 0; i <= Across; ++i)
		{
			const float A = static_cast<float>(i) / Across;
			const FVector3f R = Root(A), E = Edge(A);
			for (int32 j = 0; j <= Out; ++j)
			{
				const float B = static_cast<float>(j) / Out;
				// A slight cup so the fin catches light, not a flat card.
				const FVector3f P = FMath::Lerp(R, E, B) + FVector3f(0.f, FMath::Sin(B * PI) * Length * 0.006f, 0.f);
				const float Along = (Length * 0.5f - P.X) / (Length * 0.78f); // the same scale as the body's G
				M.Add(P, FVector2f(A, B), FinColour(Which, Along, Scheme));
			}
		}
		for (int32 i = 0; i < Across; ++i)
		{
			for (int32 j = 0; j < Out; ++j)
			{
				const int32 V = Base + i * (Out + 1) + j;
				M.Quad(V, V + Out + 1, V + Out + 2, V + 1);
			}
		}
	}

	/** The angle round the body (as Skin takes it) of height Up on the +Y (Side 1) or -Y (Side -1) flank. */
	float AngleOf(float Up, int32 Side)
	{
		const float A = FMath::Acos(FMath::Clamp(Up, -1.f, 1.f));
		return Side > 0 ? A : 2.f * PI - A;
	}
}

namespace HeroFishShapes
{
	/**
	 * The species, each built from a look: 0 the test fish, then four bright original reef fish (working names). Not
	 * real species: the shapes and colours are made up, chosen to be bright and pretty up close.
	 */
	static TArray<TPair<FString, FHeroLook>> MakeSpecies()
	{
		TArray<TPair<FString, FHeroLook>> Out;
		Out.Emplace(FString(TEXT("Test fish")), FHeroLook());
		{
			// Slender and quick: blue with gold stripes along it, a gold face, a forked gold tail edged in blue.
			FHeroLook K;
			K.Height = 0.3f; K.Width = 0.13f; K.DeepestAt = 0.42f; K.TailRoot = 0.22f; K.Nose = 0.75f;
			K.Eye = 0.028f; K.EyeUp = 0.35f; K.Dorsal = 0.75f; K.Anal = 0.8f; K.SideFin = 0.9f; K.BellyFin = 0.85f;
			K.DorsalStart = 0.25f; K.DorsalEnd = 0.88f; K.AnalStart = 0.55f; K.Fork = 0.06f; K.Scheme = 1;
			Out.Emplace(FString(TEXT("Goldline")), K);
		}
		{
			// Chunky and round-nosed: orange with four slim slanted white bands edged in black, big side fins.
			FHeroLook K;
			K.Height = 0.45f; K.Width = 0.18f; K.DeepestAt = 0.4f; K.TailRoot = 0.25f; K.Nose = 0.5f;
			K.Eye = 0.034f; K.Mouth = 1.1f; K.Dorsal = 0.85f; K.Anal = 0.9f; K.SideFin = 1.15f; K.TailFin = 0.9f;
			K.DorsalStart = 0.25f; K.Fork = -0.03f; K.Scheme = 2;
			Out.Emplace(FString(TEXT("Emberband")), K);
		}
		{
			// Violet in front fading to yellow behind, violet spots on the yellow, tall dorsal and anal fins.
			FHeroLook K;
			K.Height = 0.36f; K.Width = 0.14f; K.DeepestAt = 0.36f; K.TailRoot = 0.2f; K.Nose = 0.65f;
			K.Eye = 0.032f; K.Dorsal = 1.1f; K.Anal = 1.1f; K.DorsalStart = 0.3f; K.Fork = 0.02f; K.Scheme = 3;
			Out.Emplace(FString(TEXT("Duskfin")), K);
		}
		{
			// Deep and flat like a disc: lime with pink spots, pink-edged fins.
			FHeroLook K;
			K.Height = 0.6f; K.Width = 0.12f; K.DeepestAt = 0.45f; K.TailRoot = 0.2f; K.Nose = 0.55f;
			K.Eye = 0.03f; K.EyeUp = 0.35f; K.Mouth = 0.9f; K.Dorsal = 0.8f; K.Anal = 0.9f; K.BellyFin = 0.9f;
			K.DorsalStart = 0.2f; K.DorsalEnd = 0.92f; K.AnalStart = 0.45f; K.Fork = -0.01f; K.Scheme = 4;
			Out.Emplace(FString(TEXT("Limelace")), K);
		}
		return Out;
	}

	static const TArray<TPair<FString, FHeroLook>>& AllSpecies()
	{
		static const TArray<TPair<FString, FHeroLook>> List = MakeSpecies();
		return List;
	}

	int32 NumSpecies()
	{
		return AllSpecies().Num();
	}

	FHeroLook Species(int32 N)
	{
		return AllSpecies()[FMath::Clamp(N, 0, NumSpecies() - 1)].Value;
	}

	FString SpeciesName(int32 N)
	{
		return AllSpecies()[FMath::Clamp(N, 0, NumSpecies() - 1)].Key;
	}

	FString MeshName(int32 N, bool bFins)
	{
		const TCHAR* Part = bFins ? TEXT("Fins") : TEXT("Body");
		return N <= 0 ? FString::Printf(TEXT("HeroFish_%s"), Part) : FString::Printf(TEXT("HeroFish%d_%s"), N, Part);
	}

	FSeaMesh Body(const FHeroLook& K, float L)
	{
		FSeaMesh M;
		const float H = K.Height * L;
		const float Scheme = Code(K.Scheme);
		const int32 Rings = 150, Around = 80;
		for (int32 r = 0; r <= Rings; ++r)
		{
			// Rings packed closer at the head, where the body curves fastest and the gill cover and eyes are.
			const float T = FMath::Pow(static_cast<float>(r) / Rings, 1.35f);
			for (int32 a = 0; a <= Around; ++a)
			{
				const float Ang = 2.f * PI * a / Around;
				const FVector3f P = Skin(K, L, T, Ang);
				const float V = FMath::Clamp(P.Z / H + 0.5f, 0.f, 1.f);
				M.Add(P, FVector2f(T, V), FLinearColor(PartSkin, T, Scheme, 1.f));
			}
		}
		for (int32 r = 0; r < Rings; ++r)
		{
			for (int32 a = 0; a < Around; ++a)
			{
				const int32 V = r * (Around + 1) + a;
				M.Quad(V, V + 1, V + Around + 2, V + Around + 1);
			}
		}
		// Close the tail root (hidden by the tail fin side-on, but seen from behind).
		{
			const int32 Last = Rings * (Around + 1);
			const int32 Mid = M.Add(FVector3f(L * 0.5f - L * 0.78f, 0.f, MidOf(1.f, K, H)), FVector2f(1.f, 0.5f), FLinearColor(PartSkin, 1.f, Scheme, 1.f));
			for (int32 a = 0; a < Around; ++a)
			{
				M.Tri(Mid, Last + a, Last + a + 1);
			}
		}
		M.ComputeNormals();

		// The eyes: a dome on each side of the head.
		const float EyeT = 0.115f;
		for (int32 s = -1; s <= 1; s += 2)
		{
			const float Ang = AngleOf(K.EyeUp, s);
			M.Append(EyeDome(Skin(K, L, EyeT, Ang), SkinNormal(K, L, EyeT, Ang), K.Eye * L, EyeT, Scheme));
		}
		// The lips, at the tip of the nose, a little in front of it.
		{
			const float Lip = 0.009f * L * K.Mouth;
			const FVector3f C(L * 0.5f - 0.2f * Lip, 0.f, MidOf(0.f, K, H));
			M.Append(Lips(C, 2.f * Lip, 0.85f * Lip, Lip, Scheme));
		}
		return M;
	}

	FSeaMesh Fins(const FHeroLook& K, float L)
	{
		FSeaMesh M;
		const float H = K.Height * L;
		const float S = Code(K.Scheme);
		auto XOf = [&](float T) { return L * 0.5f - T * L * 0.78f; };
		auto TopOf = [&](float T) { return MidOf(T, K, H) + 0.5f * H * Fullness(T, K) + KeelTop(T, K, L); };
		auto BottomOf = [&](float T) { return MidOf(T, K, H) - 0.5f * H * Fullness(T, K) - KeelBottom(T, K, L); };
		// How far each fin's root starts inside the body.
		const float Sink = 0.022f * L;

		// Tail: a wide fan, its root well inside the tail root; forked or rounded by K.Fork.
		// 0.3.3: cupped. A flat sheet seen edge-on (from below, above or straight behind) was a hairline needle out of
		// the tail, a "spike" in the 0.3.2 test shots. Now the upper and lower lobes curl a little to one side, more
		// toward the edge (the middle rays stay in line), as a real tail fan does, so edge-on it reads as a narrow
		// curved fan. Side-on the outline is the same.
		// 0.3.4: 70% of the 0.3.3 reach (TailReach). The 0.3.3 fan stood more than twice the body's height and reached
		// a third of the body's length behind it; the camera now sits close behind the fish, so the tail, nearer the
		// lens than the body, grew bigger still, and its lower lobe, nearly see-through and seen from above and
		// behind, showed only as its thin blue edge: the long "streak" from the tail down to the sand in the 0.3.3
		// shots. Smaller, less cupped and more solid (M_HeroFishFin), it reads as a fin from every side.
		constexpr float TailReach = 0.7f;
		const float TailX = XOf(1.f);
		const float TailMid = MidOf(1.f, K, H);
		const float RootH = 0.5f * H * Fullness(1.f, K) * 0.9f;
		const float TailLen = L * K.TailFin * TailReach;
		const float Cup = 0.035f * TailLen;
		FinSheet(M, FinTail, S, L, 30, 10,
			[&](float A) { return FVector3f(TailX + 0.03f * L, 0.f, TailMid + FMath::Lerp(-RootH, RootH, A)); },
			[&](float A) {
				// Never shorter than the root, so the fan always opens out from it.
				const float Half = FMath::Max(0.33f * TailLen, RootH * 1.2f);
				const float Z = TailMid + FMath::Lerp(-Half, Half, A);
				const float Fork = K.Fork * L * TailReach * FMath::Cos(A * 2.f * PI);
				const float Lobe = (2.f * A - 1.f) * (2.f * A - 1.f);
				return FVector3f(TailX - 0.3f * TailLen - Fork, Cup * Lobe, Z);
			});

		// Dorsal: along the back, tall in front, sweeping back; its root sunk into the keel.
		// 0.3.4: 75% of the 0.3.3 height (DorsalReach), and swept back a little less: it stood tall and pale over the
		// slim player fish.
		constexpr float DorsalReach = 0.75f;
		FinSheet(M, FinDorsal, S, L, 36, 10,
			[&](float A) { const float T = FMath::Lerp(K.DorsalStart, K.DorsalEnd, A); return FVector3f(XOf(T), 0.f, TopOf(T) - Sink); },
			[&](float A) {
				const float T = FMath::Lerp(K.DorsalStart, K.DorsalEnd, A);
				const float Hgt = 0.26f * DorsalReach * L * K.Dorsal * FMath::Pow(FMath::Sin(FMath::Clamp(A * 1.1f, 0.f, 1.f) * PI * 0.9f + 0.15f), 0.7f);
				return FVector3f(XOf(T) - 0.12f * L * K.Dorsal, 0.f, TopOf(T) + Hgt);
			});

		// Anal: under the rear half, its root sunk into the belly keel.
		FinSheet(M, FinAnal, S, L, 26, 10,
			[&](float A) { const float T = FMath::Lerp(K.AnalStart, 0.9f, A); return FVector3f(XOf(T), 0.f, BottomOf(T) + Sink); },
			[&](float A) {
				const float T = FMath::Lerp(K.AnalStart, 0.9f, A);
				const float Hgt = 0.2f * L * K.Anal * FMath::Pow(FMath::Sin(A * PI * 0.85f + 0.2f), 0.7f);
				return FVector3f(XOf(T) - 0.12f * L * K.Anal, 0.f, BottomOf(T) - Hgt);
			});

		// Side fins: a rounded fan each side just behind the gill cover, rays spreading from a short root, angled
		// out from the flank so the rays show against the water.
		for (int32 s = -1; s <= 1; s += 2)
		{
			const float T = 0.255f;
			auto Root = [&](float A)
			{
				FVector3f P = Skin(K, L, T, AngleOf(FMath::Lerp(0.08f, -0.32f, A), s));
				P.Y *= 0.85f; // inside the skin
				return P;
			};
			FinSheet(M, FinSide, S, L, 16, 10, Root,
				[&](float A) {
					const float Ang = FMath::Lerp(0.75f, -0.55f, A); // top ray up and back, bottom ray down and back
					const FVector3f Dir = FVector3f(-FMath::Cos(Ang), s * 0.45f, FMath::Sin(Ang)).GetSafeNormal();
					const float Reach = 0.17f * L * K.SideFin * (0.55f + 0.45f * FMath::Sin(A * PI)); // longest in the middle: a rounded edge
					return Root(A) + Dir * Reach;
				});
		}

		// Belly fins: a small pair under the chest, each a rounded paddle (front and back rays shorter than the middle).
		for (int32 s = -1; s <= 1; s += 2)
		{
			auto Root = [&](float A)
			{
				const float T = FMath::Lerp(0.32f, 0.37f, A);
				return FVector3f(XOf(T), s * 0.012f * L, BottomOf(T) + 0.6f * Sink);
			};
			FinSheet(M, FinBelly, S, L, 10, 10, Root,
				[&](float A) {
					const FVector3f Dir = FVector3f(-FMath::Lerp(0.25f, 1.f, A), s * 0.3f, -FMath::Lerp(1.f, 0.35f, A)).GetSafeNormal();
					const float Reach = 0.15f * L * K.BellyFin * (0.5f + 0.5f * FMath::Sqrt(FMath::Max(FMath::Sin(A * PI), 0.f)));
					return Root(A) + Dir * Reach;
				});
		}
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Body(float Length)
	{
		return Body(Species(0), Length);
	}

	FSeaMesh Fins(float Length)
	{
		return Fins(Species(0), Length);
	}
}

namespace HeroFishShapes
{
	void LoadParts(int32 Species, UObject* Outer, UStaticMesh*& OutBody, UStaticMesh*& OutFins, UMaterialInterface*& OutBodyMat, UMaterialInterface*& OutFinMat)
	{
		Species = FMath::Clamp(Species, 0, NumSpecies() - 1);
		OutBodyMat = SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishBody"));
		OutFinMat = SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishFin"));
		OutBody = SeaMeshAsset::LoadBuiltMesh(MeshName(Species, false));
		OutFins = SeaMeshAsset::LoadBuiltMesh(MeshName(Species, true));
		const FHeroLook Look = HeroFishShapes::Species(Species);
		if (!OutBody)
		{
			OutBody = SeaMeshAsset::MakeTransient(Body(Look, BuiltLength), OutBodyMat, Outer, false);
		}
		if (!OutFins)
		{
			OutFins = SeaMeshAsset::MakeTransient(Fins(Look, BuiltLength), OutFinMat, Outer, false);
		}
	}
}

AHeroFish::AHeroFish()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	BodyPart = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	BodyPart->SetupAttachment(RootComponent);
	BodyPart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FinPart = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Fins"));
	FinPart->SetupAttachment(RootComponent);
	FinPart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FinPart->SetCastShadow(false);
}

void AHeroFish::Dress(float Length, int32 Species)
{
	Species = FMath::Clamp(Species, 0, HeroFishShapes::NumSpecies() - 1);
	const FHeroLook Look = HeroFishShapes::Species(Species);
	UMaterialInterface* BodyMat = SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishBody"));
	UMaterialInterface* FinMat = SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishFin"));
	UStaticMesh* B = SeaMeshAsset::LoadBuiltMesh(HeroFishShapes::MeshName(Species, false));
	UStaticMesh* F = SeaMeshAsset::LoadBuiltMesh(HeroFishShapes::MeshName(Species, true));
	if (!B)
	{
		B = SeaMeshAsset::MakeTransient(HeroFishShapes::Body(Look, Length), BodyMat, this, false);
	}
	if (!F)
	{
		F = SeaMeshAsset::MakeTransient(HeroFishShapes::Fins(Look, Length), FinMat, this, false);
	}
	BodyPart->SetStaticMesh(B);
	BodyPart->SetMaterial(0, BodyMat);
	FinPart->SetStaticMesh(F);
	FinPart->SetMaterial(0, FinMat);
}
