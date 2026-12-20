#include "SeaCrawlers.h"
#include "FishtankSettings.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "SeaLife.h"
#include "SeaMeshAsset.h"

namespace
{
	const FLinearColor OctopusRed(0.62f, 0.1f, 0.07f);
	// How close something must come before each kind reacts (cm).
	// You only scare crabs and crayfish from further off when you come at speed; drifting slowly you can watch them.
	const float CrabFright = 300.f;      // you, swimming fast
	const float CrabFrightSlow = 130.f;  // you, drifting
	const float CrabFrightBig = 450.f;   // a big hunter
	const float CrabFrightOctopus = 250.f;
	const float CrayfishFright = 250.f;
	const float CrayfishFrightSlow = 110.f;
	const float OctopusFright = 350.f;   // you, swimming at it
	const float OctopusFrightBig = 550.f;
	const float OctopusHunt = 600.f;
}

ASeaCrawlers::ASeaCrawlers()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ASeaCrawlers::Build(const FSeaLayout& InLayout, ASeaLife* InLife)
{
	Layout = &InLayout;
	Life = InLife;
	UMaterialInterface* Mat = SeaMeshAsset::LoadMaterial(TEXT("M_SeaFish"));

	auto NewMesh = [this, Mat](const FSeaMesh& Shape, const FString& Name, bool bShadow)
	{
		UInstancedStaticMeshComponent* M = NewObject<UInstancedStaticMeshComponent>(this, *Name);
		M->SetStaticMesh(SeaMeshAsset::MakeTransient(Shape, Mat, this, false));
		M->SetMaterial(0, Mat);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->NumCustomDataFloats = 3;
		// 0.3.3: no moving shadows below quality level 2, and crawlers (a few cm to a metre long) stop being drawn
		// past 40 m (28 m on a phone), where they are a pixel or two in the blue.
		M->SetCastShadow(bShadow && FishtankQuality::Level() >= 2);
		M->SetCullDistances(FishtankPhone::IsPhone() ? 2200 : 3200, FishtankPhone::IsPhone() ? 2800 : 4000);
		M->SetupAttachment(RootComponent);
		M->RegisterComponent();
		AddInstanceComponent(M);
		return M;
	};

	const TArray<FSeaCrawlerGroup>& Groups = InLayout.GetCrawlers();
	for (int32 g = 0; g < Groups.Num(); ++g)
	{
		const FSeaCrawlerGroup& G = Groups[g];
		FHerd& H = Herds.AddDefaulted_GetRef();
		H.Group = G;
		H.Kind = G.Kind == TEXT("crayfish") ? EKind::Crayfish : (G.Kind == TEXT("octopus") ? EKind::Octopus : (G.Kind == TEXT("star") ? EKind::Star : EKind::Crab));
		// The mesh is built at the middle size; each one is scaled from there.
		const float Mid = (G.Size.X + G.Size.Y) * 0.5f;
		for (int32 c = 0; c < G.Colours.Num(); ++c)
		{
			const FLinearColor& Col = G.Colours[c];
			const int32 Seed = 500 + g * 17 + c;
			const FString Name = FString::Printf(TEXT("Crawl_%02d_%s_%d"), g, *G.Kind, c);
			FSeaMesh Shape;
			switch (H.Kind)
			{
			case EKind::Crab: Shape = SeaShapes::Crustacean(Mid, true, Col, Seed); break;
			case EKind::Crayfish: Shape = SeaShapes::Crustacean(Mid, false, Col, Seed); break;
			case EKind::Octopus: Shape = SeaShapes::Octopus(Mid, Col, Seed); break;
			case EKind::Star: Shape = SeaShapes::SeaStar(Mid, Col, Seed); break;
			}
			const bool bShadow = Mid > 25.f;
			H.Meshes.Add(NewMesh(Shape, Name, bShadow));
			if (H.Kind == EKind::Octopus)
			{
				H.RedMeshes.Add(NewMesh(SeaShapes::Octopus(Mid, OctopusRed, Seed), Name + TEXT("_red"), bShadow));
			}
		}

		// 0.2.7: half the bottom life on a phone (FishtankPhone::Thin).
		const int32 Make = FishtankPhone::Thin(G.Count, 2);
		for (int32 i = 0; i < Make; ++i)
		{
			FCrawler& C = H.Crawlers.AddDefaulted_GetRef();
			const float A = 2.f * PI * SeaNoise::Rand(i, g * 41 + 3);
			const float D = G.Radius * FMath::Sqrt(SeaNoise::Rand(i + 51, g * 41 + 3));
			C.P = G.Home + FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, 0.f);
			C.P.Z = Layout->GroundZ(static_cast<float>(C.P.X), static_cast<float>(C.P.Y));
			C.Den = C.P;
			C.Goal = C.P;
			C.Yaw = 360.f * SeaNoise::Rand(i + 7, g);
			C.Wait = 5.f * SeaNoise::Rand(i + 9, g);
			C.Look = FMath::Min(static_cast<int32>(SeaNoise::Rand(i + 11, g) * G.Colours.Num()), G.Colours.Num() - 1);
			C.Scale = FMath::Lerp(G.Size.X, G.Size.Y, SeaNoise::Rand(i + 13, g)) / FMath::Max(Mid, 1.f);
			const FTransform T(FRotator(0.f, C.Yaw, 0.f), C.P, FVector(C.Scale));
			C.Instance = H.Meshes[C.Look]->AddInstance(T, true);
			const float Phase = 2.f * PI * SeaNoise::Rand(i + 15, g);
			H.Meshes[C.Look]->SetCustomDataValue(C.Instance, 1, Phase, false);
			if (H.Kind == EKind::Octopus)
			{
				const int32 R = H.RedMeshes[C.Look]->AddInstance(FTransform(FRotator::ZeroRotator, C.P, FVector(0.001f)), true);
				check(R == C.Instance);
				H.RedMeshes[C.Look]->SetCustomDataValue(R, 1, Phase, false);
			}
		}
	}

	// Ink: dark puffs that swell and fade.
	FSeaMesh Puff = SeaShapes::Rock(FVector3f(30.f, 30.f, 26.f), 77, 0.25f, 2);
	for (FLinearColor& C : Puff.C)
	{
		C = FLinearColor(0.025f, 0.02f, 0.03f);
	}
	InkMesh = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Ink"));
	InkMesh->SetStaticMesh(SeaMeshAsset::MakeTransient(Puff, Mat, this, false));
	InkMesh->SetMaterial(0, Mat);
	InkMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InkMesh->NumCustomDataFloats = 3;
	InkMesh->SetCastShadow(false);
	InkMesh->SetupAttachment(RootComponent);
	InkMesh->RegisterComponent();
	AddInstanceComponent(InkMesh);
	for (int32 i = 0; i < 30; ++i)
	{
		Inks.AddDefaulted();
		InkMesh->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0, 0, -1e6), FVector(0.001f)), true);
	}
}

