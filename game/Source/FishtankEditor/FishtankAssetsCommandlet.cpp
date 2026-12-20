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
#include "HeroFish.h"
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
// 0.3.0: the reef's rock is mostly covered in growth, as on a healthy reef, so it no longer reads as bare grey-green
// stone. Warm stone shows only in the gaps.
float3 c = lerp(float3(0.2, 0.15, 0.14), float3(0.42, 0.34, 0.3), t);
float up = saturate(Nrm.z * 0.5 + 0.5);
float depth = max(-p.z, 0.0);
float shallow = saturate((30.0 - depth) / 20.0);
// Coralline crust, pink to purple (bluer purple deeper down), over most of the faces that look up or out.
float crustMask = smoothstep(0.45, 0.7, nz[1] * 0.6 + nz[0] * 0.4 + up * 0.35);
float3 crust = lerp(float3(0.95, 0.35, 0.6), float3(0.62, 0.3, 0.88), smoothstep(0.35, 0.65, nz[0]));
crust = lerp(lerp(crust, float3(0.5, 0.3, 0.9), 0.4), crust, shallow);
// Lime turf on the tops in the shallows, orange to lemon encrusting sponge in patches on the sides.
float turfMask = smoothstep(0.55, 0.75, nz[1]) * shallow * saturate(Nrm.z);
float3 turf = float3(0.45, 0.7, 0.2);
float spongeMask = smoothstep(0.66, 0.8, nz[0]) * (1.0 - 0.5 * up);
float3 sponge = lerp(float3(1.0, 0.5, 0.12), float3(1.0, 0.85, 0.2), saturate(nz[1] * 1.5 - 0.25));
c = lerp(c, crust, crustMask * 0.9);
c = lerp(c, turf, turfMask * 0.8);
c = lerp(c, sponge, spongeMask * 0.85);
Rough = 0.85 - 0.2 * crustMask;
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
// 0.3.0: a little warmer and paler, for the bright shallows of the art spec.
float3 sand = lerp(float3(0.37, 0.33, 0.24), float3(0.62, 0.57, 0.43), saturate(0.5 + ripple * 0.3 + (n - 0.5) * 0.4 + (nz[1] - 0.5) * 0.2));
// A gentle ramp: a steep one showed the noise's turned grid as a diamond checker up close (0.2.2 tests).
// 0.3.0: warmer stone, mostly crusted in pink to purple coralline growth, as on the reef's rocks.
float3 rock = lerp(float3(0.2, 0.15, 0.14), float3(0.4, 0.32, 0.28), smoothstep(0.05, 0.95, n));
float3 crust = lerp(float3(0.92, 0.36, 0.6), float3(0.58, 0.3, 0.85), smoothstep(0.35, 0.65, nz[0]));
rock = lerp(rock, crust, 0.75 * smoothstep(0.4, 0.75, nz[1] + 0.2 * saturate(Nrm.z)));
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
// 0.3.0: brighter growth: lime turf on top, pink coralline and orange sponge on the sides.
wood = lerp(wood, float3(0.4, 0.58, 0.18), up * patch * 0.75);
wood = lerp(wood, float3(0.88, 0.36, 0.6), (1.0 - up) * patch * 0.45);
float blot = smoothstep(0.75, 0.9, 0.5 + 0.5 * sin(p.x * 3.1 + p.z * 2.3) * sin(p.y * 2.7 - p.x * 1.3));
wood = lerp(wood, float3(1.0, 0.55, 0.15), blot * (1.0 - up) * 0.7);
Rough = 0.9;
return wood;
)");

	const TCHAR* KelpSwayCode = TEXT(R"(
float h = UV.y;
float ph = UV.x * 6.2832;
float3 o = float3(sin(Time * 0.6 + ph + Pos.x / 400.0), 0.6 * cos(Time * 0.45 + ph + Pos.y / 500.0), 0.0);
return o * h * h * 60.0;
)");

	// 0.3.0: coral, sponges and anemones are painted richer and brighter than their vertex colours, and deeper
	// down their brighter parts glow a little, as real coral fluoresces green, orange and red against the blue.
	// Outputs: base colour, and Glow.
	const TCHAR* LifeColourCode = TEXT(R"(
float3 c = Col.rgb;
float grey = dot(c, float3(0.3, 0.59, 0.11));
c = saturate(lerp(grey.xxx, c, 1.35) * 1.12);
float depth = max(-Pos.z / 100.0, 0.0);
float bright = saturate((max(c.r, max(c.g, c.b)) - 0.5) * 2.0);
Glow = c * bright * (0.04 + 0.3 * smoothstep(8.0, 30.0, depth));
return c;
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

	// 0.3.0: a brighter, bluer surface seen from below, with a glint where the sun shines through.
	const TCHAR* SurfaceCode = TEXT(R"(
float2 p = Pos.xy / 100.0;
float w = sin(p.x * 0.7 + Time * 0.8) * sin(p.y * 0.9 - Time * 0.6) + 0.5 * sin(p.x * 2.3 - p.y * 1.7 + Time * 1.4);
float b = 0.5 + 0.25 * w;
float glint = pow(saturate(0.5 + 0.5 * sin(p.x * 3.7 + Time * 1.9) * sin(p.y * 4.1 - Time * 1.6)), 8.0);
return float3(0.35, 0.74, 1.0) * (1.6 + 2.2 * b) + float3(1.0, 0.98, 0.9) * glint * 2.0;
)");

	// The sun's light function: moving caustics on the sand and reef, and broad bands of brighter light. 0.3.0: each
	// point is traced back up to the surface along the sun (pitch -62, yaw 70 in FishtankGameMode::SpawnWater), so in
	// the volumetric fog the pattern runs along the light and draws slanting shafts, and on the bottom it is the
	// caustic net. A light function is stored at 0 to 1, so the bright lines reach 1 and the light between them is
	// dimmer (the sun is brighter to make up for it), which gives the caustics more contrast than 0.2.x's.
	const TCHAR* CausticsCode = TEXT(R"(
float3 p = Pos / 100.0;
float t = Time;
float2 s = p.xy + p.z * float2(0.182, 0.5);
float depth = max(-p.z, 0.0);
// Two caustic nets of different sizes drifting different ways.
float2 q = s * 0.9;
float c1 = sin(q.x * 3.1 + sin(q.y * 2.3 + t * 0.9) * 1.7 + t * 0.6);
float c2 = sin(q.y * 3.7 + sin(q.x * 2.9 - t * 0.7) * 1.9 - t * 0.5);
float c3 = sin((q.x + q.y) * 2.6 + sin(q.x * 1.7 + t) * 1.3 + t * 0.8);
float ca = pow(saturate(1.0 - abs(c1 + c2 + c3) / 3.0), 6.0);
float2 r = s * 1.7 + float2(4.3, 1.7);
float d1 = sin(r.x * 2.7 - sin(r.y * 3.1 - t * 1.1) * 1.5 - t * 0.7);
float d2 = sin(r.y * 3.3 + sin(r.x * 2.2 + t * 0.8) * 1.6 + t * 0.6);
float d3 = sin((r.x - r.y) * 2.4 + sin(r.y * 1.9 - t) * 1.2 - t * 0.9);
float cb = pow(saturate(1.0 - abs(d1 + d2 + d3) / 3.0), 7.0);
// Sharp in the shallows, softer and weaker deeper down, gone below about 45 m.
float caus = saturate((ca * 1.7 + cb * 1.1) * saturate(1.0 - depth / 45.0) * lerp(1.0, 0.55, saturate(depth / 30.0)));
// Broad, slow bands of light from the swell overhead, several metres across: the shafts in the water.
float2 sw = s * 0.16;
float band = sin(sw.x * 2.3 + sin(sw.y * 1.3 + t * 0.15) * 2.0 + t * 0.11) * sin(sw.y * 1.9 - sin(sw.x * 1.1 - t * 0.12) * 2.0 - t * 0.09);
float shafts = 0.8 + 0.35 * smoothstep(-0.1, 0.8, band);
// Light from above fades with depth, more gently than in real water (art spec).
float fade = exp(-depth / 38.0);
return (0.38 + 0.62 * caus) * shafts * fade;
)");

	// The water all round, that the sky light sees. 0.3.0: deep blue rather than teal, with the bright window of sky
	// overhead and the sun's glow in it (the direction towards the sun set in FishtankGameMode::SpawnWater).
	const TCHAR* DomeCode = TEXT(R"(
float3 d = normalize(Pos);
float up = d.z;
float3 deep = float3(0.002, 0.018, 0.06);
float3 shallow = float3(0.07, 0.36, 0.78);
float3 c = lerp(deep, shallow, saturate(up * 0.8 + 0.35));
c += float3(0.6, 0.9, 1.0) * pow(saturate(up), 10.0) * 3.0;
float3 toSun = float3(-0.161, -0.441, 0.883);
c += float3(1.0, 0.95, 0.85) * pow(saturate(dot(d, toSun)), 40.0) * 4.0;
return c;
)");

	// The detail test fish (HeroFish.h). Painted from the body's side-view UVs: a deep blue to teal body covered in a
	// maze of orange lines edged in dark blue (warped noise contours), a warm face, a pale belly, rows of scales in the
	// normal and the sheen, and a glossy eye with a bright ring. Outputs: base colour, and Rough, N (tangent space),
	// Spec and Glow.
	const TCHAR* HeroBodyCode = TEXT(R"(
float2 uv = UV;
float u = uv.x, v = uv.y;
// Two soft noises (3 octaves each, written out: no functions in a Custom node). They only bend the pattern a little,
// so the lines stay ordered like a real fish's, not marbled.
float2 q = float2(u * 4.0, v * 2.0);
float n1 = 0, n2 = 0, amp = 0.5;
float2 p = q;
for (int o = 0; o < 3; o++) {
  float2 i = floor(p); float2 f = frac(p); f = f * f * (3 - 2 * f);
  float a = frac(sin(dot(i, float2(127.1, 311.7))) * 43758.5453);
  float b = frac(sin(dot(i + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
  float c = frac(sin(dot(i + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
  float d = frac(sin(dot(i + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
  n1 += amp * lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y); p = p * 2.03 + 17.1; amp *= 0.5;
}
p = q + float2(5.2, 1.3); amp = 0.5;
for (int o2 = 0; o2 < 3; o2++) {
  float2 i = floor(p); float2 f = frac(p); f = f * f * (3 - 2 * f);
  float a = frac(sin(dot(i, float2(269.5, 183.3))) * 43758.5453);
  float b = frac(sin(dot(i + float2(1, 0), float2(269.5, 183.3))) * 43758.5453);
  float c = frac(sin(dot(i + float2(0, 1), float2(269.5, 183.3))) * 43758.5453);
  float d = frac(sin(dot(i + float2(1, 1), float2(269.5, 183.3))) * 43758.5453);
  n2 += amp * lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y); p = p * 2.01 + 9.7; amp *= 0.5;
}
// Ordered wavy lines that sweep down and back across the flank, bent gently by the noise, thinner toward the tail.
float k = v * 7.5 - u * 3.2 + 0.55 * sin(u * 10.0 + v * 4.0 + n2 * 2.5) + 0.9 * n1;
float dl = abs(frac(k) - 0.5);
float w = lerp(0.11, 0.07, u);
float ml = 1 - smoothstep(w, w + 0.035, dl);
float edge = (1 - smoothstep(w + 0.035, w + 0.075, dl)) - ml;
float3 deep = float3(0.02, 0.16, 0.75), teal = float3(0.0, 0.62, 0.72);
float3 col = lerp(deep, teal, saturate(v * 0.9 + n1 * 0.5 - 0.2));
// A row of bright dots in the middle of each blue band.
float mid = 1 - smoothstep(0.0, 0.05, abs(dl - 0.5));
float dots = step(0.5, frac(sin(floor(k) * 91.7 + floor(u * 14.0) * 13.3) * 43758.5453)) * (1 - smoothstep(0.35, 0.5, abs(frac(u * 14.0) - 0.5) * 2.0));
col = lerp(col, float3(0.35, 0.95, 1.0), mid * dots * 0.9);
float3 orange = float3(1.0, 0.5, 0.05);
col = lerp(col, float3(0.01, 0.03, 0.18), saturate(edge));
col = lerp(col, orange, ml);
// A warm yellow face with its own short stripes, and a paler belly.
float face = 1 - smoothstep(0.12, 0.24, u);
float3 faceCol = lerp(float3(1.0, 0.82, 0.12), float3(0.05, 0.3, 0.85), ml * 0.8);
col = lerp(col, faceCol, face * 0.85);
float belly = 1 - smoothstep(0.1, 0.32, v);
col = lerp(col, float3(0.8, 0.9, 1.0), belly * 0.3);
// Scales: overlapping rows, each scale's back edge raised so it catches the light, with a faint pearly sheen.
float2 sc = float2(u * 44.0, v * 20.0);
sc.x += 0.5 * fmod(floor(sc.y), 2.0);
float2 cell = frac(sc) - float2(0.35, 0.5);
float scaleOn = smoothstep(0.17, 0.3, u) * (1 - smoothstep(0.93, 1.0, u));
float lift = saturate(1.0 - length(cell) * 1.6);
float3 nrm = normalize(float3((cell.x * 1.1 + 0.25) * scaleOn, cell.y * 0.9 * scaleOn, 1.0));
float rim = smoothstep(0.36, 0.5, length(cell)) * scaleOn;
col *= 1.0 - 0.22 * rim;
col += float3(0.06, 0.12, 0.16) * lift * scaleOn;
// The eye: a domed lens over a gold iris with fine streaks and a dark outer ring, a blue-black pupil, two catch lights.
float2 e = float2((u - 0.115) * 1.0, (v - 0.6) * 0.42);
float er = length(e);
float iris = 1 - smoothstep(0.03, 0.033, er);
float pupil = 1 - smoothstep(0.015, 0.0175, er);
float glint = (1 - smoothstep(0.003, 0.005, length(e - float2(0.008, 0.009)))) + 0.5 * (1 - smoothstep(0.0015, 0.003, length(e - float2(-0.007, -0.006))));
float ang = atan2(e.y, e.x);
float streak = 0.5 + 0.5 * sin(ang * 23.0 + er * 300.0);
float3 ring = lerp(float3(0.85, 0.3, 0.04), float3(1.0, 0.85, 0.25), saturate((er - 0.015) / 0.015));
ring *= lerp(0.75, 1.1, streak);
ring = lerp(ring, float3(0.05, 0.03, 0.02), smoothstep(0.026, 0.031, er));
col = lerp(col, ring, iris);
col = lerp(col, float3(0.004, 0.008, 0.02), pupil);
float3 dome = normalize(float3(e.x / 0.033 * 0.7, e.y / 0.033 * 0.7, 1.0));
Rough = lerp(lerp(0.3, 0.42, rim), 0.03, iris);
Spec = lerp(lerp(0.55, 0.8, lift * scaleOn), 1.0, iris);
N = lerp(nrm, dome, iris);
Glow = float3(1, 1, 1) * glint * 1.5 + col * 0.05;
return col;
)");

	// The detail fish's fins: see-through webbing tinted like the body, rays that wave, branch toward the edge and are
	// jointed, a soft join to the body and a lit blue edge. Colour R says which fin. Outputs: base colour, and Opac, Rough.
	const TCHAR* HeroFinCode = TEXT(R"(
float which = Col.r;
float a = UV.x, b = UV.y;
float rays = (which < 0.6) ? 18.0 : 10.0;
// Rays bend a little and are not evenly spaced.
float ra = a * rays + 0.22 * sin(b * 5.0 + a * 17.0) + 0.15 * sin(a * 41.0);
float rr = abs(frac(ra) - 0.5);
float rw = lerp(0.13, 0.06, b);
float ray = 1 - smoothstep(rw, rw + 0.08, rr);
// Past halfway out, each ray splits in two.
float rr2 = abs(frac(ra * 2.0) - 0.5);
float ray2 = (1 - smoothstep(rw, rw + 0.08, rr2)) * smoothstep(0.5, 0.7, b);
ray = max(ray, ray2 * 0.8);
// Joints along the rays.
ray *= 1 - 0.35 * (1 - smoothstep(0.03, 0.07, abs(frac(b * 13.0 + a * 3.0) - 0.5)));
// Webbing: body teal at the root, warm orange in the middle, deep blue toward the edge.
float3 web = lerp(float3(0.0, 0.5, 0.65), float3(1.0, 0.45, 0.05), smoothstep(0.1, 0.45, b));
web = lerp(web, float3(0.05, 0.18, 0.8), smoothstep(0.6, 0.9, b));
if (which > 0.7) web = lerp(float3(1.0, 0.7, 0.15), float3(1.0, 0.45, 0.05), b);
float3 rayCol = lerp(float3(1.0, 0.7, 0.2), float3(0.4, 0.8, 1.0), smoothstep(0.55, 0.9, b));
float3 col = lerp(web, rayCol, ray * 0.6);
// Dark-ringed spots between the rays on the tail and dorsal, smaller toward the edge.
float2 sp = float2(ra, b * 7.0 + 0.3 * sin(a * 9.0));
float sr = lerp(0.24, 0.14, b);
float spot = (which < 0.1 || (which > 0.2 && which < 0.3)) ? (1 - smoothstep(sr - 0.04, sr, length(frac(sp) - 0.5))) : 0;
col = lerp(col, float3(0.02, 0.06, 0.35), spot * (1 - ray) * 0.85);
// A bright electric-blue edge.
float rimEdge = smoothstep(0.88, 0.95, b);
col = lerp(col, float3(0.1, 0.75, 1.0), rimEdge);
float join = smoothstep(0.0, 0.12, b);
Opac = saturate(lerp(0.3, 0.8, ray) + rimEdge * 0.35) * (1 - smoothstep(0.985, 1.0, b)) * lerp(0.35, 1.0, join);
Rough = lerp(0.45, 0.3, ray);
return col;
)");

	// Both parts of the detail fish swim the same wave: sideways, growing toward the tail; the side fins flutter.
	const TCHAR* HeroSwimCode = TEXT(R"(
float t = Time;
float along = Col.g;
float wave = sin(t * 5.0 - along * 5.0) * along * along * 1.1;
float flutter = (Col.r > 0.7 && Col.r < 0.9) ? sin(t * 9.0 + UV.x * 2.0) * UV.y * 0.6 : 0;
return float3(0.0, wave + flutter, 0.0);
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

	/** Coral and the like: painted from vertex colour by LifeColourCode (richer, with a glow), swaying by SwayCode. */
	UMaterial* LifeMaterial(const FString& Name, const TCHAR* SwayCode, float Roughness)
	{
		UMaterial* M = FreshMaterial(Name);
		M->TwoSided = true;
		UMaterialExpressionCustom* Paint = Custom(M, LifeColourCode, CMOT_Float3,
			{ FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, -200)), FPin(TEXT("Pos"), WorldPos(M, false)) },
			{ TPair<FString, ECustomMaterialOutputType>(TEXT("Glow"), CMOT_Float3) }, -200);
		UMaterialEditingLibrary::ConnectMaterialProperty(Paint, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Paint, TEXT("Glow"), MP_EmissiveColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, Roughness, 0), TEXT(""), MP_Roughness);
		UMaterialExpressionCustom* Sway = Custom(M, SwayCode, CMOT_Float3,
			{ FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 300)), FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 400)), FPin(TEXT("Pos"), WorldPos(M, true)) }, {}, 300);
		UMaterialEditingLibrary::ConnectMaterialProperty(Sway, TEXT(""), MP_WorldPositionOffset);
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
			UMaterial* M = LifeMaterial(TEXT("M_SeaLife"), LifeSwayCode, 0.55f);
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
			// The detail test fish's body (HeroFish.h): painted from its UVs, tangent-space scales, glossy eye.
			UMaterial* M = FreshMaterial(TEXT("M_HeroFishBody"));
			M->bUsedWithNanite = false;
			M->bTangentSpaceNormal = true;
			UMaterialExpressionCustom* C = Custom(M, HeroBodyCode, CMOT_Float3,
				{ FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 400)) },
				{ TPair<FString, ECustomMaterialOutputType>(TEXT("Rough"), CMOT_Float1), TPair<FString, ECustomMaterialOutputType>(TEXT("N"), CMOT_Float3),
				  TPair<FString, ECustomMaterialOutputType>(TEXT("Spec"), CMOT_Float1), TPair<FString, ECustomMaterialOutputType>(TEXT("Glow"), CMOT_Float3) });
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_BaseColor);
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT("Rough"), MP_Roughness);
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT("N"), MP_Normal);
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT("Spec"), MP_Specular);
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT("Glow"), MP_EmissiveColor);
			UMaterialExpressionCustom* Swim = Custom(M, HeroSwimCode, CMOT_Float3,
				{ FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 300)), FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 500)), FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, 600)) }, {}, 300);
			UMaterialExpressionTransform* ToWorld = Node<UMaterialExpressionTransform>(M, -150, 300);
			ToWorld->TransformSourceType = TRANSFORMSOURCE_Local;
			ToWorld->TransformType = TRANSFORM_World;
			UMaterialEditingLibrary::ConnectMaterialExpressions(Swim, TEXT(""), ToWorld, TEXT(""));
			UMaterialEditingLibrary::ConnectMaterialProperty(ToWorld, TEXT(""), MP_WorldPositionOffset);
			Finish(M);
		}
		{
			// The detail fish's fins: see-through, two-sided, lit.
			UMaterial* M = FreshMaterial(TEXT("M_HeroFishFin"));
			M->bUsedWithNanite = false;
			M->TwoSided = true;
			M->BlendMode = BLEND_Translucent;
			M->TranslucencyLightingMode = TLM_Surface;
			UMaterialExpressionCustom* C = Custom(M, HeroFinCode, CMOT_Float3,
				{ FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 400)), FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, 200)) },
				{ TPair<FString, ECustomMaterialOutputType>(TEXT("Opac"), CMOT_Float1), TPair<FString, ECustomMaterialOutputType>(TEXT("Rough"), CMOT_Float1) });
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_BaseColor);
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT("Opac"), MP_Opacity);
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT("Rough"), MP_Roughness);
			UMaterialExpressionCustom* Swim = Custom(M, HeroSwimCode, CMOT_Float3,
				{ FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 300)), FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 500)), FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, 600)) }, {}, 300);
			UMaterialExpressionTransform* ToWorld = Node<UMaterialExpressionTransform>(M, -150, 300);
			ToWorld->TransformSourceType = TRANSFORMSOURCE_Local;
			ToWorld->TransformType = TRANSFORM_World;
			UMaterialEditingLibrary::ConnectMaterialExpressions(Swim, TEXT(""), ToWorld, TEXT(""));
			UMaterialEditingLibrary::ConnectMaterialProperty(ToWorld, TEXT(""), MP_WorldPositionOffset);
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
		{
			// 0.3.0 glass-bottom boat (GlassBoat.h): the hull, painted by its vertex colours and still (no sway).
			UMaterial* M = PaintedMaterial(TEXT("M_SeaBoat"), nullptr, 0.6f);
			M->bUsedWithNanite = false;
			Finish(M);
		}
		{
			// 0.3.0: the boat's glass floor: clear with a faint blue-green tint, glossy, lit, seen from both sides.
			UMaterial* M = FreshMaterial(TEXT("M_SeaGlass"));
			M->bUsedWithNanite = false;
			M->TwoSided = true;
			M->BlendMode = BLEND_Translucent;
			M->TranslucencyLightingMode = TLM_Surface;
			UMaterialExpressionCustom* C = Custom(M, TEXT("return float3(0.7, 0.88, 0.9);"), CMOT_Float3, {});
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_BaseColor);
			UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, 0.15f, 200), TEXT(""), MP_Opacity);
			UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, 0.05f, 300), TEXT(""), MP_Roughness);
			UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, 0.8f, 400), TEXT(""), MP_Specular);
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
	// The detail test fish (HeroFish.h), 24 cm long.
	Failed += SaveMesh(TEXT("HeroFish_Body"), HeroFishShapes::Body(24.f), SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishBody")), false, false) ? 0 : 1;
	Failed += SaveMesh(TEXT("HeroFish_Fins"), HeroFishShapes::Fins(24.f), SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishFin")), false, false) ? 0 : 1;
	UE_LOG(LogFishtankAssets, Display, TEXT("Built %d sea pieces and %d species in %.1f s, %d failed"), Pieces.Num(), Layout.GetSpecies().Num(), FPlatformTime::Seconds() - Start, Failed);
	return Failed == 0 ? 0 : 1;
}
