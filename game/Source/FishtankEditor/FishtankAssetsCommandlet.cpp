#include "FishtankAssetsCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "SeaLayout.h"
#include "SeaMeshAsset.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogFishtankAssets, Log, All);

namespace
{
	const TCHAR* MaterialDir = TEXT("/Game/Fishtank/Generated/Materials");
	const TCHAR* MeshDir = TEXT("/Game/Fishtank/Generated/Meshes");

	/** An input of an HLSL node: its name and what feeds it. Made with FPin(...), not bare braces, which TPair's explicit constructor refuses. */
	using FPin = TPair<FString, UMaterialExpression*>;

	bool SaveAsset(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bOk = UPackage::SavePackage(Package, Asset, *File, Args);
		if (!bOk)
		{
			UE_LOG(LogFishtankAssets, Error, TEXT("Couldn't save %s"), *File);
		}
		return bOk;
	}

	/** A material with this name, emptied to be built again (or new). */
	UMaterial* FreshMaterial(const FString& Name)
	{
		const FString PackageName = FString::Printf(TEXT("%s/%s"), MaterialDir, *Name);
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		UMaterial* M = FindObject<UMaterial>(Package, *Name);
		if (M)
		{
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
		}
		else
		{
			M = NewObject<UMaterial>(Package, *Name, RF_Public | RF_Standalone);
			FAssetRegistryModule::AssetCreated(M);
		}
		M->MaterialDomain = MD_Surface;
		M->BlendMode = BLEND_Opaque;
		M->SetShadingModel(MSM_DefaultLit);
		M->TwoSided = false;
		M->bTangentSpaceNormal = false;
		M->bUsedWithNanite = true;
		M->bUsedWithInstancedStaticMeshes = false;
		M->bIsSky = false;
		return M;
	}

