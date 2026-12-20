#include "SeaLife.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "SeaMeshAsset.h"
#include "FishtankSettings.h"

namespace
{
	/**
	 * 0.3.3: fish further than this (cm) stop being drawn (fading from Start; bigger fish up to 30% further). The
	 * water is about 90% faded at 45 m and 94% at 55 m, so they are gone into the blue by then.
	 */
	constexpr float FishCullStart = 4200.f;
	constexpr float FishCullEnd = 5500.f;
}

ASeaLife::ASeaLife()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ASeaLife::Build(const FSeaLayout& InLayout)
{
	Layout = &InLayout;
	UMaterialInterface* FishMaterial = SeaMeshAsset::LoadMaterial(TEXT("M_SeaFish"));
	TMap<FString, UStaticMesh*> Meshes;

	for (int32 g = 0; g < InLayout.GetGroups().Num(); ++g)
	{
		const FSeaGroup& G = InLayout.GetGroups()[g];
		const FSeaSpecies* Sp = InLayout.FindSpecies(G.Species);
		if (!Sp)
		{
			continue;
		}
		UStaticMesh*& Mesh = Meshes.FindOrAdd(Sp->Id);
		if (!Mesh)
		{
			Mesh = SeaMeshAsset::LoadBuiltMesh(TEXT("Fish_") + Sp->Id);
			if (!Mesh)
			{
				Mesh = SeaMeshAsset::MakeTransient(InLayout.BuildSpecies(*Sp), FishMaterial, this, false);
			}
		}

		FSwarm& S = Swarms.AddDefaulted_GetRef();
		S.Group = G;
		S.Species = *Sp;
		S.bHunter = Sp->Role == TEXT("hunter");
		S.bBottom = Sp->Role == TEXT("bottom");
		S.bTerritorial = Sp->Habit == TEXT("territorial");
		S.bCurious = Sp->Habit == TEXT("curious");
		// Rock a fish of this swarm could reach: within its home range plus 30 m.
		for (int32 o = 0; o < InLayout.GetObstacles().Num(); ++o)
		{
			const FSeaObstacle& O = InLayout.GetObstacles()[o];
			const float Reach = G.Radius + 3000.f + O.Radii.GetMax();
			if (FVector::DistSquared2D(O.Centre, G.Home) < Reach * Reach)
			{
				S.Rocks.Add(o);
			}
		}
		const float Size = Sp->Body == TEXT("ray") ? Sp->RaySpan : Sp->Look.Length;
		S.Mesh = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Swarm_%02d_%s"), g, *Sp->Id));
		S.Mesh->SetStaticMesh(Mesh);
		S.Mesh->SetMaterial(0, FishMaterial);
		S.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		S.Mesh->NumCustomDataFloats = 3;
		// 0.3.3: below quality level 2, no fish casts a shadow: a moving fish's shadow has to be drawn again every
		// frame wherever it falls (about 0.5 to 1 ms with the big schools in view).
		S.Mesh->SetCastShadow((Sp->Look.Length > 30.f || Sp->Body == TEXT("ray")) && FishtankQuality::Level() >= 2);
		// 0.3.3: fish fade out past FishCullStart and stop being drawn past FishCullEnd (a phone's are nearer): the
		// water hides almost everything beyond about 50 m anyway, and every fish was drawn however far off, each
		// about a thousand triangles, three times a frame (depth, colour and motion). With the big schools across the
		// bay that was millions of triangles for fish no one could see: expected about 1 to 2 ms on the PC.
		const float CullScale = FishtankPhone::IsPhone() ? 0.7f : 1.f;
		const float Big = FMath::Clamp(Size / 100.f, 0.f, 1.f);
		S.Mesh->SetCullDistances(FMath::RoundToInt(FishCullStart * CullScale * (1.f + 0.3f * Big)), FMath::RoundToInt(FishCullEnd * CullScale * (1.f + 0.3f * Big)));
		S.Mesh->SetupAttachment(RootComponent);
		S.Mesh->RegisterComponent();
		AddInstanceComponent(S.Mesh);

		const float Amp = Sp->Body == TEXT("ray") ? Size * 0.12f : Size * 0.07f;
		// 0.2.7: a quarter of the fish on a phone (FishtankPhone::Thin).
		const int32 Make = FishtankPhone::Thin(G.Count, 4);
		for (int32 i = 0; i < Make; ++i)
		{
			FFish& F = S.Fish.AddDefaulted_GetRef();
			const float A = 2.f * PI * SeaNoise::Rand(i, g * 31 + 5);
			const float D = G.Radius * 0.5f * FMath::Sqrt(SeaNoise::Rand(i + 77, g * 31 + 5));
			F.P = G.Home + FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, (SeaNoise::Rand(i + 99, g) - 0.5f) * 300.f);
			F.P.Z = FMath::Max(F.P.Z, Layout->GroundZ(F.P.X, F.P.Y) + 120.f);
			F.V = FVector(FMath::Cos(A + 1.5f), FMath::Sin(A + 1.5f), 0.f) * Sp->Speed;
			F.R = F.V.Rotation();
			F.Wander = SeaNoise::Rand(i + 11, g) * 100.f;
			F.Spot = FVector(F.P.X, F.P.Y, Layout->GroundZ(F.P.X, F.P.Y) + 120.f);
			const int32 I = S.Mesh->AddInstance(FTransform(F.R, F.P, FVector(0.9f + 0.2f * SeaNoise::Rand(i + 3, g))), true);
			S.Mesh->SetCustomDataValue(I, 0, Sp->WiggleRate * (0.85f + 0.3f * SeaNoise::Rand(i + 5, g)), false);
			S.Mesh->SetCustomDataValue(I, 1, 2.f * PI * SeaNoise::Rand(i + 6, g), false);
			S.Mesh->SetCustomDataValue(I, 2, Amp, false);
		}
		S.Mesh->MarkRenderStateDirty();
	}

	// Marine snow: specks drifting in the water around the camera.
	Snow = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Snow"));
	FSeaMesh Speck = SeaShapes::Rock(FVector3f(0.5f, 0.5f, 0.5f), 3, 0.2f, 1);
	Snow->SetStaticMesh(SeaMeshAsset::MakeTransient(Speck, nullptr, this, false));
	Snow->SetMaterial(0, SeaMeshAsset::LoadMaterial(TEXT("M_SeaSnow")));
	Snow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Snow->SetCastShadow(false);
	Snow->SetupAttachment(RootComponent);
	Snow->RegisterComponent();
	AddInstanceComponent(Snow);
	for (int32 i = 0; i < 900; ++i)
	{
		const FVector P((SeaNoise::Rand(i, 1) - 0.5f) * 3000.f, (SeaNoise::Rand(i, 2) - 0.5f) * 3000.f, (SeaNoise::Rand(i, 3) - 0.5f) * 3000.f);
		SnowSpots.Add(P);
		Snow->AddInstance(FTransform(FRotator::ZeroRotator, P, FVector(0.6f + 1.2f * SeaNoise::Rand(i, 4))), true);
	}
}

