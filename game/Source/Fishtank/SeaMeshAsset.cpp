#include "SeaMeshAsset.h"

#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace SeaMeshAsset
{
	void ToMeshDescription(const FSeaMesh& Mesh, FMeshDescription& Out)
	{
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector4f> Colours = Attributes.GetVertexInstanceColors();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		UVs.SetNumChannels(1);
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();

		Out.ReserveNewVertices(Mesh.Num());
		Out.ReserveNewVertexInstances(Mesh.Num());
		Out.ReserveNewTriangles(Mesh.I.Num() / 3);
		const FPolygonGroupID Group = Out.CreatePolygonGroup();
		SlotNames[Group] = TEXT("Sea");

		TArray<FVertexInstanceID> Instances;
		Instances.Reserve(Mesh.Num());
		for (int32 v = 0; v < Mesh.Num(); ++v)
		{
			const FVertexID Vertex = Out.CreateVertex();
			Positions[Vertex] = Mesh.P[v];
			const FVertexInstanceID Inst = Out.CreateVertexInstance(Vertex);
			const FVector3f N = Mesh.N[v];
			// Any tangent at right angles to the normal: the materials don't use normal maps that care which way.
			const FVector3f T = (FMath::Abs(N.Z) < 0.9f ? FVector3f::CrossProduct(FVector3f::UpVector, N) : FVector3f::CrossProduct(FVector3f::ForwardVector, N)).GetSafeNormal();
			Normals[Inst] = N;
			Tangents[Inst] = T;
			Signs[Inst] = 1.f;
			const FLinearColor& C = Mesh.C[v];
			Colours[Inst] = FVector4f(C.R, C.G, C.B, C.A);
			UVs.Set(Inst, 0, Mesh.UV[v]);
			Instances.Add(Inst);
		}
		for (int32 k = 0; k + 2 < Mesh.I.Num(); k += 3)
		{
			const int32 A = Mesh.I[k], B = Mesh.I[k + 1], C = Mesh.I[k + 2];
			if (A == B || B == C || A == C)
			{
				continue;
			}
			// Unreal draws a triangle from the side (C - A) x (B - A) points to, the opposite of the sea meshes'
			// own convention (see SeaMesh.cpp), so the corners go in reversed.
			const FVertexInstanceID Corners[3] = { Instances[A], Instances[C], Instances[B] };
			Out.CreateTriangle(Group, Corners);
		}
	}

	UStaticMesh* MakeTransient(const FSeaMesh& Mesh, UMaterialInterface* Material, UObject* Outer, bool bCollision)
	{
		FMeshDescription Desc;
		ToMeshDescription(Mesh, Desc);
		UStaticMesh* Static = NewObject<UStaticMesh>(Outer ? Outer : GetTransientPackage(), NAME_None, RF_Transient);
		Static->GetStaticMaterials().Add(FStaticMaterial(Material, TEXT("Sea")));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bCommitMeshDescription = false;
		Params.bFastBuild = true;
		Params.bAllowCpuAccess = bCollision;
		TArray<const FMeshDescription*> Descs = { &Desc };
		Static->BuildFromMeshDescriptions(Descs, Params);
		return Static;
	}

	FString MeshPath(const FString& Name)
	{
		return FString::Printf(TEXT("/Game/Fishtank/Generated/Meshes/SM_%s.SM_%s"), *Name, *Name);
	}

	FString MaterialPath(const FString& Name)
	{
		return FString::Printf(TEXT("/Game/Fishtank/Generated/Materials/%s.%s"), *Name, *Name);
	}

	UStaticMesh* LoadBuiltMesh(const FString& Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *MeshPath(Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	// 0.1.9: which built materials were asked for and whether each was found, for the settings note beside a screenshot.
	static TMap<FString, bool>& MaterialLoads()
	{
		static TMap<FString, bool> Loads;
		return Loads;
	}

	UMaterialInterface* LoadMaterial(const FString& Name)
	{
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *MaterialPath(Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		MaterialLoads().Add(Name, M != nullptr);
		return M ? M : UMaterial::GetDefaultMaterial(MD_Surface);
	}

	FString DescribeMaterialLoads()
	{
		FString Out;
		for (const TPair<FString, bool>& Load : MaterialLoads())
		{
			Out += FString::Printf(TEXT("material.%s=%s\n"), *Load.Key, Load.Value ? TEXT("found") : TEXT("MISSING (plain grey used)"));
		}
		return Out;
	}
}
