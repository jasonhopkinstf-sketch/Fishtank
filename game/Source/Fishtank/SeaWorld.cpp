#include "SeaWorld.h"

#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ProceduralMeshComponent.h"
#include "FishtankSettings.h"
#include "SeaLayout.h"
#include "SeaMeshAsset.h"

DEFINE_LOG_CATEGORY_STATIC(LogSeaWorld, Log, All);

namespace
{
	/** Where Megascans and Fab put what they add to a project (both kept out of git, see .gitignore). */
	const TCHAR* const ScanRoots[] = { TEXT("/Game/Megascans"), TEXT("/Game/Fab") };
	/** Words in an asset's path that mark it as reef life the cove can use. */
	const TCHAR* const ScanWords[] = { TEXT("coral"), TEXT("sponge"), TEXT("anemone"), TEXT("seafan"), TEXT("sea_fan") };
	/** How many scanned pieces a PC places; a phone places a third (FishtankPhone::Thin). 0.3.1: 600, in clumps. */
	constexpr int32 ScanCount = 600;
	/** 0.3.1: scanned pieces smaller than this across (cm) cast no shadow and stop being drawn past ScanCull. */
	constexpr float ScanShadowSize = 100.f;
	constexpr int32 ScanCull = 7000;
	/** 0.3.1: a phone stops drawing coral at this share of a PC's distance. */
	constexpr float PhoneCullScale = 0.7f;
	/**
	 * 0.3.4: and small coral (no shadow) at this share (was PhoneCullScale): the phone now draws all the small coral
	 * near you (FSeaLayout::PhoneNearCoral), and makes up for it by dropping the far small pieces sooner.
	 */
	constexpr float PhoneSmallCullScale = 0.6f;
	/** At most this many different scanned meshes, so a big pack doesn't load everything it has. */
	constexpr int32 MaxScanMeshes = 32;

	/** A material setting's name without spaces or underscores, in lower case: "Albedo Tint" is "albedotint". */
	FString Plain(const FName& Name)
	{
		return Name.ToString().Replace(TEXT(" "), TEXT("")).Replace(TEXT("_"), TEXT("")).ToLower();
	}