int32 ASeaLife::CountFish() const
{
	int32 N = 0;
	for (const FSwarm& S : Swarms)
	{
		N += S.Fish.Num();
	}
	return N;
}

void ASeaLife::GetMapSpots(TArray<FVector>& OutSchools, TArray<FVector>& OutSharks) const
{
	OutSchools.Reset();
	OutSharks.Reset();
	for (const FSwarm& S : Swarms)
	{
		const bool bShark = IsShark(S.Species);
		FVector Sum = FVector::ZeroVector;
		int32 Here = 0;
		for (const FFish& F : S.Fish)
		{
			if (F.Gone > 0.f)
			{
				continue; // eaten, and not back yet
			}
			if (bShark)
			{
				OutSharks.Add(F.P);
			}
			else
			{
				Sum += F.P;
				++Here;
			}
		}
		if (Here > 0)
		{
			OutSchools.Add(Sum / Here);
		}
	}
}

bool ASeaLife::IsShark(const FSeaSpecies& Species)
{
	// FString::Contains ignores case unless told otherwise, so "Reef shark" and "reef_shark" both count.
	return Species.Id.Contains(TEXT("shark")) || Species.Name.Contains(TEXT("shark"));
}

void ASeaLife::Tick(float Dt)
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
	// 0.2.3: how fast you're swimming. Fast through the fish scatters them, and gets the big hunters' attention.
	if (LastPlayerSpot.X < 1e8 && Dt > 0.f)
	{
		const float Now = FVector::Dist(PlayerSpot, LastPlayerSpot) / Dt;
		PlayerSpeed = Now > 3000.f ? PlayerSpeed : FMath::Lerp(PlayerSpeed, Now, 0.2f); // ignore a teleport
	}
	LastPlayerSpot = PlayerSpot;
	PlayerExcite = PlayerSpeed > 400.f ? 6.f : FMath::Max(0.f, PlayerExcite - Dt);

	// 0.2.3: about one fish in eight is visible to the territorial fish, and the ones charging are visible to all.
	Wanderers.Reset();
	ChaseSpots.Reset();
	for (int32 k = 0; k < Swarms.Num(); ++k)
	{
		const FSwarm& S = Swarms[k];
		for (int32 i = 0; i < S.Fish.Num(); ++i)
		{
			const FFish& F = S.Fish[i];
			if (F.Gone > 0.f)
			{
				continue;
			}
			if (S.bTerritorial)
			{
				if (F.FoeTime > 0.f)
				{
					ChaseSpots.Add(F.P);
				}
			}
			else if ((i + k) % 8 == 0)
			{
				Wanderers.Add({ F.P, k, i });
			}
		}
	}
	HunterSpots.Reset();
	BigHunterSpots.Reset();
	for (const FSwarm& S : Swarms)
	{
		if (S.bHunter)
		{
			const bool bBig = S.Species.Look.Length >= 100.f;
			for (const FFish& F : S.Fish)
			{
				HunterSpots.Add(F.P);
				if (bBig && F.Gone <= 0.f)
				{
					BigHunterSpots.Add(F.P);
				}
			}
		}
	}
	const float Now = GetWorld()->GetTimeSeconds();
	RecentCatches.RemoveAll([Now](const FVector4& C) { return Now - C.W > 20.0; });
	for (int32 k = 0; k < Swarms.Num(); ++k)
	{
		StepSwarm(Swarms[k], Dt, k);
	}
	StepSnow(Dt);
}

