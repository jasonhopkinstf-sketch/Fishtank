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
	// 0.3.1: rock was one uniform lilac crust with a soft plastic sheen, and blotches of lime turf that read as paint
	// under the blue light. Now warm stone shows through patchy coralline crust, turf and sponge. Rough and matte
	// (low specular, set with the material), so it no longer looks like plastic.
	// 0.3.3: the 0.3.1 crust still covered most faces that look up or out, and under the blue water light that read as
	// one blue-lilac everywhere. Now:
	// - the stone underneath is warm and varies from rock to rock: sandstone, ochre, rosy limestone or rust-brown,
	//   picked by a fifth, very large octave of noise (about 18 m), so neighbouring rocks differ;
	// - coralline crust grows in patches (about a quarter to two fifths of the up-facing surface, more on some rocks
	//   than others), and its colour changes from patch to patch and rock to rock: pink, magenta, purple or red;
	// - green-gold turf on lit tops, sponge on the sides in orange, lemon, red or violet, and small pale polyp dots;
	// - cracks and undersides are darker, so the rock has depth.
	// 0.3.4: the crust still read as paint splashes (the 21 December shots): blotches half a metre or more across, with
	// hard edges, in saturated pink, purple and blue-violet on every rock. Now it is a soft skin of muted rose, mauve
	// and coral pink that settles on the tops and shoulders and thins down the sides (following the rock's shape),
	// mottled at 10 to 25 cm with pale margins; the stone underneath has six warm tones and faint strata; the violet
	// sponge is gone and cracks are shaded more gently.
	// 0.3.5: in the 0.3.4 shots the rocks were plain pale grey-white with no crust to see (snow or plaster, worst from
	// the boat). The stone was too bright (up to 0.8) and the crust too pale and too thin off the very tops. Now the
	// stone is darker warm tan, ochre and grey-brown (0.25 to 0.5), and a clear rose, mauve and coral-pink crust covers
	// most of the tops and shoulders in soft-edged patches, with green and olive algae among it on what faces up.
	// Octaves of value noise: about 18 m, 4.5 m, 0.7 m, 23 cm and 9 cm.
	const TCHAR* RockCode = TEXT(R"(
float3 p = Pos / 100.0;
// Value noise on a grid turned off the world axes (as the floor), turned again for each finer octave. 0.2.1 used
// products of sines, which the 0.2.2 close-up tests showed as a regular diamond checker on the reef.
float3x3 turn = float3x3(0.8, 0.36, -0.48, -0.6, 0.48, -0.64, 0.0, 0.8, 0.6);
float3 pr = mul(turn, p);
float nz[5] = { 0.0, 0.0, 0.0, 0.0, 0.0 };
[unroll] for (int o = 0; o < 5; o++)
{
	float3 q = pr * 0.055 + float3(2.7, 8.3, 4.1);
	if (o == 1) { q = pr * 0.22 + float3(5.3, 1.1, 8.7); }
	if (o == 2) { q = pr * 1.4 + float3(3.1, 7.7, 1.9); }
	if (o == 3) { q = mul(turn, pr) * 4.3 + float3(11.3, 2.9, 6.1); }
	if (o == 4) { q = mul(turn, mul(turn, pr)) * 11.0 + float3(2.3, 9.1, 4.4); }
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
float region = nz[0];
float big = nz[1];
float mid = nz[2];
float fine = nz[3];
float grit = nz[4];
float up = saturate(Nrm.z * 0.5 + 0.5);
float depth = max(-p.z, 0.0);
float shallow = saturate((30.0 - depth) / 20.0);
// Stone: six warm tones (rust-brown, sandstone, ochre, grey-brown, sandy tan, terracotta) chosen from rock to rock by
// the 18 m octave, warmer or greyer across each by the 4.5 m one, with faint strata along the height.
// 0.3.5: darker. 0.3.4's stone was 0.56 to 0.8 (cream at 0.8, 0.71, 0.56), which under the bright sun and the caustics
// read as near-white plaster or snow, and its pale crust vanished on it. Real stone is about 0.2 to 0.4; these sit at
// 0.25 to 0.47 and the variations below are capped at 0.5, so the sun lights the rock without blowing it out.
float3 rust = float3(0.38, 0.23, 0.15);
float3 sandstone = float3(0.45, 0.35, 0.23);
float3 ochre = float3(0.47, 0.32, 0.15);
float3 greyBrown = float3(0.34, 0.3, 0.25);
float3 sandTan = float3(0.47, 0.39, 0.28);
float3 terra = float3(0.43, 0.25, 0.17);
float3 stone = lerp(rust, sandstone, smoothstep(0.22, 0.34, region));
stone = lerp(stone, ochre, smoothstep(0.36, 0.46, region));
stone = lerp(stone, greyBrown, smoothstep(0.46, 0.56, region));
stone = lerp(stone, sandTan, smoothstep(0.56, 0.66, region));
stone = lerp(stone, terra, smoothstep(0.68, 0.78, region));
stone = lerp(stone, stone * float3(1.06, 1.0, 0.88), smoothstep(0.4, 0.7, big));
stone = lerp(stone, dot(stone, float3(0.3, 0.59, 0.11)) * float3(1.02, 0.98, 0.94), 0.2 * smoothstep(0.55, 0.85, mid));
float strata = sin(p.z * 5.5 + big * 7.0 + mid * 2.0);
stone *= (1.0 + 0.05 * strata) * lerp(0.88, 1.05, mid) * lerp(0.93, 1.03, grit);
stone = min(stone, float3(0.5, 0.5, 0.5));
// Cracks and hollows: shade, not colour (gentler than 0.3.3, which read as blue-black blotches under the water light).
float crevice = 1.0 - smoothstep(0.1, 0.34, mid * 0.7 + fine * 0.3);
// 0.3.5: coralline crust that shows. 0.3.3's was hard-edged paint splashes; 0.3.4's soft skin was so pale (pink lerped
// a third of the way to white at its margins, on near-white stone) and so thin on anything but the very tops (it
// started only where a face looked more than halfway up) that it was gone. Now it covers most of each rock's top and
// shoulders and reaches some way down the sides, in patches a metre or two across (the 4.5 m and 0.7 m octaves) with
// soft edges about 20 cm wide, mottled inside at 10 to 25 cm; its colours are clear rose, mauve and coral pink (about
// half as bright as 0.3.4's, and twice as saturated), and its edges are only a little lighter than its middle.
float cover = smoothstep(0.3, 0.7, big * 0.5 + region * 0.5);
float cap = smoothstep(0.38, 0.78, up + 0.25 * (mid - 0.5) + 0.15 * (cover - 0.5));
float patchy = smoothstep(0.32, 0.58, big * 0.45 + mid * 0.55);
float mottle = smoothstep(0.3, 0.7, fine * 0.6 + grit * 0.4);
float crustMask = cap * lerp(0.35, 1.0, patchy) * lerp(0.7, 1.0, mottle) * (0.7 + 0.3 * shallow);
// Smaller patches lower down the sides too, 20 to 40 cm, soft-edged.
crustMask = max(crustMask, smoothstep(0.55, 0.72, mid * 0.5 + fine * 0.5) * (1.0 - cap) * 0.65 * (0.6 + 0.4 * shallow));
float hue = saturate(big * 0.6 + region * 0.4);
float3 crust = lerp(float3(0.72, 0.25, 0.36), float3(0.56, 0.24, 0.46), smoothstep(0.32, 0.48, hue));
crust = lerp(crust, float3(0.62, 0.3, 0.52), smoothstep(0.5, 0.62, hue));
crust = lerp(crust, float3(0.78, 0.32, 0.27), smoothstep(0.64, 0.76, hue));
// A little lighter at the patch edges, where the crust thins, and in its finest mottles (pink, not white).
float margin = saturate(crustMask * (1.0 - crustMask) * 4.0);
crust = lerp(crust, crust * 1.18 + float3(0.04, 0.03, 0.03), 0.5 * margin + 0.2 * smoothstep(0.7, 0.95, grit));
// Algae: green and olive fuzz on what faces up, between and over the crust's patches (thinner where the crust is
// thick), so the tops are mottled pink and green.
float turfMask = smoothstep(0.45, 0.7, mid * 0.6 + grit * 0.4) * smoothstep(0.55, 0.9, up) * (0.4 + 0.6 * shallow) * (1.0 - 0.65 * crustMask);
float3 turf = lerp(float3(0.2, 0.32, 0.07), float3(0.38, 0.4, 0.1), smoothstep(0.3, 0.7, grit));
// Encrusting sponge: small warm patches on the sides (orange, lemon or red), 10 to 20 cm, soft-edged.
float spongeMask = smoothstep(0.78, 0.88, grit * 0.6 + fine * 0.4) * (1.0 - 0.8 * up) * (1.0 - cap);
float3 sponge = lerp(float3(0.85, 0.36, 0.06), float3(0.85, 0.66, 0.1), smoothstep(0.35, 0.45, big));
sponge = lerp(sponge, float3(0.75, 0.2, 0.12), smoothstep(0.55, 0.65, big));
// Small pale polyp dots.
float dots = smoothstep(0.86, 0.9, grit) * smoothstep(0.4, 0.6, fine) * 0.3;
float3 col = stone;
col = lerp(col, crust, crustMask * 0.9);
col = lerp(col, turf, turfMask * 0.75);
col = lerp(col, sponge, spongeMask * 0.75);
col = lerp(col, float3(0.8, 0.64, 0.6), dots);
// Depth: darker in cracks and underneath, but warm, not black.
col *= 1.0 - 0.3 * crevice;
col *= lerp(0.74, 1.0, smoothstep(0.1, 0.55, up));
Rough = 0.92 - 0.06 * crustMask;
return col;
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
// 0.3.1: the same warm stone as the rocks (M_SeaRock), with patches of pink-to-mauve coralline crust and green-gold
// turf rather than one lilac coat.
// 0.3.3: warmer stone (rust-brown to ochre-sandstone), and the crust in smaller patches of pink, purple or red.
// 0.3.4: deeper and more crusted, as the reef ridges' flanks are rock to their foot now and they should read as reef,
// not as pale stone: richer brown stone, more and bigger patches of coralline and turf, darker in the hollows.
// 0.3.4: the crust as on the rocks (M_SeaRock): muted rose, mauve and coral pink (no blue-purple), soft-edged, settling
// on what faces up and thinning down the wall, mottled at the finer octave, rather than hard saturated blotches.
// 0.3.5: as on the rocks, darker warm stone (0.25 to 0.45, was up to 0.7) and a clearer, more saturated crust with
// green-olive algae on what faces up; 0.3.4's pale pink on pale stone read as grey-white from a distance.
float3 rock = lerp(float3(0.3, 0.19, 0.12), float3(0.44, 0.33, 0.22), smoothstep(0.05, 0.95, n));
rock = lerp(rock, float3(0.36, 0.31, 0.25), 0.35 * smoothstep(0.55, 0.85, nz[0]));
float3 crust = lerp(float3(0.72, 0.25, 0.36), float3(0.56, 0.24, 0.46), smoothstep(0.4, 0.55, nz[0]));
crust = lerp(crust, float3(0.78, 0.32, 0.27), smoothstep(0.62, 0.74, nz[0]));
float3 turf = lerp(float3(0.2, 0.32, 0.07), float3(0.38, 0.4, 0.1), nz[1]);
float faceUp = saturate(Nrm.z);
float crustCap = smoothstep(0.1, 0.65, faceUp + 0.3 * (nz[0] - 0.5));
rock = lerp(rock, crust, 0.85 * crustCap * smoothstep(0.3, 0.6, nz[1]));
rock = lerp(rock, turf, 0.6 * smoothstep(0.5, 0.72, nz[0]) * faceUp * (1.0 - smoothstep(0.55, 0.75, nz[1])));
rock *= lerp(0.8, 1.0, smoothstep(0.25, 0.6, nz[1]));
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
	// 0.3.1: also Sub, the colour of light coming through a thin part (used by the swaying life, whose material is
	// lit as foliage: anemones, fans and weed glow with the light behind them).
	// 0.3.3: the coral looked like flat pastel toys. Now it is more saturated, its deep bases and undersides (painted
	// darker by SeaShapes::Coral) are pushed deeper and its bright tips kept bright, so each piece has depth; the tips
	// are lit a little from within in the shallows too, as sunlit growing tips glow. Light through thin parts (Sub) is
	// the coral's own colour, weaker than before: it was lifted towards white, which made fans and anemones look pale.
	const TCHAR* LifeColourCode = TEXT(R"(
float3 c = Col.rgb;
float grey = dot(c, float3(0.3, 0.59, 0.11));
c = saturate(lerp(grey.xxx, c, 1.6));
c = saturate(pow(c, float3(1.2, 1.2, 1.2)) * 1.2);
float depth = max(-Pos.z / 100.0, 0.0);
float bright = saturate((max(c.r, max(c.g, c.b)) - 0.55) * 2.5);
Glow = c * bright * (0.1 * exp(-depth / 25.0) + 0.3 * smoothstep(8.0, 30.0, depth));
// 0.3.4: less (was 0.6), so sea fans and anemones against the light stay solid colour rather than glowing pale.
Sub = c * 0.42 * exp(-depth / 38.0);
return c;
)");

	// 0.3.1: kelp and weed. In 0.3.0 they showed as near-black silhouettes: dark brown paint, lit only on the side
	// facing the sun, and seen mostly against the bright water. Now the paint is pushed to a richer, brighter green-gold,
	// the plants are lit as foliage (light through the leaf: Sub, a yellower green), and they give a little light of
	// their own, as thin weed glows with the light from above coming through it, fading with depth as the light does.
	// Outputs: base colour, and Sub and Glow.
	const TCHAR* PlantColourCode = TEXT(R"(
float3 c = Col.rgb;
float grey = dot(c, float3(0.3, 0.59, 0.11));
c = saturate(lerp(grey.xxx, c, 1.4) * 1.45 + float3(0.03, 0.05, 0.0));
float depth = max(-Pos.z / 100.0, 0.0);
float fromAbove = exp(-depth / 38.0);
Sub = saturate(c * float3(1.15, 1.35, 0.55) + float3(0.08, 0.12, 0.0)) * fromAbove;
Glow = c * float3(0.95, 1.0, 0.6) * (0.14 + 0.1 * abs(Nrm.z)) * fromAbove;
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

	// The surface seen from below. 0.3.1: 0.3.0's products of sines read as a tiled grid of white blobs, and the surface
	// stayed bright right down to the horizon, ending in a hard line against the water. Now:
	// - three layers of value noise at about 5.5 m, 1.8 m and 0.6 m, each on its own turned grid, drifting its own way
	//   and bent by the layer before, so nothing repeats; bright threads where they cross, like light focused by waves;
	// - bright only in the window of sky straight overhead (under water the sky shows within about 49 degrees of
	//   straight up; further out the surface mirrors the water below), easing into the water's colour towards the
	//   horizon, so there is no line where the surface meets the water;
	// - the sun's glow where it shines through, at its angle under water (bent from 62 to 69 degrees up).
	// 0.3.3: brighter and bluer, a visible sun (core, halo, wide glow and slowly turning rays) and a quicker sparkle.
	// Rel is this point less the camera's position. Outputs: colour, and Opac.
	const TCHAR* SurfaceCode = TEXT(R"(
float2 p = Pos.xy / 100.0;
float3 v = normalize(Rel);
float up = saturate(v.z);
float nz[3] = { 0.0, 0.0, 0.0 };
[unroll] for (int o = 0; o < 3; o++)
{
	float2 q = p;
	if (o == 0) { q = float2(0.8 * p.x - 0.6 * p.y, 0.6 * p.x + 0.8 * p.y) * 0.18 + float2(0.05, 0.03) * Time; }
	if (o == 1) { q = float2(0.28 * p.x - 0.96 * p.y, 0.96 * p.x + 0.28 * p.y) * 0.55 + float2(-0.11, 0.07) * Time + nz[0] * 1.3; }
	if (o == 2) { q = p * 1.7 + float2(0.19, -0.23) * Time + nz[1] * 0.9; }
	float2 i = floor(q);
	float2 f = frac(q);
	f = f * f * (3.0 - 2.0 * f);
	float a = frac(sin(dot(i, float2(127.1, 311.7))) * 43758.5453);
	float b = frac(sin(dot(i + float2(1.0, 0.0), float2(127.1, 311.7))) * 43758.5453);
	float c = frac(sin(dot(i + float2(0.0, 1.0), float2(127.1, 311.7))) * 43758.5453);
	float d = frac(sin(dot(i + float2(1.0, 1.0), float2(127.1, 311.7))) * 43758.5453);
	nz[o] = lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}
float swell = nz[0] * 0.5 + nz[1] * 0.33 + nz[2] * 0.17;
float threads = pow(saturate(1.0 - abs(nz[1] - nz[2]) * 3.0), 5.0) * saturate(swell * 1.6 - 0.2);
// 0.3.3: a second, finer shimmer of sparkles that runs quicker than the swell, so the surface visibly moves.
float sparkle = pow(saturate(1.0 - abs(nz[2] - nz[0]) * 4.5), 9.0) * (0.6 + 0.4 * sin(Time * 1.7 + nz[1] * 9.0));
// Fine detail fades towards the horizon, before it shrinks to a shimmer. 0.3.4: it holds to lower angles (was from 0.08
// to 0.5), so the surface's ripples still show round the glass-bottom boat seen from a distance below.
float detail = smoothstep(0.03, 0.4, up);
float window = smoothstep(0.42, 0.8, up);
float3 water = float3(0.1, 0.42, 0.78);
// 0.3.3: the window was a pale (0.55, 0.86, 1) that, once the camera's exposure settled on it, read as dull grey-blue.
// Now a saturated bright sky-blue, brighter where the swell lifts it, with white-cyan threads and sparkles.
float3 sky = float3(0.22, 0.66, 1.0) * (1.7 + 1.3 * up) * (0.75 + 0.5 * lerp(0.5, swell, detail));
sky += float3(0.8, 0.95, 1.0) * (threads * 2.6 + sparkle * 1.8) * detail;
// The sun shining through, at its angle under water (bent from 62 to 69 degrees up): a white-hot core, a warm halo and
// a wide glow, so it shows from most upward views (0.3.0's glow was only a few degrees wide), and rays fanning out
// from it that turn slowly with the swell.
// 0.3.4: drawn a little higher (74 degrees up, was 69), so a steep look up past the zenith catches its halo at the
// picture's edge; the light shafts in the water still come at the true angle, a few degrees off, which doesn't show.
float3 toSun = float3(-0.094, -0.259, 0.961);
float sunAt = saturate(dot(v, toSun));
float core = pow(sunAt, 600.0);
float halo = pow(sunAt, 60.0);
float wide = pow(sunAt, 7.0);
float3 ax = normalize(cross(toSun, float3(0.0, 0.0, 1.0)));
float3 ay = cross(toSun, ax);
float ang = atan2(dot(v, ay), dot(v, ax));
float rays = pow(0.5 + 0.5 * sin(ang * 17.0 + swell * 5.0 + Time * 0.15), 3.0) * (0.6 + 0.4 * sin(ang * 5.0 - Time * 0.1));
// 0.3.4: the sun showed only when the view took it in (looking up and to the south). Now its glow and rays reach right
// across the window: a broad warm glow brighter towards the sun's side, and rays fanning out from it over the whole
// window, so a look straight up (-FTCam=0,-60,-2,90,70, with the sun just out of the picture) still shows where it is.
float broad = pow(sunAt, 2.2);
float fanRays = pow(0.5 + 0.5 * sin(ang * 11.0 + swell * 3.0 + Time * 0.12), 4.0) * (0.55 + 0.45 * sin(ang * 3.0 - Time * 0.07));
sky += float3(1.0, 0.95, 0.82) * (core * 40.0 + halo * 6.0 + wide * 1.8 + rays * wide * 2.0 + broad * (0.45 + fanRays * 1.1) * detail);
// Outside the window, the surface is a mirror of the water, still moving. 0.3.4: brighter and silvery near the window's
// edge (where it turns from window to mirror, real water shines brightest), with the swell showing in it, so from below
// the surface reads as a ceiling right out to the distance (and the boat sits on it) rather than fading into the water.
float edgeAt = (up - 0.62) / 0.08;
float edge = exp(-edgeAt * edgeAt);
float3 mirror = water * (1.15 + 0.45 * lerp(0.5, swell, detail)) * lerp(1.0, 1.6, smoothstep(0.1, 0.42, up));
mirror += float3(0.55, 0.78, 0.95) * (edge * 0.6 + threads * 0.6 * detail * (1.0 - window));
// 0.3.4: the last few degrees above the horizon showed as a hard dark band: there the surface is far
// enough off to be all water colour, and just above it the bright mirror came through. The mirror now eases down
// towards the water's own colour over the lowest dozen degrees, so the two meet in a gradient.
mirror = lerp(float3(0.08, 0.34, 0.64), mirror, smoothstep(0.0, 0.22, up));
Opac = lerp(1.0, 0.9, window);
return lerp(mirror, sky, window);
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
	// 0.3.3: less saturated, and the lower half is the warm light the sunlit sand throws back up rather than deep blue:
	// the sky light lit every shaded side and underside with this dome, which tinted near rock, coral and fish blue.
	const TCHAR* DomeCode = TEXT(R"(
float3 d = normalize(Pos);
float up = d.z;
float3 below = float3(0.11, 0.1, 0.085);
float3 side = float3(0.1, 0.3, 0.55);
float3 top = float3(0.4, 0.66, 0.92);
float3 c = lerp(below, side, smoothstep(-0.55, 0.1, up));
c = lerp(c, top, smoothstep(0.15, 0.85, up));
c += float3(0.85, 0.93, 1.0) * pow(saturate(up), 10.0) * 2.6;
float3 toSun = float3(-0.161, -0.441, 0.883);
c += float3(1.0, 0.93, 0.8) * pow(saturate(dot(d, toSun)), 40.0) * 4.0;
return c;
)");

	// The detailed fish's body (HeroFish.h), all five colour schemes. Vertex colour R says which part (skin, lips, eye)
	// and B the scheme. Skin is painted from the side-view UVs: the scheme's base colour and pattern (maze lines,
	// stripes, bands, two-tone or spots), a face colour that ends along the gill cover's curve, a paler belly, the
	// gill cover's edge, and scales that vary in size, sit a little off the grid, and some of which glint. The eye
	// dome and lips have UVs of their own. Outputs: base colour, and Rough, N (tangent space), Spec and Glow.
	const TCHAR* HeroBodyCode = TEXT(R"(
float u = UV.x, v = UV.y;
// Which part (vertex colour R): skin 0, lips 0.4, eye 1. Which colour scheme (B): 0, 0.1, 0.4, 0.75, 1 for schemes
// 0 to 4. The bands are wide enough to read the same whether or not the colour was gamma-encoded (HeroFish.cpp).
float part = Col.r;
float sb = Col.b;
int scheme = (sb < 0.05) ? 0 : ((sb < 0.38) ? 1 : ((sb < 0.7) ? 2 : ((sb < 0.95) ? 3 : 4)));
// The scheme's palette and pattern. pat: 0 maze lines, 1 stripes along, 2 slanted cross bands, 3 two-tone with spots,
// 4 spots. Scheme 0 is the test fish: a deep blue body (not teal), orange lines edged in navy, a yellow face.
int pat = 0;
float3 base1 = float3(0.006, 0.03, 0.55), base2 = float3(0.02, 0.12, 0.85);
float3 mark = float3(1.0, 0.46, 0.03), markEdge = float3(0.004, 0.012, 0.12);
float3 face = float3(1.0, 0.78, 0.08), faceLine = float3(0.02, 0.18, 0.8);
float3 bellyCol = float3(0.45, 0.6, 1.0), dotCol = float3(0.2, 0.6, 1.0);
float3 iris1 = float3(0.85, 0.3, 0.04), iris2 = float3(1.0, 0.85, 0.25);
float3 lipCol = float3(1.0, 0.5, 0.08);
float faceAmt = 0.92, bellyAmt = 0.22;
if (scheme == 1) {
  pat = 1; base1 = float3(0.01, 0.08, 0.75); base2 = float3(0.05, 0.25, 1.0);
  mark = float3(1.0, 0.74, 0.03); markEdge = float3(0.005, 0.02, 0.22);
  face = float3(1.0, 0.68, 0.05); faceLine = float3(0.02, 0.14, 0.85);
  bellyCol = float3(0.95, 0.88, 0.55); bellyAmt = 0.35; faceAmt = 0.7;
  iris1 = float3(0.1, 0.35, 0.9); iris2 = float3(1.0, 0.8, 0.2); lipCol = float3(1.0, 0.62, 0.08);
} else if (scheme == 2) {
  pat = 2; base1 = float3(1.0, 0.3, 0.01); base2 = float3(1.0, 0.46, 0.04);
  mark = float3(0.96, 0.96, 0.93); markEdge = float3(0.008, 0.008, 0.01);
  face = base1; faceLine = mark; faceAmt = 0.0;
  bellyCol = float3(1.0, 0.72, 0.4); bellyAmt = 0.3;
  iris1 = float3(1.0, 0.45, 0.05); iris2 = float3(1.0, 0.8, 0.3); lipCol = float3(1.0, 0.5, 0.15);
} else if (scheme == 3) {
  pat = 3; base1 = float3(0.38, 0.03, 0.78); base2 = float3(1.0, 0.8, 0.02);
  mark = float3(0.42, 0.04, 0.82); markEdge = float3(0.12, 0.0, 0.25);
  face = float3(0.55, 0.12, 0.95); faceLine = float3(1.0, 0.85, 0.2); faceAmt = 0.55;
  bellyCol = float3(0.9, 0.8, 1.0); bellyAmt = 0.12;
  iris1 = float3(1.0, 0.75, 0.05); iris2 = float3(1.0, 0.95, 0.5); lipCol = float3(0.7, 0.3, 1.0);
} else if (scheme == 4) {
  pat = 4; base1 = float3(0.3, 0.8, 0.02); base2 = float3(0.58, 1.0, 0.12);
  mark = float3(1.0, 0.2, 0.56); markEdge = float3(0.32, 0.0, 0.16);
  face = float3(0.95, 0.95, 0.2); faceLine = float3(1.0, 0.25, 0.6); faceAmt = 0.6;
  bellyCol = float3(0.85, 1.0, 0.6); bellyAmt = 0.3;
  iris1 = float3(1.0, 0.3, 0.55); iris2 = float3(1.0, 0.85, 0.4); lipCol = float3(1.0, 0.38, 0.62);
}

// The eye (a dome on the head with its own disc UVs): a glossy lens over a streaked iris with a dark outer ring, a
// bright ring round the pupil, and two catch lights up toward the nose.
if (part > 0.9) {
  float2 e = (UV - 0.5) * 2.0;
  float er = length(e);
  float ang = atan2(e.y, e.x);
  float streak = 0.5 + 0.5 * sin(ang * 23.0 + er * 9.0);
  float3 ic = lerp(iris1, iris2, saturate((er - 0.34) / 0.34)) * lerp(0.7, 1.12, streak);
  ic = lerp(ic, iris2 * 1.15, (1 - smoothstep(0.0, 0.05, abs(er - 0.4))) * 0.55);
  ic = lerp(ic, float3(0.04, 0.025, 0.02), smoothstep(0.62, 0.72, er));
  ic = lerp(ic, float3(0.015, 0.02, 0.05), smoothstep(0.84, 0.95, er));
  ic = lerp(ic, float3(0.003, 0.006, 0.02), 1 - smoothstep(0.33, 0.36, er));
  float g1 = 1 - smoothstep(0.08, 0.13, length(e - float2(0.26, 0.3)));
  float g2 = (1 - smoothstep(0.03, 0.06, length(e - float2(-0.22, -0.2)))) * 0.5;
  Rough = 0.03;
  Spec = 1.0;
  N = float3(0, 0, 1);
  Glow = float3(1, 1, 1) * (g1 + g2) * 1.6;
  return ic;
}
// The lips (a ring at the nose): the scheme's lip colour, dark where the two lips press together.
if (part > 0.2) {
  float lc = cos(UV.y * 6.2832);
  float inner = 1 - smoothstep(-0.75, -0.1, lc);
  float3 lcol = lerp(lipCol * lerp(0.85, 1.05, saturate(lc)), lipCol * 0.12, inner);
  Rough = 0.3;
  Spec = 0.6;
  N = float3(0, 0, 1);
  Glow = lcol * 0.04;
  return lcol;
}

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

// Lines and bands: k counts lines across the body; each line is where frac(k) is near the middle.
float k = 0, w = 0.1, lines = 1;
if (pat == 0) { k = v * 7.5 - u * 3.2 + 0.55 * sin(u * 10.0 + v * 4.0 + n2 * 2.5) + 0.9 * n1; w = lerp(0.11, 0.07, u); }
else if (pat == 1) { k = v * 8.0 + 0.16 * sin(u * 8.0 + n2 * 2.0) + 0.3 * n1; w = lerp(0.14, 0.1, u); }
else if (pat == 2) { k = u * 4.2 - 0.3 - 0.12 * (v - 0.5) + 0.45 * (v - 0.5) * (v - 0.5) + 0.06 * n1; w = lerp(0.13, 0.08, u); }
else { lines = 0; }
float dl = abs(frac(k) - 0.5);
float ml = lines * (1 - smoothstep(w, w + 0.03, dl));
float edge = lines * (1 - smoothstep(w + 0.03, w + 0.07, dl)) - ml;
// Spots in staggered rows, each its own size and a little off the grid.
float spot = 0, spotEdge = 0;
float2 sg = (pat == 4) ? float2(u * 15.0, (v - 0.5) * 6.5) : float2(u * 24.0, (v - 0.5) * 10.0);
sg += float2(0.35, 0.3) * (float2(n1, n2) - 0.5);
float srow = floor(sg.y);
sg.x += 0.5 * fmod(abs(srow), 2.0);
float2 sid = floor(sg);
float sh = frac(sin(dot(sid, float2(41.3, 289.1))) * 43758.5453);
float2 sf = frac(sg) - 0.5 + (float2(sh, frac(sh * 7.13)) - 0.5) * 0.3;
float srad = (pat == 4) ? lerp(0.2, 0.33, frac(sh * 3.7)) : lerp(0.12, 0.22, frac(sh * 3.7));
float sd = length(sf);
if (pat >= 3) { spot = 1 - smoothstep(srad, srad + 0.05, sd); spotEdge = (1 - smoothstep(srad + 0.05, srad + 0.12, sd)) - spot; }

// Base colour: lighter toward the back. Two-tone (pat 3): front colour to back colour along a soft wavy curve.
float3 col = lerp(base1, base2, saturate(v * 0.8 + n1 * 0.4 - 0.25));
if (pat == 3) {
  float split = smoothstep(-0.07, 0.07, u - (0.42 + 0.22 * (0.5 - v) + 0.03 * sin(v * 11.0) + 0.08 * (n1 - 0.5)));
  col = lerp(base1 * lerp(0.8, 1.1, v), base2, split);
  spot *= split; spotEdge *= split;
}
col = lerp(col, markEdge, saturate(edge));
col = lerp(col, mark, ml);
col = lerp(col, markEdge, saturate(spotEdge));
col = lerp(col, mark, spot);
// The test fish: a row of bright dots in the middle of each blue band.
if (pat == 0) {
  float mid = 1 - smoothstep(0.0, 0.05, abs(dl - 0.5));
  float dots = step(0.5, frac(sin(floor(k) * 91.7 + floor(u * 14.0) * 13.3) * 43758.5453)) * (1 - smoothstep(0.35, 0.5, abs(frac(u * 14.0) - 0.5) * 2.0));
  col = lerp(col, dotCol, mid * dots * 0.9);
}

// The gill cover's back edge: a curve behind the eye, furthest back at mid height (HeroFish.cpp, GillT).
float hv = (v - 0.46) / 0.43;
float ug = 0.225 - 0.08 * hv * hv;
float gd = u - ug;
float gm = 1 - smoothstep(0.3, 0.42, abs(v - 0.46));
// The face colour ends along that curve, softly and a little unevenly, not in a straight line.
float fb = ug - 0.025 + 0.012 * sin(v * 14.0) + 0.03 * (n2 - 0.5);
float faceM = (1 - smoothstep(fb - 0.07, fb + 0.025, u)) * faceAmt;
float fl = ml;
if (pat >= 2) { float k2 = v * 9.0 - u * 5.0 + 0.4 * sin(u * 30.0 + v * 6.0); fl = 1 - smoothstep(0.07, 0.1, abs(frac(k2) - 0.5)); }
col = lerp(col, lerp(face, faceLine, fl * 0.85), faceM);
// A paler belly.
col = lerp(col, bellyCol, (1 - smoothstep(0.08, 0.32, v)) * bellyAmt);
// The cover's edge: a fine dark line, lit just in front where the plate's rim catches the light.
float gline = (1 - smoothstep(0.003, 0.009, abs(gd + 0.004))) * gm;
float glit = smoothstep(-0.03, -0.008, gd) * (1 - smoothstep(-0.008, -0.002, gd)) * gm;
col = lerp(col, col * 0.3, gline * 0.85);
col += col * 0.35 * glit;
float gTilt = 0.7 * (1 - smoothstep(0.0, 0.012, abs(gd))) * gm;

// Scales: overlapping rows, smaller at the head and tail and larger mid-flank (the rows bunch where dens is high).
// 0.3.4: up close they read as a coarse grid of beads (40 along the body, 18 rows, each a dome with a hard ring). Now
// they are finer (64 along, 28 rows) and overlap like roof tiles: of the scales whose disc covers a point (its own row
// and the rows either side, three along each), the one nearest the head lies on top, as on a real fish, so only the
// tail-side arc of each scale shows, as a soft line. Each is a gently domed plate, a little lighter toward its free
// edge, with a faint sheen that shifts from pale cyan to gold from scale to scale; one in ten glints as the fish turns.
float dens = 1.0 + 0.42 * cos(6.2832 * u);
float su = u + 0.42 * sin(6.2832 * u) / 6.2832;
float2 s2 = float2(su * 64.0 + 0.4 * (n2 - 0.5), (v - 0.5) * 28.0 * dens + 0.35 * (n1 - 0.5));
float srow2 = floor(s2.y);
float bestX = 1.0e6;
float2 cell = float2(0.0, 0.0);
float hc = 0.0;
float found = 0.0;
[unroll] for (int ry = -1; ry <= 1; ry++)
{
  float trow = srow2 + ry;
  float stag = 0.5 * fmod(abs(trow), 2.0) + 0.18 * (frac(sin(trow * 78.23) * 43758.5453) - 0.5);
  float scol = floor(s2.x - stag);
  [unroll] for (int rx = -1; rx <= 1; rx++)
  {
    float2 tid = float2(scol + rx, trow);
    float th = frac(sin(dot(tid, float2(12.99, 78.23))) * 43758.5453);
    float2 ctr = float2(tid.x + 0.5 + stag + (th - 0.5) * 0.08, trow + 0.5);
    float trad = lerp(0.68, 0.78, frac(th * 13.7));
    float2 off = (s2 - ctr) * float2(1.0, 1.15) / trad;
    if (dot(off, off) < 1.0 && ctr.x < bestX) { bestX = ctr.x; cell = off; hc = th; found = 1.0; }
  }
}
float hc2 = frac(hc * 13.7);
float scaleOn = smoothstep(ug + 0.005, ug + 0.06, u) * (1 - smoothstep(0.95, 1.0, u));
float sd2 = length(cell);
// The free edge: only the tail-side arc of the top scale shows (its front is under the scale ahead).
float back = smoothstep(-0.2, 0.5, cell.x);
float rim = (smoothstep(0.72, 0.97, sd2) * back * found + (1.0 - found) * 0.5) * scaleOn;
float lift = saturate(1.0 - sd2);
float shade = lerp(0.94, 1.04, smoothstep(-0.6, 0.6, cell.x));
float glinty = step(0.9, hc) * scaleOn;
float tilt = lerp(1.0, 1.5, glinty);
float3 nrm = normalize(float3((cell.x * 0.35 + 0.08 + (hc2 - 0.5) * 0.3 * glinty) * scaleOn * tilt + gTilt, cell.y * 0.3 * scaleOn * tilt, 1.0));
col *= lerp(1.0, shade, scaleOn);
col *= 1.0 - 0.14 * rim;
float3 sheenCol = lerp(float3(0.55, 0.85, 1.0), float3(1.0, 0.9, 0.55), hc2);
col += sheenCol * 0.05 * lift * back * scaleOn;
float twinkle = glinty * pow(saturate(sin(Time * 1.3 + hc * 40.0)), 12.0) * lift;
Rough = lerp(lerp(0.3, 0.4, rim), 0.14, glinty * lift);
Spec = saturate(lerp(0.55, 0.75, lift * scaleOn) + 0.12 * glinty);
N = nrm;
Glow = col * 0.05 + sheenCol * 0.03 * lift * back * scaleOn + float3(0.8, 0.9, 1.0) * twinkle * 0.3;
return col;
)");

	// The detailed fish's fins: webbing that starts in the body's own colour at the root, rays that wave, split and are
	// jointed (the dorsal's are fine bright spines over darker, saturated webbing, its edge a row of points), a bright
	// edge and see-through webbing. Colour R says which fin, B the scheme. Outputs: base colour, and Opac, Rough.
	const TCHAR* HeroFinCode = TEXT(R"(
// Which fin (vertex colour R): tail 0, dorsal 0.1, anal 0.4, side 0.75, belly 1. Which scheme (B), as on the body.
float which = Col.r;
int fin = (which < 0.05) ? 0 : ((which < 0.38) ? 1 : ((which < 0.7) ? 2 : ((which < 0.95) ? 3 : 4)));
float sb = Col.b;
int scheme = (sb < 0.05) ? 0 : ((sb < 0.38) ? 1 : ((sb < 0.7) ? 2 : ((sb < 0.95) ? 3 : 4)));
float a = UV.x, b = UV.y;
// Palette: the body colours a fin grows out of (back, belly, tail root; rootRamp says where along a dorsal or anal fin
// the back colour gives way to the tail's), then the webbing (root to edge), the rays, the edge and the spots.
float3 top = float3(0.02, 0.12, 0.85), low = float3(0.2, 0.3, 0.85), tailRoot = float3(0.02, 0.09, 0.72);
float2 rootRamp = float2(0.2, 0.8);
float3 web1 = float3(1.0, 0.38, 0.02), web2 = float3(0.015, 0.07, 0.62);
float3 rayCol = float3(1.0, 0.92, 0.6), edgeCol = float3(0.1, 0.7, 1.0), spotCol = float3(0.01, 0.03, 0.3);
float spots = 1;
if (scheme == 1) {
  top = float3(0.05, 0.25, 1.0); low = float3(0.9, 0.82, 0.5); tailRoot = float3(0.04, 0.2, 0.9);
  // 0.3.4: richer gold webbing and gold (not near-white) rays, so the player fish's fins read as coloured, not pale.
  // 0.3.5: webbing, rays and edge were all near the same gold, so the fins read as one flat yellow. Now the webbing
  // runs from deep amber at the root to clear lemon toward the edge, the rays are a darker orange that shows as lines
  // across it, and the edge is a thin blue band.
  web1 = float3(1.0, 0.42, 0.0); web2 = float3(1.0, 0.8, 0.05);
  rayCol = float3(0.8, 0.3, 0.0); edgeCol = float3(0.02, 0.16, 0.9); spots = 0;
} else if (scheme == 2) {
  top = float3(1.0, 0.46, 0.04); low = float3(1.0, 0.58, 0.25); tailRoot = float3(1.0, 0.38, 0.02);
  web1 = float3(1.0, 0.36, 0.02); web2 = float3(1.0, 0.26, 0.0);
  rayCol = float3(1.0, 0.86, 0.6); edgeCol = float3(0.02, 0.02, 0.02); spots = 0;
} else if (scheme == 3) {
  top = float3(0.42, 0.05, 0.85); low = float3(0.4, 0.04, 0.8); tailRoot = float3(1.0, 0.8, 0.02);
  rootRamp = float2(0.0, 0.15);
  web1 = (fin >= 3) ? float3(0.5, 0.1, 0.95) : float3(1.0, 0.78, 0.02);
  web2 = (fin >= 3) ? float3(0.32, 0.02, 0.72) : float3(1.0, 0.6, 0.0);
  rayCol = float3(1.0, 0.95, 0.65); edgeCol = float3(0.6, 0.15, 1.0); spotCol = float3(0.4, 0.05, 0.8);
} else if (scheme == 4) {
  top = float3(0.55, 1.0, 0.12); low = float3(0.8, 1.0, 0.5); tailRoot = float3(0.45, 0.9, 0.05);
  web1 = float3(0.55, 1.0, 0.1); web2 = float3(1.0, 0.25, 0.6);
  rayCol = float3(1.0, 1.0, 0.85); edgeCol = float3(1.0, 0.18, 0.55); spotCol = float3(0.9, 0.1, 0.5);
}
float3 rootCol = tailRoot;
if (fin == 1) rootCol = lerp(top, tailRoot, smoothstep(rootRamp.x, rootRamp.y, a));
else if (fin == 2) rootCol = lerp(low, tailRoot, smoothstep(rootRamp.x, rootRamp.y, a));
else if (fin == 3) rootCol = lerp(top, low, 0.5);
else if (fin == 4) rootCol = low;

float rays = (fin == 0) ? 22.0 : ((fin == 1) ? 16.0 : ((fin == 2) ? 13.0 : ((fin == 3) ? 14.0 : 9.0)));
// Rays bend a little and are not evenly spaced.
float ra = a * rays + 0.18 * sin(b * 5.0 + a * 17.0) + 0.1 * sin(a * 41.0);
float rr = abs(frac(ra) - 0.5);
// Thin rays, thinner toward the edge; the dorsal's are fine spines.
float rw = (fin == 1) ? lerp(0.05, 0.025, b) : lerp(0.08, 0.035, b);
float ray = 1 - smoothstep(rw, rw + 0.045, rr);
if (fin != 1) {
  // Past halfway out, each soft ray splits in two, and the soft rays are jointed.
  float rr2 = abs(frac(ra * 2.0) - 0.5);
  ray = max(ray, (1 - smoothstep(rw, rw + 0.045, rr2)) * smoothstep(0.5, 0.7, b) * 0.85);
  ray *= 1 - 0.35 * (1 - smoothstep(0.03, 0.07, abs(frac(b * 13.0 + a * 3.0) - 0.5)));
}
// 0.3.5: the gradient starts nearer the root (was from halfway out), so each fin shades across its whole length.
float3 web = lerp(web1, web2, smoothstep(0.2, 0.9, b));
// 0.3.5: the membrane between the rays is a little lighter mid-way between them and a little deeper next to them, so
// it has some fold to it.
float between = smoothstep(0.1, 0.45, rr);
web *= lerp(0.88, 1.06, between);
// The dorsal's webbing: darker and more saturated, so the bright spines stand out against it.
if (fin == 1) { float lum = dot(web, float3(0.3, 0.59, 0.11)); web = saturate(lerp(float3(lum, lum, lum), web, 1.35) * 0.7); }
// At the root the fin takes the body's own colour, so it grows out of the body with no line.
float rootBlend = 1 - smoothstep(0.05, 0.3, b);
web = lerp(web, rootCol, rootBlend);
float3 col = lerp(web, rayCol, ray * (1 - rootBlend * 0.8));
// Dark-ringed spots between the rays on the tail and dorsal, smaller toward the edge.
float2 sp = float2(ra, b * 7.0 + 0.3 * sin(a * 9.0));
float sr = lerp(0.24, 0.14, b);
float spot = (fin <= 1) ? spots * (1 - smoothstep(sr - 0.04, sr, length(frac(sp) - 0.5))) * smoothstep(0.2, 0.35, b) : 0;
col = lerp(col, spotCol, spot * (1 - ray) * 0.85);
// The edge: between the rays the webbing stops short of their tips (most on the dorsal, whose edge becomes a row of
// points), with a bright edge colour along it.
float notch = (fin == 1) ? 0.2 : ((fin == 2) ? 0.09 : ((fin == 0) ? 0.04 : 0.03));
float webEnd = 1.0 - notch * pow(saturate(rr * 2.0), 1.5);
float webCut = 1 - smoothstep(webEnd - 0.035, webEnd, b);
float rimEdge = smoothstep(webEnd - 0.1, webEnd - 0.04, b) * webCut;
col = lerp(col, edgeCol, rimEdge * (1 - ray * 0.6));
// Webbing you can just see through (clearest on the side fins), solid rays, solid at the root where it meets the body.
// 0.3.4: much more solid (0.3.3: tail 0.45, dorsal 0.6, side 0.25), and a solid edge: over pale sand the see-through
// tail had all but vanished, leaving only its thin edge line.
// 0.3.5: a little see-through again (0.3.4's solid webbing read as flat yellow card), halfway between 0.3.3 and 0.3.4,
// and most see-through mid-way between the rays and toward the edge, so the rays read as the fin's frame.
float webOp = (fin == 0) ? 0.68 : ((fin == 1) ? 0.74 : ((fin == 2) ? 0.66 : ((fin == 3) ? 0.42 : 0.6)));
webOp *= lerp(1.0, 0.88, between * smoothstep(0.3, 0.8, b));
webOp = lerp(0.95, webOp, smoothstep(0.03, 0.3, b));
float rayOp = lerp(1.0, 0.92, b);
float tipFade = 1 - smoothstep(0.97, 1.0, b);
Opac = saturate(max(max(webOp * webCut, rimEdge * 0.95), ray * rayOp * tipFade));
// 0.3.4: seen against the light (looking up toward the sun or the bright surface), the tail showed the glare through
// its webbing and read as pale and washed out. Backlit, the webbing is nearly solid (within the fin's own outline, so
// its edge keeps its shape) and its colour a little richer. Rel is this point less the camera's position.
float3 look = normalize(Rel);
float3 sunWay = float3(-0.161, -0.441, 0.883);
float backlit = saturate(max(dot(look, sunWay) * 1.4 - 0.2, look.z * 1.2));
float finArea = max(webCut, ray * tipFade);
// 0.3.5: backlit, a little less solid (0.85 of the way, was 0.96 at three quarters), so some glow still comes through.
Opac = lerp(Opac, max(Opac, 0.85 * finArea), 0.6 * backlit);
float lumF = dot(col, float3(0.3, 0.59, 0.11));
col = lerp(col, saturate(lerp(float3(lumF, lumF, lumF), col, 1.3)), 0.5 * backlit);
Rough = lerp(0.42, 0.22, ray);
return col;
)");

	// Both parts of the detailed fish swim the same wave: sideways, growing toward the tail; the side fins flutter.
	const TCHAR* HeroSwimCode = TEXT(R"(
float t = Time;
float along = Col.g;
float wave = sin(t * 5.0 - along * 5.0) * along * along * 1.1;
// The side fins (colour R 0.75, read 0.7 to 0.95; HeroFish.cpp) flutter.
float flutter = (Col.r > 0.7 && Col.r < 0.95) ? sin(t * 9.0 + UV.x * 2.0) * UV.y * 0.6 : 0;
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

	/**
	 * Coral and the like: painted from vertex colour by LifeColourCode (richer, with a glow), swaying by SwayCode.
	 * 0.3.1: with no SwayCode (hard coral) the material moves no vertices, so Nanite draws it the fast way and its
	 * shadows can be kept from one frame to the next.
	 */
	UMaterial* LifeMaterial(const FString& Name, const TCHAR* SwayCode, float Roughness)
	{
		UMaterial* M = FreshMaterial(Name);
		M->TwoSided = true;
		UMaterialExpressionCustom* Paint = Custom(M, LifeColourCode, CMOT_Float3,
			{ FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, -200)), FPin(TEXT("Pos"), WorldPos(M, false)) },
			{ TPair<FString, ECustomMaterialOutputType>(TEXT("Glow"), CMOT_Float3), TPair<FString, ECustomMaterialOutputType>(TEXT("Sub"), CMOT_Float3) }, -200);
		UMaterialEditingLibrary::ConnectMaterialProperty(Paint, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Paint, TEXT("Glow"), MP_EmissiveColor);
		if (SwayCode)
		{
			// 0.3.1: what sways is thin (anemone arms, fans, weed), so it is lit as foliage: light shows through it.
			M->SetShadingModel(MSM_TwoSidedFoliage);
			UMaterialEditingLibrary::ConnectMaterialProperty(Paint, TEXT("Sub"), MP_SubsurfaceColor);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, Roughness, 0), TEXT(""), MP_Roughness);
		if (SwayCode)
		{
			UMaterialExpressionCustom* Sway = Custom(M, SwayCode, CMOT_Float3,
				{ FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 300)), FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 400)), FPin(TEXT("Pos"), WorldPos(M, true)) }, {}, 300);
			UMaterialEditingLibrary::ConnectMaterialProperty(Sway, TEXT(""), MP_WorldPositionOffset);
		}
		return M;
	}

	/** 0.3.1: kelp: painted green-gold by PlantColourCode, lit as foliage, swaying by SwayCode. */
	UMaterial* PlantMaterial(const FString& Name, const TCHAR* SwayCode, float Roughness)
	{
		UMaterial* M = FreshMaterial(Name);
		M->TwoSided = true;
		M->SetShadingModel(MSM_TwoSidedFoliage);
		UMaterialExpressionCustom* Paint = Custom(M, PlantColourCode, CMOT_Float3,
			{ FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, -200)), FPin(TEXT("Pos"), WorldPos(M, false)),
			  FPin(TEXT("Nrm"), Node<UMaterialExpressionVertexNormalWS>(M, -900, -100)) },
			{ TPair<FString, ECustomMaterialOutputType>(TEXT("Sub"), CMOT_Float3), TPair<FString, ECustomMaterialOutputType>(TEXT("Glow"), CMOT_Float3) }, -200);
		UMaterialEditingLibrary::ConnectMaterialProperty(Paint, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Paint, TEXT("Sub"), MP_SubsurfaceColor);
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
			// 0.3.1: matte, not plastic (Unreal's default specular is 0.5).
			UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, 0.3f, 300), TEXT(""), MP_Specular);
			Finish(M);
			Out.Add(ESeaSurface::Rock, M);
		}
		{
			UMaterial* M = PatternMaterial(TEXT("M_SeaWreck"), WreckCode, true, nullptr);
			Finish(M);
			Out.Add(ESeaSurface::Wreck, M);
		}
		{
			UMaterial* M = PlantMaterial(TEXT("M_SeaKelp"), KelpSwayCode, 0.6f);
			Finish(M);
			Out.Add(ESeaSurface::Kelp, M);
		}
		{
			UMaterial* M = LifeMaterial(TEXT("M_SeaLife"), LifeSwayCode, 0.55f);
			Finish(M);
			Out.Add(ESeaSurface::Life, M);
		}
		{
			// 0.3.1: hard coral, sponges and urchins: the same paint, standing still.
			UMaterial* M = LifeMaterial(TEXT("M_SeaCoral"), nullptr, 0.6f);
			Finish(M);
			Out.Add(ESeaSurface::Coral, M);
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
			// The detailed fish's body (HeroFish.h): painted from its UVs and vertex colour, tangent-space scales, glossy eye.
			UMaterial* M = FreshMaterial(TEXT("M_HeroFishBody"));
			M->bUsedWithNanite = false;
			M->bTangentSpaceNormal = true;
			UMaterialExpressionCustom* C = Custom(M, HeroBodyCode, CMOT_Float3,
				{ FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 400)), FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, 200)),
				  FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 100)) },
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
			// The detailed fish's fins: see-through, two-sided, lit.
			UMaterial* M = FreshMaterial(TEXT("M_HeroFishFin"));
			M->bUsedWithNanite = false;
			M->TwoSided = true;
			M->BlendMode = BLEND_Translucent;
			M->TranslucencyLightingMode = TLM_Surface;
			// 0.3.4: Rel (this point less the camera's position), so the webbing can be more solid against the light.
			UMaterialExpressionWorldPosition* Rel = Node<UMaterialExpressionWorldPosition>(M, -900, 700);
			Rel->WorldPositionShaderOffset = WPT_CameraRelative;
			UMaterialExpressionCustom* C = Custom(M, HeroFinCode, CMOT_Float3,
				{ FPin(TEXT("UV"), Node<UMaterialExpressionTextureCoordinate>(M, -900, 400)), FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, 200)), FPin(TEXT("Rel"), Rel) },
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
			UMaterialExpressionWorldPosition* Rel = Node<UMaterialExpressionWorldPosition>(M, -900, 500);
			Rel->WorldPositionShaderOffset = WPT_CameraRelative;
			UMaterialExpressionCustom* C = Custom(M, SurfaceCode, CMOT_Float3,
				{ FPin(TEXT("Pos"), WorldPos(M, false)), FPin(TEXT("Time"), Node<UMaterialExpressionTime>(M, -900, 300)), FPin(TEXT("Rel"), Rel) },
				{ TPair<FString, ECustomMaterialOutputType>(TEXT("Opac"), CMOT_Float1) });
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_EmissiveColor);
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT("Opac"), MP_Opacity);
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
			// 0.3.3: from below, the hull's bottom faces away from the sun and showed as a dark slab against the bright
			// surface. Faces that look down now give back some of their own paint, as the bright sand's light would
			// (a painted hull, not a silhouette).
			// 0.3.4: less (was 1.2): at 1.2 the painted bottom glowed, and through the water at a distance it read as a
			// pale slab floating mid-water rather than a red-bottomed hull.
			// 0.3.4: from the start, about 45 m off, the hull was a plain grey slab: the water hid its paint. Past 15 m
			// every face gives back more of its own paint, most at 50 m and beyond (downward faces most), so through
			// the water the red bottom, the navy stripe and the hull's line still read. Close by nothing changes.
			UMaterialExpressionWorldPosition* Rel = Node<UMaterialExpressionWorldPosition>(M, -900, 800);
			Rel->WorldPositionShaderOffset = WPT_CameraRelative;
			// 0.3.5: much less. At 45 m the red bottom gave back 2.6 times its own paint as light, which the tone mapping
			// turned pale pink-white: the hull read as a near-white slab. It now gives back at most about 0.9 of its paint
			// (the bottom, far off), kept at or under 0.85 in each channel, so its red, navy and blue stay colours.
			UMaterialExpressionCustom* Lift = Custom(M, TEXT("float down = saturate(-Nrm.z);\nfloat away = smoothstep(1500.0, 5000.0, length(Rel));\nreturn min(Col.rgb * (down * 0.3 + away * (0.3 + 0.3 * down)), float3(0.85, 0.85, 0.85));"), CMOT_Float3,
				{ FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, 600)), FPin(TEXT("Nrm"), Node<UMaterialExpressionVertexNormalWS>(M, -900, 700)), FPin(TEXT("Rel"), Rel) }, {}, 600);
			UMaterialEditingLibrary::ConnectMaterialProperty(Lift, TEXT(""), MP_EmissiveColor);
			Finish(M);
		}
		{
			// 0.3.4: foam round the glass-bottom boat at the waterline and its wake: unlit white, as see-through as its
			// vertex colour's red says (solid at the hull, clear at the wake's end). From below it is the bright line of
			// the surface round the hull, so at a distance the boat sits on the surface rather than floating mid-water.
			// 0.3.5: from the start the wake was a long, thin, hard white streak off the boat's stern: a flat strip seen
			// almost edge-on from far below is squeezed into a line, and at 1.6 times white it glared. The foam is
			// softer (1.1), and the wake (vertex colour green 1; the ring round the hull is green 0) fades out when seen
			// at a low angle and past about 25 m, so from afar only the foam hugging the hull shows.
			UMaterial* M = FreshMaterial(TEXT("M_SeaFoam"));
			M->bUsedWithNanite = false;
			M->TwoSided = true;
			M->BlendMode = BLEND_Translucent;
			M->SetShadingModel(MSM_Unlit);
			UMaterialExpressionCustom* C = Custom(M, TEXT("return float3(0.85, 0.95, 1.0) * 1.1;"), CMOT_Float3, {});
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_EmissiveColor);
			UMaterialExpressionWorldPosition* Rel = Node<UMaterialExpressionWorldPosition>(M, -900, 400);
			Rel->WorldPositionShaderOffset = WPT_CameraRelative;
			UMaterialExpressionCustom* A = Custom(M, TEXT("float dist = length(Rel);\nfloat steep = abs(Rel.z) / max(dist, 1.0);\nfloat wakeShows = smoothstep(0.12, 0.45, steep) * (1.0 - smoothstep(1200.0, 2500.0, dist));\nreturn saturate(Col.r) * 0.75 * lerp(1.0, wakeShows, saturate(Col.g));"), CMOT_Float1,
				{ FPin(TEXT("Col"), Node<UMaterialExpressionVertexColor>(M, -900, 200)), FPin(TEXT("Rel"), Rel) }, {}, 200);
			UMaterialEditingLibrary::ConnectMaterialProperty(A, TEXT(""), MP_Opacity);
			Finish(M);
		}
		{
			// 0.3.0: the boat's glass floor: clear with a faint blue-green tint, seen from both sides.
			// 0.3.4: unlit and barely there. Lit by the bright sun at 15% opacity, the pale glass laid a milky veil over the
			// whole boat view; now it only darkens and tints what is under it a little (6%), and costs no lighting.
			UMaterial* M = FreshMaterial(TEXT("M_SeaGlass"));
			M->bUsedWithNanite = false;
			M->TwoSided = true;
			M->BlendMode = BLEND_Translucent;
			M->SetShadingModel(MSM_Unlit);
			UMaterialExpressionCustom* C = Custom(M, TEXT("return float3(0.01, 0.05, 0.06);"), CMOT_Float3, {});
			UMaterialEditingLibrary::ConnectMaterialProperty(C, TEXT(""), MP_EmissiveColor);
			UMaterialEditingLibrary::ConnectMaterialProperty(Const(M, 0.06f, 200), TEXT(""), MP_Opacity);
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
	// The detailed fish (HeroFish.h), 24 cm long: the test fish (HeroFish_Body, HeroFish_Fins) and each reef species
	// (HeroFish1_Body and so on), all painted by the same two materials.
	UMaterialInterface* HeroBodyMat = SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishBody"));
	UMaterialInterface* HeroFinMat = SeaMeshAsset::LoadMaterial(TEXT("M_HeroFishFin"));
	for (int32 h = 0; h < HeroFishShapes::NumSpecies(); ++h)
	{
		const FHeroLook Look = HeroFishShapes::Species(h);
		UE_LOG(LogFishtankAssets, Display, TEXT("  Detailed fish %d: %s"), h, *HeroFishShapes::SpeciesName(h));
		Failed += SaveMesh(HeroFishShapes::MeshName(h, false), HeroFishShapes::Body(Look, 24.f), HeroBodyMat, false, false) ? 0 : 1;
		Failed += SaveMesh(HeroFishShapes::MeshName(h, true), HeroFishShapes::Fins(Look, 24.f), HeroFinMat, false, false) ? 0 : 1;
	}
	UE_LOG(LogFishtankAssets, Display, TEXT("Built %d sea pieces and %d species in %.1f s, %d failed"), Pieces.Num(), Layout.GetSpecies().Num(), FPlatformTime::Seconds() - Start, Failed);
	return Failed == 0 ? 0 : 1;
}