	template <typename T>
	T* Node(UMaterial* M, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(M, T::StaticClass(), X, Y));
	}

	UMaterialExpressionWorldPosition* WorldPos(UMaterial* M, bool bForMotion)
	{
		UMaterialExpressionWorldPosition* P = Node<UMaterialExpressionWorldPosition>(M, -900, 0);
		// For movement (world position offset) it must not include its own offset.
		P->WorldPositionShaderOffset = bForMotion ? WPT_ExcludeAllShaderOffsets : WPT_Default;
		return P;
	}

	/** An HLSL node: Inputs are (name, expression); extra outputs are (name, type). */
	UMaterialExpressionCustom* Custom(UMaterial* M, const FString& Code, ECustomMaterialOutputType Type, const TArray<TPair<FString, UMaterialExpression*>>& Inputs, const TArray<TPair<FString, ECustomMaterialOutputType>>& Extra = {}, int32 Y = 0)
	{
		UMaterialExpressionCustom* C = Node<UMaterialExpressionCustom>(M, -400, Y);
		C->Code = Code;
		C->OutputType = Type;
		C->Inputs.Reset();
		for (const TPair<FString, UMaterialExpression*>& In : Inputs)
		{
			FCustomInput& Slot = C->Inputs.AddDefaulted_GetRef();
			Slot.InputName = FName(*In.Key);
		}
		C->AdditionalOutputs.Reset();
		for (const TPair<FString, ECustomMaterialOutputType>& Out : Extra)
		{
			FCustomOutput& Slot = C->AdditionalOutputs.AddDefaulted_GetRef();
			Slot.OutputName = FName(*Out.Key);
			Slot.OutputType = Out.Value;
		}
		C->PostEditChange();
		for (const TPair<FString, UMaterialExpression*>& In : Inputs)
		{
			UMaterialEditingLibrary::ConnectMaterialExpressions(In.Value, TEXT(""), C, In.Key);
		}
		return C;
	}

	UMaterialExpressionConstant* Const(UMaterial* M, float V, int32 Y)
	{
		UMaterialExpressionConstant* C = Node<UMaterialExpressionConstant>(M, -200, Y);
		C->R = V;
		return C;
	}

	void Finish(UMaterial* M)
	{
		UMaterialEditingLibrary::LayoutMaterialExpressions(M);
		UMaterialEditingLibrary::RecompileMaterial(M);
		M->PostEditChange();
		SaveAsset(M);
	}

	// Shared bits of HLSL: cheap smooth patterns from sines, so no textures are needed yet.
	const TCHAR* RockCode = TEXT(R"(
float3 p = Pos / 100.0;
// Two octaves of value noise on a grid turned off the world axes (as the floor). 0.2.1 used products of sines,
// which the 0.2.2 close-up tests showed as a regular diamond checker on the reef.
float3x3 turn = float3x3(0.8, 0.36, -0.48, -0.6, 0.48, -0.64, 0.0, 0.8, 0.6);
float3 pr = mul(turn, p);
float nz[2];
[unroll] for (int o = 0; o < 2; o++)
{
	float3 q = (o == 0 ? pr * 1.4 : mul(turn, pr) * 4.3) + (o == 0 ? float3(3.1, 7.7, 1.9) : float3(11.3, 2.9, 6.1));
	float3 i = floor(q);
	float3 f = frac(q);
	f = f * f * (3.0 - 2.0 * f);
	float v = 0.0;
	[unroll] for (int k = 0; k < 8; k++)
	{
		float3 c = float3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
		float h = frac(sin(dot(i + c, float3(127.1, 311.7, 74.7))) * 43758.5453);
		float3 w = lerp(1.0 - f, f, c);
		v += h * w.x * w.y * w.z;
	}
	nz[o] = v;
}
float t = saturate(0.7 * nz[0] + 0.3 * nz[1]);
float3 c = lerp(float3(0.13, 0.12, 0.11), float3(0.33, 0.3, 0.26), t);
float up = saturate(Nrm.z);
float patch = saturate((0.5 + 0.5 * sin(p.x * 0.9 + cos(p.y * 1.1) * 2.0) * sin(p.y * 0.7 + p.z * 0.5)) * 1.6 - 0.3);
float shallow = saturate((p.z + 22.0) / 14.0);
float3 coralline = float3(0.6, 0.25, 0.42);
float3 turf = float3(0.2, 0.3, 0.1);
float3 grow = lerp(coralline, turf, shallow * 0.7);
c = lerp(c, grow, up * up * patch * 0.85);
Rough = 0.82 - 0.12 * up;
return c;
)");

	// The floor's pattern is smooth 3D value noise: square cells and regular sine products showed as a
	// checkerboard, worst where the drop-off wall stretches them.
	const TCHAR* FloorCode = TEXT(R"(
float3 p = Pos / 100.0;
// Value noise lines up with its grid, which reads as blocks on a big wall. Turn the grid off the world axes,
// and further again for the finer octave.
float3x3 turn = float3x3(0.8, 0.36, -0.48, -0.6, 0.48, -0.64, 0.0, 0.8, 0.6);
float3 pr = mul(turn, p);
float nz[2];
[unroll] for (int o = 0; o < 2; o++)
{
	float3 q = (o == 0 ? pr * 0.9 : mul(turn, pr) * 3.1) + (o == 0 ? float3(0.0, 0.0, 0.0) : float3(17.3, 5.1, 9.7));
	float3 i = floor(q);
	float3 f = frac(q);
	f = f * f * (3.0 - 2.0 * f);
	float v = 0.0;
	[unroll] for (int k = 0; k < 8; k++)
	{
		float3 c = float3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
		float h = frac(sin(dot(i + c, float3(127.1, 311.7, 74.7))) * 43758.5453);
		float3 w = lerp(1.0 - f, f, c);
		v += h * w.x * w.y * w.z;
	}
	nz[o] = v;
}
float n = 0.65 * nz[0] + 0.35 * nz[1];
// Ripples: crests about 0.9 m apart running across the bay, bent by the noise. They fade out from 20 m to
// 45 m away, before one ripple gets down to a few pixels and starts to shimmer.
float phase = p.y * 7.0 + sin(p.x * 1.3) * 2.0 + nz[0] * 3.0;
float fade = saturate((45.0 - length(Rel) / 100.0) / 25.0);
float ripple = sin(phase) * fade;
// Damp sand is mid-bright, not white: the old 0.5 to 0.68 washed out under the sun and the caustics.
float3 sand = lerp(float3(0.34, 0.3, 0.22), float3(0.58, 0.53, 0.4), saturate(0.5 + ripple * 0.3 + (n - 0.5) * 0.4 + (nz[1] - 0.5) * 0.2));
// A gentle ramp: a steep one showed the noise's turned grid as a diamond checker up close (0.2.2 tests).
float3 rock = lerp(float3(0.13, 0.12, 0.11), float3(0.32, 0.29, 0.25), smoothstep(0.05, 0.95, n));
rock = lerp(rock, float3(0.5, 0.26, 0.4), saturate(Nrm.z) * 0.3 * smoothstep(0.3, 0.8, nz[1]));
// Noise along the edge where sand meets rock, so it isn't a straight hard line.
float s = smoothstep(0.2, 0.8, Sand.r + (n - 0.5) * 0.3);
Rough = lerp(0.8, 0.95, s);
// The ripples' slope (about 2.5 cm high), so they catch the light and not only change colour. World space.
float2 g = cos(phase) * fade * float2(2.6 * cos(p.x * 1.3), 7.0) * 0.025;
N = normalize(Nrm - float3(g, 0.0) * s);
return lerp(rock, sand, s);
)");

	const TCHAR* WreckCode = TEXT(R"(
float3 p = Pos / 100.0;
float grain = 0.5 + 0.5 * sin(p.x * 9.0 + sin(p.y * 3.0 + p.z * 2.0) * 1.5);
float3 wood = lerp(float3(0.09, 0.07, 0.05), float3(0.2, 0.15, 0.1), grain);
float up = saturate(Nrm.z);
float patch = saturate(0.5 + 0.5 * sin(p.x * 1.3 + p.y * 0.7) * sin(p.z * 1.9 - p.x * 0.4));
wood = lerp(wood, float3(0.26, 0.32, 0.13), up * patch * 0.75);
wood = lerp(wood, float3(0.5, 0.26, 0.4), (1.0 - up) * patch * 0.25);
Rough = 0.9;
return wood;
)");

	const TCHAR* KelpSwayCode = TEXT(R"(
float h = UV.y;
float ph = UV.x * 6.2832;
float3 o = float3(sin(Time * 0.6 + ph + Pos.x / 400.0), 0.6 * cos(Time * 0.45 + ph + Pos.y / 500.0), 0.0);
return o * h * h * 60.0;
)");

	const TCHAR* LifeSwayCode = TEXT(R"(
float ph = UV.x * 6.2832;
float3 o = float3(sin(Time * 1.3 + ph + Pos.x / 50.0), cos(Time * 1.1 + ph + Pos.y / 60.0), 0.0);
return o * UV.y * 6.0;
)");

	const TCHAR* FishWiggleCode = TEXT(R"(
float isRay = step(0.5, UV.x);
float t = Time * Rate + Phase;
float u = UV.y;
float fish = sin(t - u * 3.2) * u * u * Amp;
float ray = sin(t * 0.5 - u * 1.5) * u * u * Amp;
return float3(0.0, fish * (1.0 - isRay), ray * isRay);
)");

	const TCHAR* SurfaceCode = TEXT(R"(
float2 p = Pos.xy / 100.0;
float w = sin(p.x * 0.7 + Time * 0.8) * sin(p.y * 0.9 - Time * 0.6) + 0.5 * sin(p.x * 2.3 - p.y * 1.7 + Time * 1.4);
float b = 0.5 + 0.25 * w;
return float3(0.3, 0.7, 0.8) * (1.5 + 2.0 * b);
)");

	const TCHAR* CausticsCode = TEXT(R"(
float3 p = Pos / 100.0;
float t = Time;
float2 q = p.xy * 0.9;
float c1 = sin(q.x * 3.1 + sin(q.y * 2.3 + t * 0.9) * 1.7 + t * 0.6);
float c2 = sin(q.y * 3.7 + sin(q.x * 2.9 - t * 0.7) * 1.9 - t * 0.5);
float c3 = sin((q.x + q.y) * 2.6 + sin(q.x * 1.7 + t) * 1.3 + t * 0.8);
float c = 1.0 - abs(c1 + c2 + c3) / 3.0;
c = pow(saturate(c), 6.0);
float depth = max(-p.z, 0.0);
float fade = exp(-depth / 24.0);
float caus = c * 1.6 * saturate(1.0 - depth / 35.0);
return (0.55 + caus) * fade;
)");

	const TCHAR* DomeCode = TEXT(R"(
float3 d = normalize(Pos);
float up = d.z;
float3 deep = float3(0.004, 0.025, 0.035);
float3 shallow = float3(0.12, 0.45, 0.55);
float3 c = lerp(deep, shallow, saturate(up * 0.8 + 0.35));
c += float3(0.6, 0.9, 1.0) * pow(saturate(up), 12.0) * 3.0;
return c;
)");

	/** A lit material painted by an HLSL pattern of world position and normal, with a "Rough" output. */
	UMaterial* PatternMaterial(const FString& Name, const TCHAR* Code, bool bTwoSided, const TCHAR* SandInput)
	{
		UMaterial* M = FreshMaterial(Name);
		M->TwoSided = bTwoSided;
		TArray<TPair<FString, UMaterialExpression*>> In = { FPin(TEXT("Pos"), WorldPos(M, false)), FPin(TEXT("Nrm"), Node<UMaterialExpressionVertexNormalWS>(M, -900, 200)) };
		TArray<TPair<FString, ECustomMaterialOutputType>> Out;
		Out.Emplace(TEXT("Rough"), CMOT_Float1);
		if (SandInput)
		{
			// The floor's vertex colour: red is how sandy it is. Where the camera is from here, for fading the ripples with distance.
			In.Add(FPin(SandInput, Node<UMaterialExpressionVertexColor>(M, -900, 400)));
			UMaterialExpressionWorldPosition* Rel = Node<UMaterialExpressionWorldPosition>(M, -900, 500);
			Rel->WorldPositionShaderOffset = WPT_CameraRelative;
			In.Add(FPin(TEXT("Rel"), Rel));
			// The floor also bends its normal for the sand ripples, in world space.
			Out.Emplace(TEXT("N"), CMOT_Float3);
			M->bTangentSpaceNormal = false;
		}
		UMaterialExpressionCustom* C = Custom(M, Code, CMOT_Float3, In, Out);
		UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT("Rough"), MP_Roughness);
		if (SandInput)
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT("N"), MP_Normal);
		}
		return M;
	}

	/** A lit material coloured by vertex colour, swaying by an HLSL offset of (Time, UV, Pos). */
	UMaterial* PaintedMaterial(const FString& Name, const TCHAR* SwayCode, float Roughness)
	{
		UMaterial* M = FreshMaterial(Name);
		M->TwoSided = true;
		UMaterialEditingLibrary::ConnectMaterialProperty(Node<UMaterialExpressionVertexColor>(M, -400, -200), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, Roughness, 0), TEXT(""), MP_Roughness);
		if (SwayCode)
		{
			UMaterialExpressionCustom* Sway = Custom(M, SwayCode, CMOT_Float3,
				{ FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 300)), FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 400)), FPin(TEXT("Pos"), WorldPos(M, true)) }, {}, 300);
			UMaterialEditingLibrary::ConnectMaterialProperty(Sway, TEXT(""), MP_WorldPositionOffset);
		}
		return M;
	}

	TMap<ESeaSurface, UMaterial*> BuildMaterials()
	{
		TMap<ESeaSurface, UMaterial*> Out;
		{
			UMaterial* M = PatternMaterial(TEXT("M_SeaFloor"), FloorCode, false, TEXT("Sand"));
			Finish(M);
			Out.Add(ESeaSurface::Floor, M);
		}
		{
			UMaterial* M = PatternMaterial(TEXT("M_SeaRock"), RockCode, false, nullptr);
			Finish(M);
			Out.Add(ESeaSurface::Rock, M);
		}
		{
			UMaterial* M = PatternMaterial(TEXT("M_SeaWreck"), WreckCode, true, nullptr);
			Finish(M);
			Out.Add(ESeaSurface::Wreck, M);
		}
		{
			UMaterial* M = PaintedMaterial(TEXT("M_SeaKelp"), KelpSwayCode, 0.55f);
			Finish(M);
			Out.Add(ESeaSurface::Kelp, M);
		}
		{
			UMaterial* M = PaintedMaterial(TEXT("M_SeaLife"), LifeSwayCode, 0.6f);
			Finish(M);
			Out.Add(ESeaSurface::Life, M);
		}
		{
			// Fish: painted by vertex colour, tails beating by per-fish data (0 beat rate, 1 phase, 2 size of beat).
			UMaterial* M = PaintedMaterial(TEXT("M_SeaFish"), nullptr, 0.5f);
			M->bUsedWithInstancedStaticMeshes = true;
			M->bUsedWithNanite = false;
			UMaterialExpressionPerInstanceCustomData* Rate = Node<UMaterialExpressionPerInstanceCustomData>(M, -900, 500);
			Rate->DataIndex = 0;
			UMaterialExpressionPerInstanceCustomData* Phase = Node<UMaterialExpressionPerInstanceCustomData>(M, -900, 600);
			Phase->DataIndex = 1;
			UMaterialExpressionPerInstanceCustomData* Amp = Node<UMaterialExpressionPerInstanceCustomData>(M, -900, 700);
			Amp->DataIndex = 2;
			UMaterialExpressionCustom* Wiggle = Custom(M, FishWiggleCode, CMOT_Float3,
				{ FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 300)), FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 400)), FPin(TEXT("Rate"), Rate), FPin(TEXT("Phase"), Phase), FPin(TEXT("Amp"), Amp) }, {}, 300);
			UMaterialExpressionTransform* ToWorld = Node<UMaterialExpressionTransform>(M, -150, 300);
			ToWorld->TransformSourceType = TRANSFORMSOURCE_Local;
			ToWorld->TransformType = TRANSFORM_World;
			UMaterialEditingLibrary::ConnectMaterialExpressions(Wiggle, TEXT(""), ToWorld, TEXT(""));
			UMaterialEditingLibrary::ConnectMaterialProperty(ToWorld, TEXT(""), MP_WorldPositionOffset);
			// Less sheen, so the fish's own colours show in bright water.
			UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, 0.35f, 100), TEXT(""), MP_Specular);
			Finish(M);
		}
		{
			UMaterial* M = FreshMaterial(TEXT("M_SeaSurface"));
			M->BlendMode = BLEND_Translucent;
			M->SetShadingModel(MSM_Unlit);
			M->TwoSided = true;
			M->bUsedWithNanite = false;
			UMaterialExpressionCustom* C = Custom(M, SurfaceCode, CMOT_Float3, { FPin(TEXT("Pos"), WorldPos(M, false)), FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 300)) });
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_EmissiveColor);
			UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, 0.85f, 200), TEXT(""), MP_Opacity);
			Finish(M);
		}
		{
			UMaterial* M = FreshMaterial(TEXT("M_SeaCaustics"));
			M->MaterialDomain = MD_LightFunction;
			M->bUsedWithNanite = false;
			UMaterialExpressionCustom* C = Custom(M, CausticsCode, CMOT_Float3, { FPin(TEXT("Pos"), WorldPos(M, false)), FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 300)) });
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_EmissiveColor);
			Finish(M);
		}
		{
			UMaterial* M = FreshMaterial(TEXT("M_SeaDome"));
			M->SetShadingModel(MSM_Unlit);
			M->bIsSky = true;
			M->bUsedWithNanite = false;
			UMaterialExpressionCustom* C = Custom(M, DomeCode, CMOT_Float3, { FPin(TEXT("Pos"), WorldPos(M, false)) });
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_EmissiveColor);
			Finish(M);
		}
		{
			UMaterial* M = FreshMaterial(TEXT("M_SeaSnow"));
			M->BlendMode = BLEND_Additive;
			M->SetShadingModel(MSM_Unlit);
			M->bUsedWithInstancedStaticMeshes = true;
			M->bUsedWithNanite = false;
			UMaterialExpressionCustom* C = Custom(M, TEXT("return float3(0.25, 0.32, 0.32);"), CMOT_Float3, {});
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_EmissiveColor);
			Finish(M);
		}
		return Out;
	}

	/** Saves a sea mesh as a static mesh asset (replacing any older one of the same name). */
	bool SaveMesh(const FString& Name, const FSeaMesh& Mesh, UMaterialInterface* Material, bool bCollision, bool bNanite)
	{
		const FString AssetName = TEXT("SM_") + Name;
		const FString PackageName = FString::Printf(TEXT("%s/%s"), MeshDir, *AssetName);
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		UStaticMesh* SM = FindObject<UStaticMesh>(Package, *AssetName);
		if (!SM)
		{
			SM = NewObject<UStaticMesh>(Package, *AssetName, RF_Public | RF_Standalone);
			FAssetRegistryModule::AssetCreated(SM);
		}
		SM->SetNumSourceModels(1);
		FStaticMeshSourceModel& Src = SM->GetSourceModel(0);
		Src.BuildSettings.bRecomputeNormals = false;
		Src.BuildSettings.bRecomputeTangents = true;
		Src.BuildSettings.bGenerateLightmapUVs = false;
		Src.BuildSettings.bBuildReversedIndexBuffer = false;
		Src.BuildSettings.DistanceFieldResolutionScale = bNanite ? 1.f : 0.f;
		FMeshDescription* Desc = SM->CreateMeshDescription(0);
		SeaMeshAsset::ToMeshDescription(Mesh, *Desc);
		SM->CommitMeshDescription(0);
		SM->GetStaticMaterials().Reset();
		SM->GetStaticMaterials().Add(FStaticMaterial(Material, TEXT("Sea"), TEXT("Sea")));
		SM->NaniteSettings.bEnabled = bNanite;
		SM->CreateBodySetup();
		SM->GetBodySetup()->CollisionTraceFlag = bCollision ? CTF_UseComplexAsSimple : CTF_UseDefault;
		if (!bCollision)
		{
			SM->GetBodySetup()->DefaultInstance.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		SM->Build(true);
		SM->PostEditChange();
		return SaveAsset(SM);
	}
}