void ASeaLife::StepSwarm(FSwarm& S, float Dt, int32 SwarmIndex)
{
	const FSeaSpecies& Sp = S.Species;
	const float Size = Sp.Body == TEXT("ray") ? Sp.RaySpan : Sp.Look.Length;
	const float Near = FMath::Max(Size * 6.f, 150.f);
	const float Apart = FMath::Max(Size * 1.4f, 25.f);
	const float Cruise = Sp.Speed;
	const float Time = GetWorld()->GetTimeSeconds();
	const int32 N = S.Fish.Num();
	S.Transforms.SetNum(N);

	// Hunters pick prey: the nearest small fish of any other swarm within reach.
	TArray<FSeen> Prey;
	if (S.bHunter)
	{
		for (int32 k = 0; k < Swarms.Num(); ++k)
		{
			const FSwarm& O = Swarms[k];
			if (&O != &S && !O.bHunter && O.Species.Look.Length < Size * 0.6f)
			{
				for (int32 i = (Frame + k) % 3; i < O.Fish.Num(); i += 3)
				{
					if (O.Fish[i].Gone <= 0.f)
					{
						Prey.Add({ O.Fish[i].P, k, i });
					}
				}
			}
		}
	}
	const bool bPlayerFast = PlayerSpeed > 400.f;

	for (int32 i = 0; i < N; ++i)
	{
		FFish& F = S.Fish[i];
		// 0.2.3: an eaten fish is gone for a while, then a new one turns up out of sight.
		if (F.Gone > 0.f)
		{
			F.Gone -= Dt;
			if (F.Gone <= 0.f)
			{
				Respawn(S, i, SwarmIndex);
			}
			S.Transforms[i] = FTransform(F.R, F.P, FVector(0.001f));
			continue;
		}
		F.Full = FMath::Max(0.f, F.Full - Dt);
		FVector Steer = FVector::ZeroVector;
		float Want = Cruise;

		// The flock: keep apart, line up, stay together.
		FVector Sep = FVector::ZeroVector, Align = FVector::ZeroVector, Centre = FVector::ZeroVector;
		int32 Count = 0;
		// 0.2.1: big schools look at about 48 others each frame (a different set each frame), so the work grows
		// with the number of fish, not with its square.
		const int32 Stride = FMath::Max(1, N / 48);
		for (int32 j = (i + Frame) % Stride; j < N; j += Stride)
		{
			if (j == i || S.Fish[j].Gone > 0.f)
			{
				continue;
			}
			const FVector D = S.Fish[j].P - F.P;
			const float D2 = D.SizeSquared();
			if (D2 < Near * Near)
			{
				Align += S.Fish[j].V;
				Centre += S.Fish[j].P;
				++Count;
				if (D2 < Apart * Apart)
				{
					Sep -= D / FMath::Max(D2, 1.f) * Apart;
				}
			}
		}
		if (Count > 0)
		{
			Steer += Sep * 2.5f;
			Steer += (Align / Count - F.V) * 0.6f * Sp.Schooling;
			Steer += (Centre / Count - F.P) * 0.25f * Sp.Schooling;
		}

		// Wander a little, each fish its own way.
		F.Wander += Dt * 0.7f;
		Steer += FVector(SeaNoise::Value(FVector3f(F.Wander, i * 0.37f, 1.f), SwarmIndex), SeaNoise::Value(FVector3f(F.Wander, i * 0.37f, 7.f), SwarmIndex), 0.35f * SeaNoise::Value(FVector3f(F.Wander, i * 0.37f, 13.f), SwarmIndex)) * Cruise * 0.6f;

		// Home: drift back if strayed too far.
		const FVector Home = S.Group.Home - F.P;
		const float HomeDist = FVector(Home.X, Home.Y, 0.f).Size();
		// 0.2.3: a curious fish following you strays further, but not forever.
		const float HomeReach = S.Group.Radius * (F.Mood > 0.f ? 2.5f : 1.f);
		if (F.Mood > 0.f && HomeDist > S.Group.Radius * 3.f)
		{
			F.Mood = -(30.f + 30.f * SeaNoise::Rand(i + Frame, SwarmIndex + 3));
		}
		if (S.bTerritorial)
		{
			// Territorial fish keep to their own spot rather than the group's home.
			const FVector ToSpot = F.Spot - F.P;
			if (ToSpot.Size() > 300.f)
			{
				Steer += ToSpot.GetSafeNormal() * Cruise * 2.f;
			}
		}
		else if (HomeDist > HomeReach)
		{
			Steer += FVector(Home.X, Home.Y, 0.f).GetSafeNormal() * Cruise * 1.5f * FMath::Min((HomeDist - HomeReach) / 500.f + 0.3f, 3.f);
		}

		// Depth: between its own depths, off the floor, under the surface.
		const float Ground = (Frame + i) % 4 == 0 || S.bBottom ? Layout->GroundZ(F.P.X, F.P.Y) : Layout->SeabedZ(F.P.X, F.P.Y);
		const float Floor = Ground + (S.bBottom ? 40.f : 120.f);
		const float Top = FMath::Min(-S.Group.MinDepth, -60.f);
		const float Bottom = FMath::Max(-S.Group.MaxDepth, Floor);
		if (F.P.Z < Bottom)
		{
			Steer.Z += (Bottom - F.P.Z) * 2.f;
		}
		if (F.P.Z > Top)
		{
			Steer.Z -= (F.P.Z - Top) * 2.f;
		}
		if (S.bBottom)
		{
			Steer.Z += (Floor + 40.f - F.P.Z) * 0.8f;
		}

		// Rock: swing round it (checked a quarter of the fish each frame).
		if ((Frame + i) % 4 == 0)
		{
			for (const int32 o : S.Rocks)
			{
				const FSeaObstacle& O = Layout->GetObstacles()[o];
				const FVector D = F.P - O.Centre;
				const float R = O.Radii.GetMax() * 1.1f + Size;
				if (D.SizeSquared() < R * R)
				{
					const FVector Out = D.GetSafeNormal();
					Steer += Out * Cruise * 4.f;
				}
			}
		}

		// Predators and prey.
		if (S.bHunter && Prey.Num())
		{
			float Best = 1500.f * 1500.f;
			const FSeen* Target = nullptr;
			for (const FSeen& P : Prey)
			{
				const float D2 = FVector::DistSquared(P.P, F.P);
				if (D2 < Best)
				{
					Best = D2;
					Target = &P;
				}
			}
			// They hunt in bursts, not all the time, and not straight after a meal.
			const bool bHunting = F.Full <= 0.f && SeaNoise::Value(FVector3f(Time * 0.05f, i * 1.3f, 0.f), SwarmIndex + 50) > 0.1f;
			if (bHunting && Target)
			{
				Steer += (Target->P - F.P).GetSafeNormal() * Cruise * 3.f;
				Want = Cruise * 2.f;
				// 0.2.3: close enough to catch it. The fish is gone; a new one turns up later, out of sight.
				const float Reach = Size * 0.5f + 25.f;
				if (Best < Reach * Reach)
				{
					FFish& Caught = Swarms[Target->Swarm].Fish[Target->Fish];
					Caught.Gone = 25.f + 20.f * SeaNoise::Rand(Target->Fish + Frame, Target->Swarm);
					F.Full = 30.f + 30.f * SeaNoise::Rand(i + Frame, SwarmIndex);
					RecentCatches.Add(FVector4(Caught.P, Time));
				}
			}
			// 0.2.3: swim fast near a big hunter and some come for a close look, then turn away.
			else if (Size >= 100.f && PlayerExcite > 0.f && SeaNoise::Rand(i, SwarmIndex + 7) < 0.5f)
			{
				const FVector ToYou = PlayerSpot - F.P;
				const float Dist = ToYou.Size();
				if (Dist < 2000.f)
				{
					Steer += ToYou.GetSafeNormal() * Cruise * (Dist > 300.f ? 3.f : -4.f);
					Want = Cruise * 1.8f;
				}
			}
		}
		else if (!S.bHunter)
		{
			const float Fear = FMath::Max(Size * 15.f, 500.f);
			for (const FVector& H : HunterSpots)
			{
				const FVector D = F.P - H;
				const float D2 = D.SizeSquared();
				if (D2 < Fear * Fear)
				{
					Steer += D.GetSafeNormal() * Cruise * 6.f * (1.f - FMath::Sqrt(D2) / Fear);
					Want = Cruise * 2.6f;
				}
			}
			// 0.2.3: out of the way of a territorial fish that's charging.
			if (!S.bTerritorial)
			{
				for (const FVector& C : ChaseSpots)
				{
					const FVector D = F.P - C;
					const float D2 = D.SizeSquared();
					if (D2 < 300.f * 300.f)
					{
						Steer += D.GetSafeNormal() * Cruise * 5.f;
						Want = FMath::Max(Want, Cruise * 2.2f);
					}
				}
			}
			const FVector D = F.P - PlayerSpot;
			const float YouDist = D.Size();
			// 0.2.3: curious fish come and swim with you for a while, then lose interest.
			if (S.bCurious)
			{
				if (F.Mood < 0.f)
				{
					F.Mood = FMath::Min(0.f, F.Mood + Dt);
				}
				else if (F.Mood == 0.f && !bPlayerFast && YouDist < 800.f && SeaNoise::Rand(i + Frame, SwarmIndex + 11) < Dt * 0.2f)
				{
					F.Mood = 10.f + 15.f * SeaNoise::Rand(i + Frame, SwarmIndex + 13);
				}
				else if (F.Mood > 0.f)
				{
					F.Mood -= Dt;
					if (F.Mood <= 0.f || bPlayerFast)
					{
						F.Mood = -(30.f + 30.f * SeaNoise::Rand(i + Frame, SwarmIndex + 17));
					}
				}
			}
			if (F.Mood > 0.f)
			{
				// Each one keeps its own place beside you, about two metres off.
				const float A = 2.f * PI * SeaNoise::Rand(i, SwarmIndex + 19);
				const FVector Beside = PlayerSpot + FVector(FMath::Cos(A), FMath::Sin(A), 0.3f * FMath::Sin(A * 2.f)) * (150.f + Size * 2.f);
				const FVector ToBeside = Beside - F.P;
				Steer += ToBeside.GetSafeNormal() * Cruise * FMath::Min(ToBeside.Size() / 100.f, 4.f);
				Want = FMath::Max(Want, FMath::Clamp(PlayerSpeed * 0.9f, Cruise, Cruise * 2.5f));
			}
			// 0.2.3: swim fast and the fish near you burst apart. Otherwise they're shy, but not afraid.
			else if (bPlayerFast)
			{
				const float Scatter = FMath::Max(Size * 10.f, 700.f);
				if (YouDist < Scatter)
				{
					Steer += D.GetSafeNormal() * Cruise * 7.f * (1.f - YouDist / Scatter + 0.3f);
					Want = FMath::Max(Want, Cruise * 2.6f);
				}
			}
			else
			{
				const float Shy = FMath::Max(Size * 4.f, 150.f);
				if (YouDist < Shy)
				{
					Steer += D.GetSafeNormal() * Cruise * 3.f;
					Want = FMath::Max(Want, Cruise * 1.6f);
				}
			}

			// 0.2.3: territorial fish see off fish, and you, that come near their spot.
			if (S.bTerritorial)
			{
				if (F.FoeTime > 0.f)
				{
					F.FoeTime -= Dt;
					if (FVector::Dist(F.P, F.Spot) > 700.f)
					{
						F.FoeTime = 0.f;
					}
					else
					{
						Steer += (F.Foe - F.P).GetSafeNormal() * Cruise * 4.f;
						Want = FMath::Max(Want, Cruise * 2.8f);
					}
				}
				else if ((Frame + i) % 4 == 0)
				{
					float Best = 400.f * 400.f;
					bool bFound = false;
					if (FVector::DistSquared(PlayerSpot, F.Spot) < 500.f * 500.f)
					{
						F.Foe = PlayerSpot;
						bFound = true;
						Best = 0.f;
					}
					for (const FSeen& W : Wanderers)
					{
						const float D2 = FVector::DistSquared(W.P, F.Spot);
						if (W.Swarm != SwarmIndex && D2 < Best)
						{
							Best = D2;
							F.Foe = W.P;
							bFound = true;
						}
					}
					if (bFound)
					{
						F.FoeTime = 2.5f;
					}
				}
			}
		}

		// Move, keeping to a natural speed.
		F.V += Steer * Dt;
		float Speed = F.V.Size();
		const float Min = Want * 0.45f, Max = Want * 1.15f;
		if (Speed > Max)
		{
			F.V *= Max / Speed;
		}
		else if (Speed < Min)
		{
			F.V = (Speed > 1.f ? F.V / Speed : F.R.Vector()) * Min;
		}
		// Fish don't swim straight up and down.
		F.V.Z = FMath::Clamp(F.V.Z, -F.V.Size2D() * 0.8f - 10.f, F.V.Size2D() * 0.8f + 10.f);
		F.P += F.V * Dt;

		const FRotator Head = F.V.Rotation();
		F.R = FMath::RInterpTo(F.R, FRotator(FMath::Clamp(Head.Pitch, -45.f, 45.f), Head.Yaw, 0.f), Dt, 4.f);
		const float Lean = FMath::Clamp(FMath::FindDeltaAngleDegrees(F.R.Yaw, Head.Yaw) * -1.5f, -40.f, 40.f);
		S.Transforms[i] = FTransform(FRotator(F.R.Pitch, F.R.Yaw, Lean), F.P, S.Mesh->GetInstanceCount() > i ? FVector(0.9f + 0.2f * SeaNoise::Rand(i + 3, SwarmIndex)) : FVector::OneVector);
	}
	S.Mesh->BatchUpdateInstancesTransforms(0, S.Transforms, true, true, false);
}