	/**
	 * A brighter, richer copy of a scanned material, if it has a tint, brightness or saturation setting (Megascans
	 * materials usually have an albedo tint); otherwise null, and the mesh keeps its own material.
	 */
	UMaterialInstanceDynamic* Brightened(UMaterialInterface* Base, UObject* Outer)
	{
		if (!Base)
		{
			return nullptr;
		}
		TArray<FMaterialParameterInfo> Vectors, Scalars;
		TArray<FGuid> Ids;
		Base->GetAllVectorParameterInfo(Vectors, Ids);
		Ids.Reset();
		Base->GetAllScalarParameterInfo(Scalars, Ids);
		static const TCHAR* const Tints[] = { TEXT("albedotint"), TEXT("tint"), TEXT("basecolortint"), TEXT("colortint"), TEXT("diffusetint") };
		static const TCHAR* const Boosts[] = { TEXT("albedobrightness"), TEXT("brightness"), TEXT("albedosaturation"), TEXT("saturation") };
		TArray<FName> TintNames, BoostNames;
		for (const FMaterialParameterInfo& P : Vectors)
		{
			for (const TCHAR* T : Tints)
			{
				if (Plain(P.Name) == T)
				{
					TintNames.Add(P.Name);
				}
			}
		}
		for (const FMaterialParameterInfo& P : Scalars)
		{
			for (const TCHAR* B : Boosts)
			{
				if (Plain(P.Name) == B)
				{
					BoostNames.Add(P.Name);
				}
			}
		}
		if (TintNames.Num() == 0 && BoostNames.Num() == 0)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, Outer);
		if (!Mid)
		{
			return nullptr;
		}
		for (const FName& Name : TintNames)
		{
			const FLinearColor Was = Mid->K2_GetVectorParameterValue(Name);
			Mid->SetVectorParameterValue(Name, FLinearColor(Was.R * 1.3f, Was.G * 1.3f, Was.B * 1.3f, Was.A));
		}
		for (const FName& Name : BoostNames)
		{
			Mid->SetScalarParameterValue(Name, Mid->K2_GetScalarParameterValue(Name) * 1.25f);
		}
		return Mid;
	}
}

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
		SeaMeshAsset::LoadMaterial(TEXT("M_SeaCoral")),
	};

	const double Start = FPlatformTime::Seconds();
	// 0.3.0: two thirds of the coral are in ...More_ pieces (see FSeaLayout::PhoneCoralKeep). A phone leaves them
	// out. 0.3.1: coral pieces are optional: one missing (a cell that came out empty in the editor's build) doesn't
	// mean the editor's build is out of date.
	const bool bPhone = FishtankPhone::IsPhone();
	auto IsExtra = [](const FSeaPiece& Piece) { return Piece.bOptional; };
	// 0.3.4: phone extras of small coral stay, drawn only near (PhoneNearCull); the rest are left out on a phone.
	auto IsPhoneExtra = [](const FSeaPiece& Piece) { return Piece.bPhoneExtra && Piece.PhoneNearCull <= 0.f; };
	TArray<FSeaPiece> Names = Layout.BuildPieces(false);
	if (bPhone)
	{
		Names.RemoveAll(IsPhoneExtra);
	}
	TArray<UStaticMesh*> Built;
	bAllBuilt = Names.Num() > 0;
	for (const FSeaPiece& Piece : Names)
	{
		UStaticMesh* Mesh = SeaMeshAsset::LoadBuiltMesh(Piece.Name);
		Built.Add(Mesh);
		bAllBuilt &= Mesh != nullptr || IsExtra(Piece);
	}

	// 0.3.1: small and swaying coral casts no shadow, and coral far off stops being drawn (sooner on a phone).
	// 0.3.3: below quality level 2, kelp casts no shadow: it sways, so its shadow has to be drawn again every frame
	// wherever it falls (about 0.5 to 1.5 ms with a kelp bed in view; nothing at the start view).
	const bool bSwayShadows = FishtankQuality::Level() >= 2;
	auto Dress = [bPhone, bSwayShadows](UPrimitiveComponent* C, const FSeaPiece& Piece)
	{
		C->SetCastShadow(Piece.bShadow && (bSwayShadows || Piece.Surface != ESeaSurface::Kelp));
		if (bPhone && Piece.bPhoneExtra && Piece.PhoneNearCull > 0.f)
		{
			C->SetCullDistance(Piece.PhoneNearCull);
		}
		else if (Piece.CullDistance > 0.f)
		{
			C->SetCullDistance(Piece.CullDistance * (bPhone ? (Piece.bShadow ? PhoneCullScale : PhoneSmallCullScale) : 1.f));
		}
	};
	auto AddStatic = [this, &Dress](const FSeaPiece& Piece, UStaticMesh* Mesh)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("SM_%s"), *Piece.Name));
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		C->SetMaterial(0, MaterialFor(static_cast<uint8>(Piece.Surface)));
		C->SetCollisionProfileName(Piece.bCollision ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		Dress(C, Piece);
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
				AddStatic(Names[k], Built[k]);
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
		Pieces.RemoveAll(IsPhoneExtra);
	}
	int32 Index = 0;
	for (const FSeaPiece& Piece : Pieces)
	{
		if (UStaticMesh* Mesh = SeaMeshAsset::LoadBuiltMesh(Piece.Name))
		{
			AddStatic(Piece, Mesh);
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
		Dress(C, Piece);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		AddInstanceComponent(C);
		++Index;
	}
	UE_LOG(LogSeaWorld, Log, TEXT("Sea built in the game: %d pieces (%d without editor meshes) in %.2f s"), Pieces.Num(), Index, FPlatformTime::Seconds() - Start);
}

int32 ASeaWorld::AddScannedCoral(const FSeaLayout& Layout)
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
#if WITH_EDITOR
	// In the editor the registry may still be finding assets as the game starts: look in these folders now, if they
	// exist. (A packaged game's registry is complete from the start.)
	if (GIsEditor)
	{
		TArray<FString> Scan;
		for (const TCHAR* Root : ScanRoots)
		{
			if (FPaths::DirectoryExists(FPaths::Combine(FPaths::ProjectContentDir(), FString(Root).RightChop(6))))
			{
				Scan.Add(Root);
			}
		}
		if (Scan.Num() > 0)
		{
			Registry.ScanPathsSynchronous(Scan);
		}
	}