int32 ASeaCrawlers::CountCrawlers() const
{
	int32 N = 0;
	for (const FHerd& H : Herds)
	{
		N += H.Crawlers.Num();
	}
	return N;
}

void ASeaCrawlers::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!Layout)
	{
		return;
	}
	Dt = FMath::Min(Dt, 0.05f);
	++Frame;
	if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		PlayerSpot = Player->GetActorLocation();
	}
	if (LastPlayerSpot.X < 1e8 && Dt > 0.f)
	{
		const float Now = FVector::Dist(PlayerSpot, LastPlayerSpot) / Dt;
		PlayerSpeed = Now > 3000.f ? PlayerSpeed : FMath::Lerp(PlayerSpeed, Now, 0.2f);
	}
	LastPlayerSpot = PlayerSpot;

	CrabSpots.Reset();
	OctopusSpots.Reset();
	for (const FHerd& H : Herds)
	{
		for (const FCrawler& C : H.Crawlers)
		{
			if (C.Gone > 0.f)
			{
				continue;
			}
			if (H.Kind == EKind::Crab)
			{
				CrabSpots.Add(C.P);
			}
			else if (H.Kind == EKind::Octopus)
			{
				OctopusSpots.Add(C.P);
			}
		}
	}
	for (int32 h = 0; h < Herds.Num(); ++h)
	{
		StepHerd(Herds[h], h, Dt);
	}

	// Ink swells for a second, then fades over three, drifting up.
	for (int32 i = 0; i < Inks.Num(); ++i)
	{
		FInk& K = Inks[i];
		if (K.Age > 5.f)
		{
			continue;
		}
		K.Age += Dt;
		K.P.Z += 15.f * Dt;
		const float S = K.Age < 1.f ? K.Size * (0.3f + 0.7f * K.Age) : K.Size * FMath::Max(0.001f, 1.f - (K.Age - 1.f) / 4.f);
		InkMesh->UpdateInstanceTransform(i, FTransform(FRotator(0.f, i * 47.f, 0.f), K.P, FVector(K.Age > 5.f ? 0.001f : S)), true, false, true);
	}
	InkMesh->MarkRenderStateDirty();
	for (FHerd& H : Herds)
	{
		for (UInstancedStaticMeshComponent* M : H.Meshes)
		{
			M->MarkRenderStateDirty();
		}
		for (UInstancedStaticMeshComponent* M : H.RedMeshes)
		{
			M->MarkRenderStateDirty();
		}
	}
}

