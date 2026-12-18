#include "SeaLife.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "SeaMeshAsset.h"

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
		S.Mesh = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Swarm_%02d_%s"), g, *Sp->Id));
		S.Mesh->SetStaticMesh(Mesh);
		S.Mesh->SetMaterial(0, FishMaterial);
		S.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		S.Mesh->NumCustomDataFloats = 3;
		S.Mesh->SetCastShadow(Sp->Look.Length > 30.f || Sp->Body == TEXT("ray"));
		S.Mesh->SetupAttachment(RootComponent);
		S.Mesh->RegisterComponent();
		AddInstanceComponent(S.Mesh);

		const float Size = Sp->Body == TEXT("ray") ? Sp->RaySpan : Sp->Look.Length;
		const float Amp = Sp->Body == TEXT("ray") ? Size * 0.12f : Size * 0.07f;
		for (int32 i = 0; i < G.Count; ++i)
		{
			FFish& F = S.Fish.AddDefaulted_GetRef();
			const float A = 2.f * PI * SeaNoise::Rand(i, g * 31 + 5);
			const float D = G.Radius * 0.5f * FMath::Sqrt(SeaNoise::Rand(i + 77, g * 31 + 5));
			F.P = G.Home + FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, (SeaNoise::Rand(i + 99, g) - 0.5f) * 300.f);
			F.P.Z = FMath::Max(F.P.Z, Layout->GroundZ(F.P.X, F.P.Y) + 120.f);
			F.V = FVector(FMath::Cos(A + 1.5f), FMath::Sin(A + 1.5f), 0.f) * Sp->Speed;
			F.R = F.V.Rotation();
			F.Wander = SeaNoise::Rand(i + 11, g) * 100.f;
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
	HunterSpots.Reset();
	for (const FSwarm& S : Swarms)
	{
		if (S.bHunter)
		{
			for (const FFish& F : S.Fish)
			{
				HunterSpots.Add(F.P);
			}
		}
	}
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
	TArray<FVector> Prey;
	if (S.bHunter)
	{
		for (const FSwarm& O : Swarms)
		{
			if (&O != &S && !O.bHunter && O.Species.Look.Length < Size * 0.6f)
			{
				for (int32 i = 0; i < O.Fish.Num(); i += 3)
				{
					Prey.Add(O.Fish[i].P);
				}
			}
		}
	}

	for (int32 i = 0; i < N; ++i)
	{
		FFish& F = S.Fish[i];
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
			if (j == i)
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
		if (HomeDist > S.Group.Radius)
		{
			Steer += FVector(Home.X, Home.Y, 0.f).GetSafeNormal() * Cruise * 1.5f * FMath::Min((HomeDist - S.Group.Radius) / 500.f + 0.3f, 3.f);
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
			FVector Target = FVector::ZeroVector;
			for (const FVector& P : Prey)
			{
				const float D2 = FVector::DistSquared(P, F.P);
				if (D2 < Best)
				{
					Best = D2;
					Target = P;
				}
			}
			// They hunt in bursts, not all the time.
			const bool bHunting = SeaNoise::Value(FVector3f(Time * 0.05f, i * 1.3f, 0.f), SwarmIndex + 50) > 0.1f;
			if (bHunting && Best < 1500.f * 1500.f)
			{
				Steer += (Target - F.P).GetSafeNormal() * Cruise * 3.f;
				Want = Cruise * 2.f;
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
			// Shy of the player, but not afraid.
			const FVector D = F.P - PlayerSpot;
			const float Shy = FMath::Max(Size * 4.f, 150.f);
			if (D.SizeSquared() < Shy * Shy)
			{
				Steer += D.GetSafeNormal() * Cruise * 3.f;
				Want = FMath::Max(Want, Cruise * 1.6f);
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