#endif
	FARFilter Filter;
	for (const TCHAR* Root : ScanRoots)
	{
		Filter.PackagePaths.Add(FName(Root));
	}
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
	TArray<FAssetData> Found;
	Registry.GetAssets(Filter, Found);

	struct FScan { UStaticMesh* Mesh; FBoxSphereBounds Bounds; };
	TArray<FScan> Scans;
	for (const FAssetData& Asset : Found)
	{
		const FString Path = Asset.PackageName.ToString();
		bool bReef = false;
		for (const TCHAR* Word : ScanWords)
		{
			bReef |= Path.Contains(Word);
		}
		if (!bReef)
		{
			continue;
		}
		UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset());
		if (!Mesh)
		{
			continue;
		}
		// Leave out anything too small to see or too big for one piece of reef (a scanned slab of reef, say).
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		const float Half = Bounds.BoxExtent.GetMax();
		if (Half < 3.f || Half > 400.f)
		{
			continue;
		}
		Scans.Add({ Mesh, Bounds });
		if (Scans.Num() >= MaxScanMeshes)
		{
			break;
		}
	}
	if (Scans.Num() == 0)
	{
		UE_LOG(LogSeaWorld, Log, TEXT("No Megascans or Fab coral in the project: the reef uses its own coral only"));
		return 0;
	}

	const bool bPhone = FishtankPhone::IsPhone();
	const TArray<FVector> Spots = Layout.CoralSpots(FishtankPhone::Thin(ScanCount, FSeaLayout::PhoneCoralKeep), 4241);
	TArray<UInstancedStaticMeshComponent*> Parts;
	for (int32 k = 0; k < Scans.Num(); ++k)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("SM_Scan_%02d"), k));
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Scans[k].Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// 0.3.1: only big scanned pieces cast shadows (none on a phone), and small ones stop being drawn far off.
		const bool bSmall = 2.f * Scans[k].Bounds.BoxExtent.GetMax() < ScanShadowSize;
		C->SetCastShadow(!bPhone && !bSmall);
		if (bSmall)
		{
			const int32 Cull = bPhone ? FMath::RoundToInt(ScanCull * PhoneCullScale) : ScanCull;
			C->SetCullDistances(Cull * 3 / 4, Cull);
		}
		for (int32 m = 0; m < Scans[k].Mesh->GetStaticMaterials().Num(); ++m)
		{
			if (UMaterialInstanceDynamic* Mid = Brightened(Scans[k].Mesh->GetMaterial(m), this))
			{
				C->SetMaterial(m, Mid);
			}
		}
		Parts.Add(C);
	}
	int32 Placed = 0;
	for (int32 i = 0; i < Spots.Num(); ++i)
	{
		const int32 k = FMath::Min(static_cast<int32>(SeaNoise::Rand(i, 4242) * Scans.Num()), Scans.Num() - 1);
		const FBoxSphereBounds& B = Scans[k].Bounds;
		// About its own size, but never more than 2.5 m across.
		float Scale = FMath::Min(FMath::Lerp(0.8f, 1.3f, SeaNoise::Rand(i, 4243)), 125.f / FMath::Max(static_cast<float>(B.BoxExtent.GetMax()), 1.f));
		// 0.3.1: nothing reaches within 60 cm of the surface (rock tops can be 1.2 m down).
		const float Room = -60.f - static_cast<float>(Spots[i].Z);
		if (Room < 20.f)
		{
			continue;
		}
		Scale = FMath::Min(Scale, Room / FMath::Max(2.f * static_cast<float>(B.BoxExtent.Z) * 0.88f, 1.f));
		const float Height = 2.f * B.BoxExtent.Z * Scale;
		// Its lowest point a little into the ground, so no edge hangs in the water.
		const float Z = Spots[i].Z - (B.Origin.Z - B.BoxExtent.Z) * Scale - 0.12f * Height;
		const FRotator Turn(0.f, 360.f * SeaNoise::Rand(i, 4244), 0.f);
		Parts[k]->AddInstance(FTransform(Turn, FVector(Spots[i].X, Spots[i].Y, Z), FVector(Scale)));
		++Placed;
	}
	for (UInstancedStaticMeshComponent* C : Parts)
	{
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		AddInstanceComponent(C);
	}
	UE_LOG(LogSeaWorld, Log, TEXT("Placed %d pieces of scanned coral from %d meshes"), Placed, Scans.Num());
	return Placed;
}