void ASeaCrawlers::Squirt(const FVector& At)
{
	for (int32 k = 0; k < 6; ++k)
	{
		FInk& K = Inks[NextInk];
		NextInk = (NextInk + 1) % Inks.Num();
		K.Age = 0.f;
		K.P = At + FVector((SeaNoise::Rand(k + Frame, 3) - 0.5f) * 80.f, (SeaNoise::Rand(k + Frame, 4) - 0.5f) * 80.f, 20.f + 40.f * SeaNoise::Rand(k + Frame, 5));
		K.Size = 0.8f + 1.2f * SeaNoise::Rand(k + Frame, 6);
	}
}

bool ASeaCrawlers::NearestRockEdge(const FVector& P, float Reach, FVector& OutEdge) const
{
	float Best = Reach;
	bool bFound = false;
	for (const FSeaObstacle& O : Layout->GetObstacles())
	{
		const float R = FMath::Min(O.Radii.X, O.Radii.Y);
		const float D = FVector::Dist2D(P, O.Centre) - R;
		if (D < Best)
		{
			Best = D;
			FVector Dir = P - O.Centre;
			Dir.Z = 0.f;
			Dir = Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
			OutEdge = O.Centre + Dir * (R + 10.f);
			bFound = true;
		}
	}
	return bFound;
}

void ASeaCrawlers::Respawn(FHerd& H, FCrawler& C, int32 i)
{
	const FSeaCrawlerGroup& G = H.Group;
	for (int32 Try = 0; Try < 6; ++Try)
	{
		const float A = 2.f * PI * SeaNoise::Rand(i + Try * 31, Frame);
		const float D = G.Radius * FMath::Sqrt(SeaNoise::Rand(i + Try * 37, Frame + 1));
		FVector P = G.Home + FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, 0.f);
		if (FVector::Dist2D(P, PlayerSpot) > 3000.f)
		{
			P.Z = Layout->GroundZ(static_cast<float>(P.X), static_cast<float>(P.Y));
			C.P = P;
			C.Den = P;
			C.Goal = P;
			C.Gone = 0.f;
			C.Hide = 0.f;
			C.Lift = 0.f;
			C.Jet = FVector::ZeroVector;
			C.Wait = 2.f;
			return;
		}
	}
	C.Gone = 5.f; // you're close to all of it: try again shortly
}

