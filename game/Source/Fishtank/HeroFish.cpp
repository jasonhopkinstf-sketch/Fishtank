#include "HeroFish.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "SeaMeshAsset.h"

namespace
{
	/** How full the body is at T (0 nose, 1 tail root): a rounded head, deepest a third back, a slim tail root. */
	float Fullness(float T)
	{
		if (T < 0.38f)
		{
			return FMath::Pow(FMath::Sin(T / 0.38f * HALF_PI), 0.62f);
		}
		const float S = FMath::SmoothStep(0.38f, 1.f, T);
		return FMath::Lerp(1.f, 0.17f, S);
	}

	FLinearColor FinColour(float Which, float Along)
	{
		return FLinearColor(Which, FMath::Clamp(Along, 0.f, 1.2f), 0.f, 1.f);
	}

	/**
	 * A fin as a sheet: Root(a) and Edge(a) give the root and edge points for a in 0..1. Two-sided material, so one
	 * sheet; the rays run root to edge.
	 */
	template <typename RootFn, typename EdgeFn>
	void FinSheet(FSeaMesh& M, float Which, float Length, int32 Across, int32 Out, RootFn Root, EdgeFn Edge)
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
				M.Add(P, FVector2f(A, B), FinColour(Which, Along));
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
}

namespace HeroFishShapes
{
	FSeaMesh Body(float L)
	{
		FSeaMesh M;
		const int32 Rings = 84, Around = 64;
		const float H = 0.42f * L, W = 0.15f * L;
		for (int32 r = 0; r <= Rings; ++r)
		{
			// Rings packed closer at the head, where the body curves fastest, so the nose stays round.
			const float T = FMath::Pow(static_cast<float>(r) / Rings, 1.3f);
			const float X = L * 0.5f - T * L * 0.78f;
			const float F = FMath::Max(Fullness(T), 0.001f);
			// The belly sits a little lower than the back is high, and the head tips down to the mouth.
			// (Squared, so the dip blends in with no crease where it starts.)
			const float Dip = FMath::Max(0.15f - T, 0.f);
			const float Mid = -0.04f * H * F - Dip * Dip / 0.15f * 0.25f * H;
			for (int32 a = 0; a <= Around; ++a)
			{
				const float Ang = 2.f * PI * a / Around;
				const float Up = FMath::Cos(Ang), Side = FMath::Sin(Ang);
				// Flatter flanks, rounder back and belly (Up squared, so there is no crease down the flank).
				const float Y = Side * W * 0.5f * F * (0.75f + 0.25f * Up * Up);
				const float Z = Mid + Up * H * 0.5f * F;
				const float V = FMath::Clamp(Z / H + 0.5f, 0.f, 1.f);
				M.Add(FVector3f(X, Y, Z), FVector2f(T, V), FLinearColor(0.f, T, 0.f, 1.f));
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
		M.ComputeNormals();
		return M;
	}

	FSeaMesh Fins(float L)
	{
		FSeaMesh M;
		const float H = 0.42f * L;
		const float TailX = L * 0.5f - L * 0.78f;
		const float RootH = H * 0.5f * Fullness(1.f);
		// Tail: a wide fan with a gently forked edge.
		FinSheet(M, 0.f, L, 28, 8,
			[&](float A) { return FVector3f(TailX + L * 0.01f, 0.f, FMath::Lerp(-RootH, RootH, A)); },
			[&](float A) {
				const float Z = FMath::Lerp(-0.33f, 0.33f, A) * L;
				const float Fork = 0.04f * L * FMath::Cos(A * 2.f * PI);
				return FVector3f(TailX - 0.3f * L + Fork, 0.f, Z);
			});
		auto TopOf = [&](float T) { return 0.5f * H * Fullness(T) - 0.04f * H * Fullness(T); };
		auto BottomOf = [&](float T) { return -0.5f * H * Fullness(T) - 0.04f * H * Fullness(T); };
		auto XOf = [&](float T) { return L * 0.5f - T * L * 0.78f; };
		// Dorsal: along the back, tall in front, sweeping back.
		FinSheet(M, 0.25f, L, 30, 8,
			[&](float A) { const float T = FMath::Lerp(0.22f, 0.9f, A); return FVector3f(XOf(T), 0.f, TopOf(T) - 0.01f * L); },
			[&](float A) {
				const float T = FMath::Lerp(0.22f, 0.9f, A);
				const float Hgt = 0.26f * L * FMath::Pow(FMath::Sin(FMath::Clamp(A * 1.1f, 0.f, 1.f) * PI * 0.9f + 0.15f), 0.7f);
				return FVector3f(XOf(T) - 0.14f * L, 0.f, TopOf(T) + Hgt);
			});
		// Anal: under the rear half.
		FinSheet(M, 0.5f, L, 24, 8,
			[&](float A) { const float T = FMath::Lerp(0.5f, 0.9f, A); return FVector3f(XOf(T), 0.f, BottomOf(T) + 0.01f * L); },
			[&](float A) {
				const float T = FMath::Lerp(0.5f, 0.9f, A);
				const float Hgt = 0.2f * L * FMath::Pow(FMath::Sin(A * PI * 0.85f + 0.2f), 0.7f);
				return FVector3f(XOf(T) - 0.12f * L, 0.f, BottomOf(T) - Hgt);
			});
		// Side fins, one each side behind the gill, angled out and back.
		for (int32 s = -1; s <= 1; s += 2)
		{
			const float T = 0.3f;
			const float Y = s * 0.15f * L * 0.5f * Fullness(T) * 0.85f;
			FinSheet(M, 0.75f, L, 12, 8,
				[&](float A) { return FVector3f(XOf(T) - A * 0.03f * L, Y, FMath::Lerp(-0.06f, 0.03f, A) * L); },
				[&](float A) {
					const float Ang = FMath::Lerp(-0.7f, 0.5f, A);
					return FVector3f(XOf(T) - 0.17f * L * FMath::Cos(Ang), Y + s * 0.09f * L, FMath::Sin(Ang) * 0.12f * L);
				});
		}
		// Belly fins, a small pair under the chest.
		for (int32 s = -1; s <= 1; s += 2)
		{
			const float T = 0.36f;
			FinSheet(M, 1.f, L, 8, 6,
				[&](float A) { return FVector3f(XOf(T) - A * 0.05f * L, s * 0.015f * L, BottomOf(T) + 0.01f * L); },
				[&](float A) { return FVector3f(XOf(T) - 0.14f * L - A * 0.04f * L, s * 0.05f * L, BottomOf(T) - 0.1f * L + A * 0.03f * L); });
		}
		M.ComputeNormals();
		return M;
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

void AHeroFish::Dress(float Length)
{
	UMaterialInterface* BodyMat = SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishBody"));
	UMaterialInterface* FinMat = SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishFin"));
	UStaticMesh* B = SeaMeshAsset::LoadBuiltMesh(TEXT("HeroFish_Body"));
	UStaticMesh* F = SeaMeshAsset::LoadBuiltMesh(TEXT("HeroFish_Fins"));
	if (!B)
	{
		B = SeaMeshAsset::MakeTransient(HeroFishShapes::Body(Length), BodyMat, this, false);
	}
	if (!F)
	{
		F = SeaMeshAsset::MakeTransient(HeroFishShapes::Fins(Length), FinMat, this, false);
	}
	BodyPart->SetStaticMesh(B);
	BodyPart->SetMaterial(0, BodyMat);
	FinPart->SetStaticMesh(F);
	FinPart->SetMaterial(0, FinMat);
}