UFishtankAssetsCommandlet::UFishtankAssetsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UFishtankAssetsCommandlet::Main(const FString& Params)
{
	FSeaLayout Layout;
	FString Why;
	if (!Layout.LoadDefault(Why))
	{
		UE_LOG(LogFishtankAssets, Error, TEXT("%s"), *Why);
		return 1;
	}

	UE_LOG(LogFishtankAssets, Display, TEXT("Building materials"));
	const TMap<ESeaSurface, UMaterial*> Materials = BuildMaterials();

	UE_LOG(LogFishtankAssets, Display, TEXT("Building the sea from %s"), *FSeaLayout::DefaultPath());
	const double Start = FPlatformTime::Seconds();
	int32 Failed = 0;
	const TArray<FSeaPiece> Pieces = Layout.BuildPieces(true);
	for (const FSeaPiece& Piece : Pieces)
	{
		UMaterial* const* M = Materials.Find(Piece.Surface);
		UE_LOG(LogFishtankAssets, Display, TEXT("  %s: %d triangles"), *Piece.Name, Piece.Mesh.I.Num() / 3);
		Failed += SaveMesh(Piece.Name, Piece.Mesh, M ? *M : nullptr, Piece.bCollision, true) ? 0 : 1;
	}

	UMaterialInterface* FishMaterial = SeaMeshAsset::LoadMaterial(TEXT("M_SeaFish"));
	for (const FSeaSpecies& Sp : Layout.GetSpecies())
	{
		Failed += SaveMesh(TEXT("Fish_") + Sp.Id, Layout.BuildSpecies(Sp), FishMaterial, false, false) ? 0 : 1;
	}
	UE_LOG(LogFishtankAssets, Display, TEXT("Built %d sea pieces and %d species in %.1f s, %d failed"), Pieces.Num(), Layout.GetSpecies().Num(), FPlatformTime::Seconds() - Start, Failed);
	return Failed == 0 ? 0 : 1;
}