void ASeaCrawlers::StepHerd(FHerd& H, int32 HerdIndex, float Dt)
{
	const FSeaCrawlerGroup& G = H.Group;
	const TArray<FVector>* Big = Life.IsValid() ? &Life->GetBigHunterSpots() : nullptr;
	const TArray<FVector4>* Catches = Life.IsValid() ? &Life->GetRecentCatches() : nullptr;
	const float Time = GetWorld()->GetTimeSeconds();
	auto NearestBig = [Big](const FVector& P, float& OutDist, FVector& OutSpot)
	{
		OutDist = 1e9f;
		if (Big)
		{
			for (const FVector& B : *Big)
			{
				const float D = FVector::Dist(P, B);
				if (D < OutDist)
				{
					OutDist = D;
					OutSpot = B;
				}
			}
		}
	};

	for (int32 i = 0; i < H.Crawlers.Num(); ++i)
	{
		FCrawler& C = H.Crawlers[i];
		if (C.Gone > 0.f)
		{
			C.Gone -= Dt;
			if (C.Gone <= 0.f)
			{
				Respawn(H, C, i);
			}
			Draw(H, C, Dt, false);
			continue;
		}
		C.Wait = FMath::Max(0.f, C.Wait - Dt);
		C.Hide = FMath::Max(0.f, C.Hide - Dt);
		C.Full = FMath::Max(0.f, C.Full - Dt);
		C.Calm = FMath::Max(0.f, C.Calm - Dt);
		const float You = static_cast<float>(FVector::Dist(C.P, PlayerSpot));
		float BigDist;
		FVector BigSpot = FVector::ZeroVector;
		NearestBig(C.P, BigDist, BigSpot);
		float Want = 0.f; // cm/s
		bool bSideways = false;

		switch (H.Kind)
		{
		case EKind::Crab:
		{
			float OctDist = 1e9f;
			for (const FVector& O : OctopusSpots)
			{
				OctDist = FMath::Min(OctDist, FVector::Dist(C.P, O));
			}
			if (C.Hide <= 0.f && (You < (PlayerSpeed > 150.f ? CrabFright : CrabFrightSlow) || BigDist < CrabFrightBig || OctDist < CrabFrightOctopus))
			{
				// Run for the nearest rock and keep still against it; with no rock near, keep still where it is.
				C.Hide = 6.f + 4.f * SeaNoise::Rand(i + Frame, HerdIndex);
				FVector Edge;
				C.Goal = NearestRockEdge(C.P, 1500.f, Edge) ? Edge : C.P;
			}
			if (C.Hide > 0.f)
			{
				Want = FVector::Dist2D(C.P, C.Goal) > 15.f ? 70.f : 0.f;
			}
			else
			{
				// Scraps: a fish caught nearby in the last 20 s.
				bool bScraps = false;
				if (Catches)
				{
					for (const FVector4& K : *Catches)
					{
						const FVector At(K.X, K.Y, K.Z);
						if (FVector::Dist2D(C.P, At) < 2000.f && Time - K.W < 20.0)
						{
							C.Goal = At + FVector((SeaNoise::Rand(i, HerdIndex) - 0.5f) * 120.f, (SeaNoise::Rand(i + 1, HerdIndex) - 0.5f) * 120.f, 0.f);
							bScraps = true;
							break;
						}
					}
				}
				if (!bScraps && C.Wait <= 0.f && FVector::Dist2D(C.P, C.Goal) < 15.f)
				{
					const float A = 2.f * PI * SeaNoise::Rand(i + Frame, HerdIndex + 9);
					const float D = 100.f + 300.f * SeaNoise::Rand(i + Frame, HerdIndex + 10);
					C.Goal = C.P + FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, 0.f);
					// Don't wander off: back towards home if it would go outside.
					if (FVector::Dist2D(C.Goal, G.Home) > G.Radius)
					{
						C.Goal = C.P + (G.Home - C.P).GetSafeNormal2D() * D;
					}
					C.Wait = 2.f + 4.f * SeaNoise::Rand(i + Frame, HerdIndex + 11);
				}
				Want = FVector::Dist2D(C.P, C.Goal) > 15.f ? (bScraps ? 40.f : 18.f) : 0.f;
			}
			bSideways = true;
			break;
		}
		case EKind::Crayfish:
		{
			const float YouFright = PlayerSpeed > 150.f ? CrayfishFright : CrayfishFrightSlow;
			if (C.Calm <= 0.f && (You < YouFright || BigDist < CrayfishFright * 1.6f))
			{
				// A flick of the tail: backwards, fast, a little up, away from whatever came.
				const FVector From = You < YouFright ? PlayerSpot : BigSpot;
				FVector Away = (C.P - From).GetSafeNormal2D();
				if (Away.IsNearlyZero())
				{
					Away = -FRotator(0.f, C.Yaw, 0.f).Vector();
				}
				C.Yaw = static_cast<float>((-Away).Rotation().Yaw); // it faces the danger as it shoots back
				C.Jet = Away * 450.f + FVector(0.f, 0.f, 120.f);
				C.Calm = 4.f;
				C.Wait = 3.f;
			}
			if (C.Jet.IsNearlyZero(5.f) && C.Wait <= 0.f)
			{
				// Potter about close to the den, and back to it.
				if (FVector::Dist2D(C.P, C.Goal) < 10.f)
				{
					const float A = 2.f * PI * SeaNoise::Rand(i + Frame, HerdIndex + 20);
					C.Goal = C.Den + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * 150.f * SeaNoise::Rand(i + Frame, HerdIndex + 21);
					C.Wait = 3.f + 6.f * SeaNoise::Rand(i + Frame, HerdIndex + 22);
				}
				Want = FVector::Dist2D(C.P, C.Goal) > 10.f ? 10.f : 0.f;
			}
			break;
		}
		case EKind::Octopus:
		{
			const bool bYouRush = You < OctopusFright && PlayerSpeed > 150.f;
			if (C.Calm <= 0.f && (bYouRush || BigDist < OctopusFrightBig))
			{
				// Ink, then jet away from it, lifting off the bottom, red.
				Squirt(C.P);
				const FVector From = bYouRush ? PlayerSpot : BigSpot;
				FVector Away = (C.P - From).GetSafeNormal2D();
				if (Away.IsNearlyZero())
				{
					Away = FVector::ForwardVector;
				}
				C.Jet = Away * 650.f + FVector(0.f, 0.f, 160.f);
				C.Yaw = static_cast<float>((-Away).Rotation().Yaw); // an octopus jets mantle first, arms trailing
				C.Calm = 10.f;
				C.Wait = 4.f;
				C.bRed = true;
				break;
			}
			if (!C.Jet.IsNearlyZero(5.f) || C.Wait > 0.f)
			{
				break;
			}
			// Hunt the nearest crab within reach, unless it ate lately.
			int32 PreyHerd = INDEX_NONE, PreyIndex = INDEX_NONE;
			float Best = OctopusHunt;
			if (C.Full <= 0.f)
			{
				for (int32 h = 0; h < Herds.Num(); ++h)
				{
					if (Herds[h].Kind != EKind::Crab)
					{
						continue;
					}
					for (int32 k = 0; k < Herds[h].Crawlers.Num(); ++k)
					{
						const FCrawler& Crab = Herds[h].Crawlers[k];
						const float D = Crab.Gone > 0.f ? 1e9f : FVector::Dist(C.P, Crab.P);
						if (D < Best)
						{
							Best = D;
							PreyHerd = h;
							PreyIndex = k;
						}
					}
				}
			}
			if (PreyHerd != INDEX_NONE)
			{
				FCrawler& Crab = Herds[PreyHerd].Crawlers[PreyIndex];
				C.Goal = Crab.P;
				C.bRed = true;
				Want = Best < 150.f ? 130.f : 40.f; // creeps up, then pounces
				if (Best < 25.f + Crab.Scale * 10.f)
				{
					Crab.Gone = 30.f + 30.f * SeaNoise::Rand(PreyIndex + Frame, PreyHerd);
					C.Full = 40.f + 40.f * SeaNoise::Rand(i + Frame, HerdIndex);
					C.Wait = 6.f; // eating
					Want = 0.f;
				}
			}
			else
			{
				C.bRed = false;
				if (FVector::Dist2D(C.P, C.Goal) < 20.f)
				{
					const float A = 2.f * PI * SeaNoise::Rand(i + Frame, HerdIndex + 30);
					C.Goal = G.Home + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * G.Radius * SeaNoise::Rand(i + Frame, HerdIndex + 31);
					C.Wait = 4.f + 8.f * SeaNoise::Rand(i + Frame, HerdIndex + 32);
				}
				Want = FVector::Dist2D(C.P, C.Goal) > 20.f ? 12.f : 0.f;
			}
			break;
		}
		case EKind::Star:
			if (C.Wait <= 0.f && FVector::Dist2D(C.P, C.Goal) < 3.f)
			{
				const float A = 2.f * PI * SeaNoise::Rand(i + Frame, HerdIndex + 40);
				C.Goal = C.P + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * 40.f;
				C.Wait = 20.f + 40.f * SeaNoise::Rand(i + Frame, HerdIndex + 41);
			}
			Want = FVector::Dist2D(C.P, C.Goal) > 3.f ? 1.5f : 0.f;
			break;
		}

		// Move: walking towards the goal, or riding a jet that dies away.
		if (!C.Jet.IsNearlyZero(5.f))
		{
			C.P += FVector(C.Jet.X, C.Jet.Y, 0.f) * Dt; // the height goes into Lift
			C.Lift = FMath::Max(0.f, C.Lift + C.Jet.Z * Dt);
			C.Jet.Z -= 300.f * Dt;
			C.Jet *= FMath::Max(0.f, 1.f - 1.6f * Dt);
			C.Goal = C.P;
			C.Speed = 0.f;
		}
		else
		{
			C.Jet = FVector::ZeroVector;
			C.Lift = FMath::Max(0.f, C.Lift - 60.f * Dt); // settle back down
			C.Speed = FMath::FInterpTo(C.Speed, Want, Dt, 4.f);
			FVector To = C.Goal - C.P;
			To.Z = 0.f;
			const float Left = To.Size();
			if (Left > 1.f && C.Speed > 0.5f)
			{
				const FVector Dir = To / Left;
				C.P += Dir * FMath::Min(C.Speed * Dt, Left);
				const float Face = static_cast<float>(Dir.Rotation().Yaw) + (bSideways ? 90.f : 0.f);
				C.Yaw = FMath::FixedTurn(C.Yaw, Face, (bSideways ? 360.f : 120.f) * Dt);
			}
		}
		// Stay in the sea's bounds, and on the ground.
		const FBox B = Layout->GetBounds();
		C.P.X = FMath::Clamp(C.P.X, B.Min.X + 100.0, B.Max.X - 100.0);
		C.P.Y = FMath::Clamp(C.P.Y, B.Min.Y + 100.0, B.Max.Y - 100.0);
		const float Ground = Layout->GroundZ(static_cast<float>(C.P.X), static_cast<float>(C.P.Y));
		C.P.Z = FMath::FInterpTo(C.P.Z, Ground, Dt, 8.f);
		if (C.Lift <= 0.f && FMath::Abs(C.P.Z - Ground) > 200.f)
		{
			C.P.Z = Ground; // stepped off a rock
		}
		Draw(H, C, Dt, C.Speed > 2.f || !C.Jet.IsNearlyZero(5.f));
	}
}

