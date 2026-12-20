#include "SeaWorld.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "FishtankSettings.h"
#include "SeaLayout.h"
#include "SeaMeshAsset.h"

DEFINE_LOG_CATEGORY_STATIC(LogSeaWorld, Log, All);

ASeaWorld::ASeaWorld()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

UMaterialInterface* ASeaWorld::MaterialFor(uint8 Surface) const
{
	return Materials.IsValidIndex(Surface) ? Materials[Surface].Get() : nullptr;
}

void ASeaWorld::Build(const FSeaLayout& Layout)
{
	// In the order of ESeaSurface.
	Materials = {
		SeaMeshAsset::LoadMaterial(TEXT("M_SeaFloor")),
		SeaMeshAsset::LoadMaterial(TEXT("M_SeaRock")),
		SeaMeshAsset::LoadMaterial(TEXT("M_SeaKelp")),
		SeaMeshAsset::LoadMaterial(TEXT("M_SeaLife")),
		SeaMeshAsset::LoadMaterial(TEXT("M_SeaWreck")),
	};

	const double Start = FPlatformTime::Seconds();
	// 0.3.0: two thirds of the coral are in CoralMore_ pieces (see FSeaLayout::PhoneCoralKeep). A phone leaves them
	// out. They are extras: one missing (a feature so small that the editor made it empty) doesn't mean the editor's
	// build is out of date.
	const bool bPhone = FishtankPhone::IsPhone();
	auto IsExtra = [](const FSeaPiece& Piece) { return Piece.Name.StartsWith(TEXT("CoralMore_")); };
	TArray<FSeaPiece> Names = Layout.BuildPieces(false);
	if (bPhone)
	{
		Names.RemoveAll(IsExtra);
	}
	TArray<UStaticMesh*> Built;
	bAllBuilt = Names.Num() > 0;
	for (const FSeaPiece& Piece : Names)
	{
		UStaticMesh* Mesh = SeaMeshAsset::LoadBuiltMesh(Piece.Name);
		Built.Add(Mesh);
		bAllBuilt &= Mesh != nullptr || IsExtra(Piece);
	}

	auto AddStatic = [this](const FString& Name, UStaticMesh* Mesh, uint8 Surface, bool bCollision)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("SM_%s"), *Name));
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		C->SetMaterial(0, MaterialFor(Surface));
		C->SetCollisionProfileName(bCollision ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		AddInstanceComponent(C);
	};

	if (bAllBuilt)
	{
		for (int32 k = 0; k < Names.Num(); ++k)
		{
			if (Built[k])
			{
				AddStatic(Names[k].Name, Built[k], static_cast<uint8>(Names[k].Surface), Names[k].bCollision);
			}
		}
		UE_LOG(LogSeaWorld, Log, TEXT("Sea placed from %d built meshes in %.2f s"), Names.Num(), FPlatformTime::Seconds() - Start);
		return;
	}

	// Some or all meshes are missing (the editor build hasn't been run since the layout changed): build them here.
	UE_LOG(LogSeaWorld, Warning, TEXT("Built sea meshes are missing or out of date: building the sea while the game starts. Run Tools/build-assets.cmd for the full-quality version."));
	TArray<FSeaPiece> Pieces = Layout.BuildPieces(true);
	if (bPhone)
	{
		Pieces.RemoveAll(IsExtra);
	}
	int32 Index = 0;
	for (const FSeaPiece& Piece : Pieces)
	{
		if (UStaticMesh* Mesh = SeaMeshAsset::LoadBuiltMesh(Piece.Name))
		{
			AddStatic(Piece.Name, Mesh, static_cast<uint8>(Piece.Surface), Piece.bCollision);
			continue;
		}
		UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("PM_%s"), *Piece.Name));
		C->bUseAsyncCooking = true;
		TArray<FVector> V;
		TArray<FVector> N;
		TArray<FVector2D> UV;
		TArray<int32> Tris;
		V.Reserve(Piece.Mesh.Num());
		N.Reserve(Piece.Mesh.Num());
		UV.Reserve(Piece.Mesh.Num());
		for (int32 v = 0; v < Piece.Mesh.Num(); ++v)
		{
			V.Add(FVector(Piece.Mesh.P[v]));
			N.Add(FVector(Piece.Mesh.N[v]));
			UV.Add(FVector2D(Piece.Mesh.UV[v]));
		}
		// Reversed corners, as in SeaMeshAsset::ToMeshDescription: Unreal's front face is the other way round.
		Tris.Reserve(Piece.Mesh.I.Num());
		for (int32 k = 0; k + 2 < Piece.Mesh.I.Num(); k += 3)
		{
			Tris.Append({ Piece.Mesh.I[k], Piece.Mesh.I[k + 2], Piece.Mesh.I[k + 1] });
		}
		C->CreateMeshSection_LinearColor(0, V, Tris, N, UV, Piece.Mesh.C, TArray<FProcMeshTangent>(), Piece.bCollision);
		C->SetMaterial(0, MaterialFor(static_cast<uint8>(Piece.Surface)));
		C->SetCollisionProfileName(Piece.bCollision ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		AddInstanceComponent(C);
		++Index;
	}
	UE_LOG(LogSeaWorld, Log, TEXT("Sea built in the game: %d pieces (%d without editor meshes) in %.2f s"), Pieces.Num(), Index, FPlatformTime::Seconds() - Start);
}