void ASeaLife::Respawn(FSwarm& S, int32 i, int32 SwarmIndex)
{
	// A new fish in its group's home, out of your sight (over 30 m away) if there's room; otherwise wait.
	FFish& F = S.Fish[i];
	for (int32 Try = 0; Try < 6; ++Try)
	{
		const float A = 2.f * PI * SeaNoise::Rand(i + Frame * 7 + Try, SwarmIndex + 23);
		const float D = S.Group.Radius * 0.8f * FMath::Sqrt(SeaNoise::Rand(i + Frame * 5 + Try, SwarmIndex + 29));
		FVector P = S.Group.Home + FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, 0.f);
		P.Z = FMath::Clamp(-0.5f * (S.Group.MinDepth + S.Group.MaxDepth), Layout->GroundZ(P.X, P.Y) + 120.f, -60.f);
		if (FVector::DistSquared(P, PlayerSpot) > 3000.f * 3000.f)
		{
			F.P = P;
			F.V = FVector(FMath::Cos(A + 1.5f), FMath::Sin(A + 1.5f), 0.f) * S.Species.Speed;
			F.R = F.V.Rotation();
			F.Mood = 0.f;
			F.FoeTime = 0.f;
			return;
		}
	}
	F.Gone = 5.f;
}

void ASeaLife::StepSnow(float Dt)
{
	if (!Snow)
	{
		return;
	}
	APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Eye = Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
	const float Half = 1500.f;
	TArray<FTransform> T;
	T.SetNum(SnowSpots.Num());
	for (int32 i = 0; i < SnowSpots.Num(); ++i)
	{
		FVector& P = SnowSpots[i];
		// Slowly sinking, nudged by a gentle current.
		P += FVector(6.f, 3.f, -4.f - 4.f * SeaNoise::Rand(i, 9)) * Dt;
		// Keep a box of specks round the eye: a speck that falls out one side comes back the other.
		FVector Rel = P - Eye;
		for (int32 a = 0; a < 3; ++a)
		{
			if (Rel[a] > Half) { P[a] -= 2.f * Half; }
			if (Rel[a] < -Half) { P[a] += 2.f * Half; }
		}
		// None above the surface.
		const float Scale = P.Z < -10.f ? 0.6f + 1.2f * SeaNoise::Rand(i, 4) : 0.f;
		T[i] = FTransform(FRotator::ZeroRotator, P, FVector(Scale));
	}
	Snow->BatchUpdateInstancesTransforms(0, T, true, true, false);
}