void ASeaCrawlers::Draw(FHerd& H, FCrawler& C, float Dt, bool bMoving)
{
	const bool bShow = C.Gone <= 0.f;
	const FVector At = C.P + FVector(0.f, 0.f, C.Lift);
	const FTransform Shown(FRotator(0.f, C.Yaw, 0.f), At, FVector(C.Scale));
	const FTransform Hidden(FRotator::ZeroRotator, At - FVector(0.f, 0.f, 5000.f), FVector(0.001f));
	const float Mid = (H.Group.Size.X + H.Group.Size.Y) * 0.5f;
	// Custom data: 0 beat rate, 1 phase (set once), 2 size of beat.
	float Rate = 0.f, Amp = 0.f;
	switch (H.Kind)
	{
	case EKind::Crab: Rate = bMoving ? 16.f : 0.f; Amp = bMoving ? Mid * 0.12f : 0.f; break;
	case EKind::Crayfish: Rate = 3.f; Amp = Mid * 0.08f; break;
	case EKind::Octopus: Rate = bMoving ? 5.f : 1.5f; Amp = Mid * (bMoving ? 0.1f : 0.05f); break;
	case EKind::Star: break;
	}
	UInstancedStaticMeshComponent* Main = H.Meshes[C.Look];
	const bool bRedNow = H.Kind == EKind::Octopus && C.bRed;
	Main->UpdateInstanceTransform(C.Instance, bShow && !bRedNow ? Shown : Hidden, true, false, true);
	Main->SetCustomDataValue(C.Instance, 0, Rate, false);
	Main->SetCustomDataValue(C.Instance, 2, Amp, false);
	if (H.Kind == EKind::Octopus)
	{
		UInstancedStaticMeshComponent* Red = H.RedMeshes[C.Look];
		Red->UpdateInstanceTransform(C.Instance, bShow && bRedNow ? Shown : Hidden, true, false, true);
		Red->SetCustomDataValue(C.Instance, 0, Rate, false);
		Red->SetCustomDataValue(C.Instance, 2, Amp, false);
	}
}
