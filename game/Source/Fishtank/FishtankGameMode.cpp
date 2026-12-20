#include "FishtankGameMode.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "FishPawn.h"
#include "GlassBoat.h"
#include "HeroFish.h"
#include "FishtankHUD.h"
#include "FishtankSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SeaLife.h"
#include "SeaCrawlers.h"
#include "SeaMeshAsset.h"
#include "SeaWorld.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogFishtank, Log, All);

namespace
{
	// 0.3.0 sunlit water (docs/ART_SPEC.md: "colorful, and bright, and the sun comes down"; clear deep blue water).
	// The water's colour near the surface and at the bottom of the drop-off, and how thick it is at each (times the
	// WaterDensity setting). Thinner than 0.2.x (0.9 everywhere): about 45 to 50 m can be seen in the shallows, and
	// the colour fades more gently with distance and depth than real water would.
	// 0.3.1: lighter and less saturated near the surface (was 0.03, 0.17, 0.38), so the view at eye level reads as
	// clear sunlit blue rather than a band of dark saturated blue, and matches the water colour the surface eases into
	// towards the horizon (M_SeaSurface). The deep is lifted a little too (was 0.005, 0.035, 0.12).
	const FLinearColor ShallowWater(0.07f, 0.32f, 0.62f);
	const FLinearColor DeepWater(0.01f, 0.07f, 0.2f);
	// 0.3.1: a phone draws no volumetric fog (see SpawnWater), so it has none of the sun's light scattered in the
	// water: its fog is this much brighter to make up for it.
	// 0.3.5: 1.12 (was 1.25). In the 0.3.4 phone shot the coral near you was paler and hazier than on a PC: the
	// brighter fog colour washed over everything past the first few metres.
	constexpr float PhoneFogLift = 1.12f;
	// 0.3.3: a little thicker (was 0.5 and 0.75), because the water now starts FogClear metres from the camera: about
	// the same is seen far off (90% faded at 45 m, as before), but what is near keeps its own colours.
	// 0.3.4: a little clearer again (was 0.58 and 0.85): the far reef faded into a flat band. About 90% faded at 52 m
	// rather than 45 m, so the reef's skyline (its new tall bommies) shows from the start and the lagoon.
	constexpr float ShallowFog = 0.5f;
	constexpr float DeepFog = 0.78f;
	/**
	 * 0.3.3: the strong blue cast. The water's fog started at the camera, so even coral and fish 3 to 5 m away were a
	 * fifth water colour, and the light from the water all round (the sky light, seeing the deep-blue dome, and the
	 * blue fill light) tinted everything close as well. Now the fog starts this far out (cm) and fades in from there,
	 * so near things show their own warm colours and only distance and depth turn them blue, gradually.
	 */
	constexpr float FogClear = 500.f;
	/**
	 * 0.3.4: the most the water's height fog hides (was 1, all). From the start the far reef, 90 m off, was faded
	 * completely into one flat blue silhouette; now a little of its own colour and shading always shows through (sunlit
	 * tops warmer and lighter than the shaded sides), so it fades gently with distance instead of ending in a flat band.
	 */
	constexpr float FogMostHidden = 0.93f;
	/** 0.3.3: the light from the water all round is tinted warmer than the dome it sees, so shaded rock isn't lilac. */
	const FLinearColor SkyTint(1.f, 0.85f, 0.7f);
	/** 0.3.3: the sun is slightly warm (was a cool 0.92, 0.97, 1), so lit coral and sand look sunny. */
	const FLinearColor SunColour(1.f, 0.93f, 0.8f);
	/** 0.3.3: the fill from the open water is paler (was 0.32, 0.62, 1), so the shaded sides keep their colour. */
	const FLinearColor FillColour(0.7f, 0.84f, 1.f);
	constexpr float FillIntensity = 1.2f;

	/** Sets a float setting on a component by name, so this compiles whatever the engine version calls public. */
	bool SetFloatByName(UObject* Obj, const TCHAR* Name, float Value)
	{
		if (FFloatProperty* Prop = Obj ? FindFProperty<FFloatProperty>(Obj->GetClass(), Name) : nullptr)
		{
			Prop->SetPropertyValue_InContainer(Obj, Value);
			return true;
		}
		UE_LOG(LogFishtank, Warning, TEXT("No setting called %s"), Name);
		return false;
	}
}

AFishtankGameMode::AFishtankGameMode()
{
	DefaultPawnClass = AFishPawn::StaticClass();
	HUDClass = AFishtankHUD::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
}

ASeaLife* AFishtankGameMode::GetLife() const
{
	return Life;
}

ASeaCrawlers* AFishtankGameMode::GetCrawlers() const
{
	return Crawlers;
}

AGlassBoat* AFishtankGameMode::GetBoat() const
{
	return Boat;
}

void AFishtankGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	FString Why;
	bLayoutOk = Layout.LoadDefault(Why);
	if (!bLayoutOk)
	{
		UE_LOG(LogFishtank, Error, TEXT("%s"), *Why);
	}

	FParse::Value(FCommandLine::Get(), TEXT("FTShot="), ShotPath);
	bShotHud = FParse::Param(FCommandLine::Get(), TEXT("FTHud"));
	FString OffList;
	if (FParse::Value(FCommandLine::Get(), TEXT("FTOff="), OffList, false))
	{
		TArray<FString> Parts;
		OffList.ToLower().ParseIntoArray(Parts, TEXT(","));
		for (const FString& Part : Parts)
		{
			// An empty -FTOff= can pick up the next switch on the command line (0.2.0 showed off=-game); skip it.
			const FString Name = Part.TrimStartAndEnd();
			if (!Name.IsEmpty() && !Name.StartsWith(TEXT("-")))
			{
				Off.Add(Name);
			}
		}
	}
	FParse::Value(FCommandLine::Get(), TEXT("FTSunAngle="), SunAngle);
	SunAngle = FMath::Clamp(SunAngle, 0.f, 10.f);
	FString CvarList;
	if (FParse::Value(FCommandLine::Get(), TEXT("FTCvars="), CvarList, false) && !CvarList.StartsWith(TEXT("-")))
	{
		TArray<FString> Parts;
		CvarList.ParseIntoArray(Parts, TEXT(";"));
		for (const FString& Part : Parts)
		{
			FString Name, Value;
			if (Part.Split(TEXT("="), &Name, &Value))
			{
				TestCvars.Emplace(Name.TrimStartAndEnd(), Value.TrimStartAndEnd());
			}
		}
	}
	FParse::Value(FCommandLine::Get(), TEXT("FTView="), StartView);
	bStartBoat = FParse::Param(FCommandLine::Get(), TEXT("FTBoat"));
	// 0.3.1: -FTMap starts with the big map open (FParse::Param wants the whole word, so -FTMapGo= doesn't count).
	bStartMap = FParse::Param(FCommandLine::Get(), TEXT("FTMap"));
	FString Go;
	if (FParse::Value(FCommandLine::Get(), TEXT("FTMapGo="), Go, false))
	{
		TArray<FString> Parts;
		Go.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() >= 2)
		{
			StartMapGo = FVector2D(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1])) * 100.0;
			bStartMapGo = true;
		}
	}
	// 0.3.2: -FTDrag=dx,dy holds a phone drag all the time (screen heights, x right, y down), for screenshots and tests
	// of drag steering on a PC: -FTDrag=0,-0.08 swims ahead and climbs, -FTDrag=0.1,0 circles right. 0.3.3: with dy 0
	// the fish holds its depth (-FTDrag=0.06,0 turns gently right at one depth, the test shot for steering), and
	// -FTDragFor=seconds lets go after that long, so the fish glides to a stop.
	FParse::Value(FCommandLine::Get(), TEXT("FTDragFor="), StartDragFor);
	FString DragText;
	if (FParse::Value(FCommandLine::Get(), TEXT("FTDrag="), DragText, false))
	{
		TArray<FString> Parts;
		DragText.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() >= 2)
		{
			StartDrag = FVector2D(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]));
			bStartDrag = true;
		}
	}
	FString Cam;
	if (FParse::Value(FCommandLine::Get(), TEXT("FTCam="), Cam, false))
	{
		TArray<FString> Parts;
		Cam.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() >= 5)
		{
			ShotSpot = FVector(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2])) * 100.0;
			ShotView = FRotator(FCString::Atof(*Parts[4]), FCString::Atof(*Parts[3]), 0.f);
			bShotCam = true;
		}
	}
}

void AFishtankGameMode::StartPlay()
{
	UWorld* World = GetWorld();
	if (bLayoutOk)
	{
		ASeaWorld* Sea = World->SpawnActor<ASeaWorld>();
		Sea->Build(Layout);
		// 0.3.0: Megascans or Fab coral, if the project has any (-FTOff=scans leaves them out).
		if (!IsOff(TEXT("scans")))
		{
			Sea->AddScannedCoral(Layout);
		}
		HideSeaPartsForTest(Sea);
		if (!IsOff(TEXT("fish")))
		{
			Life = World->SpawnActor<ASeaLife>();
			Life->Build(Layout);
		}
		// 0.2.4: crabs, crayfish, octopus and sea stars on the bottom (-FTOff=crawlers leaves them out).
		if (!IsOff(TEXT("crawlers")))
		{
			Crawlers = World->SpawnActor<ASeaCrawlers>();
			Crawlers->Build(Layout, Life);
		}
		// 0.3.0: the glass-bottom boat at the surface (-FTOff=boat leaves it out).
		if (!IsOff(TEXT("boat")))
		{
			Boat = World->SpawnActor<AGlassBoat>();
			Boat->Build(Layout);
		}
	}
	SpawnWater();
	// -FTHero shows the detailed test fish; -FTHero=N shows detailed species N instead (0 the test fish, 1 to 4 the
	// reef species in HeroFish.cpp).
	int32 HeroSpecies = -1;
	if (!FParse::Value(FCommandLine::Get(), TEXT("FTHero="), HeroSpecies) && FParse::Param(FCommandLine::Get(), TEXT("FTHero")))
	{
		HeroSpecies = 0;
	}
	if (HeroSpecies >= 0)
	{
		Hero = World->SpawnActor<AHeroFish>();
		Hero->Dress(24.f, HeroSpecies);
		UE_LOG(LogFishtank, Display, TEXT("-FTHero: detailed fish %d (%s)"), HeroSpecies, *HeroFishShapes::SpeciesName(HeroSpecies));
	}
	// 0.2.1 frame rate. On Ernest (Intel Arc 140V) the packaged game ran at about 20 frames a second on Unreal's
	// top ("Epic") quality and 32 with shadows, Lumen lighting and reflections one step down at "High", with no
	// visible change to the water. Set at every start, so a quality saved by an earlier run can't carry over;
	// -FTCvars, applied after, still overrides them for tests.
	// 0.3.3: by quality level (FishtankQuality::Level: 2 on a PC, 0 on a phone and with -FTPhone; -FTQuality=N).
	// 0.3.2 measured 32.5 frames a second on the PC start view (goal 45) and 38.1 with -FTPhone (goal 55). Expected
	// savings, to be measured with Tools\perf-check.ps1 (each is a guess until then):
	// - Level 2, 80% of the screen's resolution, scaled up by Unreal's temporal upscaler (was 100%): about 36% fewer
	//   pixels for Lumen's screen probes, lighting, shadow projection, fog and the base pass, roughly 4 to 6 ms if
	//   those dominate (0.2.1's test found little from lower resolution, but then something else held it back). Lumen's screen probes one per 32 pixels (Unreal's High may already do this; if it was 16, about
	//   1 ms more).
	// - Level 1, as 2 at 75% and without the volumetric fog (the light shafts): 1 to 3 ms more.
	// - Level 0 (phone), 70%, no volumetric fog, and Lumen's bounced light and reflections off (global illumination and
	//   reflections at Unreal's Medium, which falls back to the sky light with distance-field ambient occlusion), and
	//   shadows one step down: Lumen was the biggest single cost in 0.2.1's tests (18 to 33 frames a second with it
	//   off), likely 5 to 8 ms here. The phone itself draws with Unreal's mobile renderer, which has no Lumen, so this
	//   is also closer to what the phone shows.
	// 0.3.4, after the 0.3.3 test on Ernest (start view: 39.5 frames a second at level 2, 38.4 at level 1, 46.7 at level
	// 0, 17.6 at 100% resolution; on battery, so a guide only). Level 1 saved nothing because it only dropped the light
	// shafts and 5% of the resolution; level 0 helped because Lumen was off. And the jump from 80% to 100% resolution
	// cost far more than the 56% more pixels: 25 ms to 57 ms a frame. What grows faster than the pixel count is the
	// virtual shadow maps. They pick each page's detail from how big a screen pixel is, so more pixels ask for the next,
	// finer level (four times the pages) over much of the view, and each pixel's soft-shadow search then reads more,
	// smaller pages (the wide sun makes that search wide). So, per level (savings are estimates, to be measured with
	// Tools\perf-check.ps1):
	// - Shadow detail one step coarser at level 2 (r.Shadow.Virtual.ResolutionLodBiasDirectional -0.5; Unreal's is -1.5),
	//   two at level 1, two and a half at level 0: about a quarter of the pages per step, and the shadows are softer,
	//   which under water they should be. The soft-shadow search uses 4 rays of 2 samples at level 2 (Unreal's top is 8
	//   of 4), 2 of 2 below. Expected 1.5 to 3 ms at level 2, and it removes most of the cliff at full resolution.
	// - Lumen's reflections off at every level (r.Lumen.Reflections.Allow 0): everything under the water is rough, so
	//   they showed almost nothing beyond what the sky light gives. About 0.5 to 1.5 ms.
	// - The light shafts' grid a little coarser at level 2 (12 pixels and 96 slices, Unreal's 8 and 128): 60% fewer
	//   cells, each lighting the water through the caustics and the shadow maps. About 0.5 to 1 ms. They are soft
	//   shafts, so the coarser grid doesn't show.
	// - Level 1, the middle step: as level 2 without the light shafts, with Lumen tracing only its coarse global distance
	//   field (r.Lumen.TraceMeshSDFs 0) and without its short-range ambient occlusion, at 75%: 3 to 5 ms under level 2.
	// - Level 0 (phone): as before, Lumen's bounced light off too, 70%.
	// - Sharpness: Unreal's temporal upscaler takes the picture up to the screen, and the tonemapper sharpens it a
	//   little more the lower the resolution (r.Tonemapper.Sharpen; about 0.1 ms).
	// Expected: level 2 from about 39.5 to 45 to 48 on the start view, level 1 about 50, level 0 about 52.
	const int32 QualityLevel = FishtankQuality::Level();
	const TCHAR* const Two = TEXT("2");
	const TCHAR* const One = TEXT("1");
	const bool bTop = QualityLevel >= 2;
	const TCHAR* Quality[][2] = {
		{ TEXT("sg.ShadowQuality"), QualityLevel >= 1 ? Two : One },
		{ TEXT("sg.GlobalIlluminationQuality"), QualityLevel >= 1 ? Two : One },
		{ TEXT("sg.ReflectionQuality"), QualityLevel >= 1 ? Two : One },
		// 0.2.7: a phone draws fewer pixels, scaled up (it was 75%; 0.3.3 levels as above).
		{ TEXT("r.ScreenPercentage"), bTop ? TEXT("80") : (QualityLevel == 1 ? TEXT("75") : TEXT("70")) },
		{ TEXT("r.Lumen.ScreenProbeGather.DownsampleFactor"), TEXT("32") },
		// 0.3.0: the light shafts come from the volumetric fog; below level 2 there is none (SpawnWater), and this
		// coarser grid is kept for tests that turn it on. 0.3.4: a little coarser at level 2 too.
		{ TEXT("r.VolumetricFog.GridPixelSize"), bTop ? TEXT("12") : TEXT("16") },
		{ TEXT("r.VolumetricFog.GridSizeZ"), bTop ? TEXT("96") : TEXT("64") },
		// 0.3.4 (see above). 0.3.5: level 0 at 0.75 (was 1.0): in the 0.3.4 phone shot the nearest rock's shadow was
		// blotchy, coarse shadow pages read through only 2 soft-shadow rays. A quarter step finer, a small cost.
		{ TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"), bTop ? TEXT("-0.5") : (QualityLevel == 1 ? TEXT("0.5") : TEXT("0.75")) },
		{ TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"), bTop ? TEXT("4") : Two },
		{ TEXT("r.Shadow.Virtual.SMRT.SamplesPerRayDirectional"), Two },
		{ TEXT("r.Lumen.Reflections.Allow"), TEXT("0") },
		{ TEXT("r.Lumen.TraceMeshSDFs"), bTop ? nullptr : TEXT("0") },
		{ TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO"), bTop ? nullptr : TEXT("0") },
		{ TEXT("r.Tonemapper.Sharpen"), bTop ? TEXT("0.6") : (QualityLevel == 1 ? TEXT("0.8") : TEXT("1.0")) },
	};
	UE_LOG(LogFishtank, Display, TEXT("Quality level %d"), QualityLevel);
	for (const auto& Q : Quality)
	{
		if (!Q[1])
		{
			continue;
		}
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Q[0]))
		{
			V->Set(Q[1], ECVF_SetByGameSetting);
		}
		else
		{
			UE_LOG(LogFishtank, Warning, TEXT("No setting called %s"), Q[0]);
		}
	}
	// 0.3.1: the hard, square-edged rock shadows (and 0.2.2's saw-edged patches where the seabed shadowed itself).
	// What fits every test so far: they come only with the virtual shadow maps (0.2.2: gone with them off), not from
	// the sun's width (0.2.2: 0.5, 1 and 4 degrees alike) or Nanite's shadow detail (0.2.3: r.Shadow.NaniteLODBias 0
	// changed nothing). The virtual shadow maps soften shadows by marching rays through the shadow map, and where a
	// ray passes behind a steep surface they guess what is there by extending that surface's slope as a flat plane
	// (up to 5 to 1 by default). On rock sides that face along the sun, that plane runs out past the rock and casts a
	// shadow bigger than the rock with straight edges; on bumpy sand it lands on the next bump. This stops the
	// extension; the shadows stay soft-edged. -FTOff=smrtfix leaves Unreal's default, for comparison.
	if (!IsOff(TEXT("smrtfix")))
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.SMRT.ExtrapolateMaxSlopeDirectional")))
		{
			V->Set(TEXT("0"), ECVF_SetByGameSetting);
		}
		else
		{
			UE_LOG(LogFishtank, Warning, TEXT("No setting called r.Shadow.Virtual.SMRT.ExtrapolateMaxSlopeDirectional"));
		}
	}
	for (const TPair<FString, FString>& C : TestCvars)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*C.Key))
		{
			V->Set(*C.Value, ECVF_SetByConsole);
		}
		else
		{
			UE_LOG(LogFishtank, Warning, TEXT("-FTCvars: no setting called %s"), *C.Key);
		}
	}
	Super::StartPlay();
}

void AFishtankGameMode::RestartPlayer(AController* NewPlayer)
{
	const FVector At = bLayoutOk ? Layout.GetStart() : FVector(0, 0, -300);
	const FRotator Facing(0.f, bLayoutOk ? Layout.GetStartYaw() : 0.f, 0.f);
	RestartPlayerAtTransform(NewPlayer, FTransform(Facing, At));
	if (NewPlayer)
	{
		NewPlayer->SetControlRotation(Facing);
		DressPlayer(Cast<AFishPawn>(NewPlayer->GetPawn()));
	}
}

void AFishtankGameMode::DressPlayer(AFishPawn* Pawn)
{
	if (!Pawn || !bLayoutOk)
	{
		return;
	}
	Pawn->SetBounds(Layout.GetBounds());
	const FSeaSpecies* Sp = Layout.FindSpecies(GetDefault<UFishtankSettings>()->Species);
	if (!Sp && Layout.GetSpecies().Num())
	{
		Sp = &Layout.GetSpecies()[0];
	}
	if (!Sp)
	{
		return;
	}
	UMaterialInterface* Mat = SeaMeshAsset::LoadMaterial(TEXT("M_SeaFish"));
	UStaticMesh* Mesh = SeaMeshAsset::LoadBuiltMesh(TEXT("Fish_") + Sp->Id);
	if (!Mesh)
	{
		Mesh = SeaMeshAsset::MakeTransient(Layout.BuildSpecies(*Sp), Mat, Pawn, false);
	}
	Pawn->SetBody(Mesh, Mat, Sp->Body == TEXT("ray") ? Sp->RaySpan : Sp->Look.Length, Sp->Speed, Sp->WiggleRate);
	// 0.3.1: the player looks like a detailed fish (Goldline unless the settings or -FTPlayerFish say otherwise), at
	// the size the species above gives. The phone draws it too: it is only one fish.
	int32 PlayerFish = GetDefault<UFishtankSettings>()->PlayerFish;
	FParse::Value(FCommandLine::Get(), TEXT("FTPlayerFish="), PlayerFish);
	if (PlayerFish >= 0 && Sp->Body != TEXT("ray"))
	{
		UStaticMesh* HeroBody = nullptr;
		UStaticMesh* HeroFins = nullptr;
		UMaterialInterface* HeroBodyMat = nullptr;
		UMaterialInterface* HeroFinMat = nullptr;
		HeroFishShapes::LoadParts(PlayerFish, Pawn, HeroBody, HeroFins, HeroBodyMat, HeroFinMat);
		Pawn->SetHeroBody(HeroBody, HeroBodyMat, HeroFins, HeroFinMat, HeroFishShapes::BuiltLength);
	}
	// 0.2.2 shadow test: -FTOff=player hides your own fish, -FTOff=playershadow keeps it but stops its shadow.
	if (IsOff(TEXT("player")))
	{
		Pawn->SetActorHiddenInGame(true);
	}
	if (IsOff(TEXT("playershadow")))
	{
		TInlineComponentArray<UPrimitiveComponent*> Parts(Pawn);
		for (UPrimitiveComponent* C : Parts)
		{
			C->SetCastShadow(false);
		}
	}
}

void AFishtankGameMode::HideSeaPartsForTest(AActor* Sea) const
{
	// 0.2.2 shadow test, to find what casts the hard-edged dark patches on the sand by the wreck:
	// -FTOff=floorshadow,rockshadow stop the seabed or the rocks (rocks, arches, cave) casting shadows;
	// -FTOff=kelp,coral,wreck hide those pieces, and their shadows with them.
	if (!Sea)
	{
		return;
	}
	TInlineComponentArray<UPrimitiveComponent*> Parts(Sea);
	for (UPrimitiveComponent* C : Parts)
	{
		const FString Piece = C->GetName().Mid(3); // after "SM_" or "PM_"
		auto Is = [&Piece](const TCHAR* Prefix) { return Piece.StartsWith(Prefix); };
		// 0.2.4: the seabed casts no shadow. It was shadowing itself in dark saw-edged patches (0.2.2 and 0.2.3
		// tests: only stopping its shadow removed them; drawing its shadow at full detail didn't). Rocks, the wreck
		// and fish still shadow the sand. -FTOff=floorfix gives the seabed its shadow back, for comparison.
		if (!IsOff(TEXT("floorfix")) && Is(TEXT("Floor_")))
		{
			C->SetCastShadow(false);
		}
		if (IsOff(TEXT("rockshadow")) && (Is(TEXT("Rock_")) || Is(TEXT("Arch_")) || Is(TEXT("Cave_"))))
		{
			C->SetCastShadow(false);
		}
		if ((IsOff(TEXT("kelp")) && Is(TEXT("Kelp_")))
			|| (IsOff(TEXT("coral")) && (Is(TEXT("Reef")) || Is(TEXT("Coral")) || Is(TEXT("Soft")) || Is(TEXT("Scan_")) || Is(TEXT("Kina_")) || Is(TEXT("Crawlers_"))))
			|| (IsOff(TEXT("wreck")) && Is(TEXT("Wreck_"))))
		{
			C->SetVisibility(false);
		}
	}
}

void AFishtankGameMode::SpawnWater()
{
	UWorld* World = GetWorld();
	const float Density = GetDefault<UFishtankSettings>()->WaterDensity;
	// 0.3.3: the light shafts (volumetric fog) only at quality level 2 (was: not on a phone).
	const bool bNoShafts = FishtankQuality::Level() < 2;

	// The sun, high and a little to the north, its light rippling through the surface. The light function also
	// dims it with depth, so the drop-off is dark and the shallows are bright. (M_SeaCaustics traces each point back
	// to the surface along this direction, so if the sun moves, change the numbers there too.)
	// 0.3.0: brighter and whiter, since the caustics now dim the light between their bright lines more; the light
	// shafts in the water are stronger, and rock shades them, except on a phone, where that costs too much.
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-62.f, 70.f, 0.f));
	if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
	{
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensity(14.f);
		L->SetLightColor(SunColour);
		// 0.3.3: the shafts a little less strong close up (was 4), as the water near the camera reads clearer now.
		L->SetVolumetricScatteringIntensity(bNoShafts ? 2.5f : 3.5f);
		L->bCastVolumetricShadow = !bNoShafts;
		L->SetDynamicShadowDistanceMovableLight(9000.f);
		// How wide the sun is, which sets how soft its shadows are. 0.1.x used 4 degrees for soft underwater
		// shadows, but the 0.2.2 tests showed dark saw-edged patches on open sand that went away only with
		// the virtual shadow maps off: their ray-marched soft shadows search a wider cone the wider the sun,
		// and on the bumpy floor that cone finds the floor itself. 1 degree (0.5 is the real sun). 0.3.3: 2.5
		// degrees, for soft underwater shadows again: the seabed has cast no shadow since 0.2.4 (see SunAngle).
		L->LightSourceAngle = SunAngle;
		// 0.3.4: shadows a fifth lighter than full (Unreal 5's "Shadow Amount", set by name, with a warning in the log if
		// this engine has no such setting): under water, light scattered in the water fills every shadow, and the hard
		// dark shadows on the sand (seen through the boat's glass) read as holes.
		SetFloatByName(L, TEXT("ShadowAmount"), 0.8f);
		// Two directional lights compete for forward shading (Unreal warns on screen); the sun takes priority over
		// the fill. Set by name, so this compiles whether or not the property is public in this engine version.
		if (FIntProperty* Prio = FindFProperty<FIntProperty>(L->GetClass(), TEXT("ForwardShadingPriority")))
		{
			Prio->SetPropertyValue_InContainer(L, 1);
		}
		if (!IsOff(TEXT("caustics")))
		{
			L->SetLightFunctionMaterial(SeaMeshAsset::LoadMaterial(TEXT("M_SeaCaustics")));
			L->SetLightFunctionScale(FVector(700.f, 700.f, 700.f));
		}
		L->MarkRenderStateDirty();
	}

	// Light from the water all round: a dome above the sea, bright overhead and dark below, that the sky light sees.
	{
		FSeaMesh Dome = SeaShapes::Rock(FVector3f(400000.f), 1, 0.f, 3);
		for (int32 k = 0; k + 2 < Dome.I.Num(); k += 3)
		{
			Swap(Dome.I[k + 1], Dome.I[k + 2]); // face inward
		}
		Dome.ComputeNormals();
		AStaticMeshActor* DomeActor = World->SpawnActor<AStaticMeshActor>();
		DomeActor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		DomeActor->GetStaticMeshComponent()->SetStaticMesh(SeaMeshAsset::MakeTransient(Dome, nullptr, DomeActor, false));
		DomeActor->GetStaticMeshComponent()->SetMaterial(0, SeaMeshAsset::LoadMaterial(TEXT("M_SeaDome")));
		DomeActor->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DomeActor->GetStaticMeshComponent()->SetCastShadow(false);
		DomeActor->GetStaticMeshComponent()->SetVisibility(!IsOff(TEXT("dome")));
	}
	// The sky light is set up before it is spawned: real-time capture switched on after a light exists can be
	// missed by the renderer, and then shaded rock gets no light from the water at all and shows black.
	ASkyLight* Sky = World->SpawnActorDeferred<ASkyLight>(ASkyLight::StaticClass(), FTransform::Identity);
	if (USkyLightComponent* S = Sky->GetLightComponent())
	{
		S->SetMobility(EComponentMobility::Movable);
		S->bRealTimeCapture = true;
		S->Intensity = 1.9f;
		S->LowerHemisphereColor = FLinearColor(0.02f, 0.07f, 0.15f);
		S->bLowerHemisphereIsBlack = false;
		S->LightColor = SkyTint.ToFColor(true);
	}
	Sky->FinishSpawning(FTransform::Identity);
	if (USkyLightComponent* S = Sky->GetLightComponent())
	{
		SkyLight = S;
		S->MarkRenderStateDirty();
		S->RecaptureSky();
	}

	// Water scatters light sideways and up as well as down, so nothing in it is truly black. A soft light from
	// the open sea, casting no shadow, lifts the shaded sides of rock, the inside of the arch and the wreck.
	ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(12.f, 250.f, 0.f));
	if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Fill->GetLightComponent()))
	{
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensity(FillIntensity);
		L->SetLightColor(FillColour);
		L->SetCastShadows(false);
		L->SetVolumetricScatteringIntensity(0.f);
		L->SetAtmosphereSunLight(false);
		L->SetVisibility(!IsOff(TEXT("fill")));
		L->MarkRenderStateDirty();
		FillLight = L;
	}

	// The water itself: clear and blue, thick enough that the far side of the bay fades out, denser in the deep
	// (SetDepthLight sets the density and colour from how deep the camera is). 0.3.0: thinner and bluer than the
	// 0.2.x teal, and the volumetric fog scatters more of the sun forward, so the light shafts show.
	AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (UExponentialHeightFogComponent* F = Fog->GetComponent())
	{
		WaterFog = F;
		F->SetFogDensity(ShallowFog * Density);
		F->SetFogHeightFalloff(0.03f);
		F->SetFogInscatteringColor(ShallowWater);
		F->SetFogMaxOpacity(FogMostHidden);
		F->SetStartDistance(FogClear);
		// 0.3.1: no volumetric fog on a phone. It was the light shafts' cost there: a grid of cells through the
		// water, each lit by the sun through the caustics light function, every frame. The phone keeps the plain
		// height fog (a little brighter, PhoneFogLift) and the caustics on the bottom.
		F->SetVolumetricFog(!IsOff(TEXT("volfog")) && !bNoShafts);
		F->SetVolumetricFogScatteringDistribution(0.75f);
		// 0.3.3: bluer (was 150, 215, 255), since the sun is warmer now: the far water stays a clear deep blue.
		F->SetVolumetricFogAlbedo(FColor(120, 196, 255));
		// 0.3.3: the volumetric fog (the light shafts) also starts out from the camera and fades in, as the height fog
		// does (Unreal 5.1 and later; by name, with a warning in the log if this engine has no such setting).
		SetFloatByName(F, TEXT("VolumetricFogStartDistance"), FogClear * 0.6f);
		SetFloatByName(F, TEXT("VolumetricFogNearFadeInDistance"), FogClear);
		// 0.3.4: 0.7 (was 0.8), with the thinner height fog above.
		F->SetVolumetricFogExtinctionScale(0.7f * Density);
		// The shafts reach further on a PC; a phone works out a shorter stretch of water.
		F->SetVolumetricFogDistance(bNoShafts ? 3500.f : 8000.f);
		F->SetVisibility(!IsOff(TEXT("fog")));
		F->MarkRenderStateDirty();
	}

	// The surface seen from below.
	{
		AStaticMeshActor* Surface = World->SpawnActor<AStaticMeshActor>(FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator);
		Surface->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Surface->GetStaticMeshComponent()->SetStaticMesh(SeaMeshAsset::MakeTransient(SeaShapes::Plane(80000.f, 64), nullptr, Surface, false));
		Surface->GetStaticMeshComponent()->SetMaterial(0, SeaMeshAsset::LoadMaterial(TEXT("M_SeaSurface")));
		Surface->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Surface->GetStaticMeshComponent()->SetCastShadow(false);
		Surface->GetStaticMeshComponent()->SetVisibility(!IsOff(TEXT("surface")));
	}

	// The camera's look: exposure held in a band so the deep reads as deep, colour rich (0.3.0: brighter and more
	// saturated, with a lighter vignette, for the bright reef of the art spec).
	Post = World->SpawnActor<APostProcessVolume>();
	Post->bUnbound = true;
	FPostProcessSettings& P = Post->Settings;
	P.bOverride_AutoExposureBias = true;
	P.AutoExposureBias = 1.3f; // Unreal's own default is 1; 0 is a full stop darker
	P.bOverride_AutoExposureMethod = true;
	P.AutoExposureMethod = AEM_Histogram;
	P.bOverride_AutoExposureMinBrightness = true;
	P.AutoExposureMinBrightness = -1.f;
	P.bOverride_AutoExposureMaxBrightness = true;
	P.AutoExposureMaxBrightness = 4.f;
	P.bOverride_AutoExposureSpeedUp = true;
	P.AutoExposureSpeedUp = 1.5f;
	P.bOverride_AutoExposureSpeedDown = true;
	P.AutoExposureSpeedDown = 1.f;
	// Little motion blur: a beating tail close to the camera smeared into streaks.
	P.bOverride_MotionBlurAmount = true;
	P.MotionBlurAmount = 0.2f;
	P.bOverride_BloomIntensity = true;
	P.BloomIntensity = 0.65f;
	P.bOverride_VignetteIntensity = true;
	P.VignetteIntensity = 0.4f;
	P.bOverride_ColorSaturation = true;
	P.ColorSaturation = FVector4(1.22f, 1.22f, 1.22f, 1.f);
	P.bOverride_ColorContrast = true;
	P.ColorContrast = FVector4(1.05f, 1.05f, 1.05f, 1.f);
	P.bOverride_WhiteTemp = true;
	P.WhiteTemp = 7200.f;
	P.bOverride_SceneFringeIntensity = true;
	// 0.3.4: 0.2 (was 0.6): the colour fringe blurred every edge towards the corners, part of the soft look.
	P.SceneFringeIntensity = 0.2f;
	// 0.3.3: Unreal's default 1 (was 1.5): Lumen lights its scene of surfaces at a coarser grain; its bounced light under
	// the water is soft anyway. Expected saving about 0.3 to 1 ms.
	P.bOverride_LumenSceneLightingQuality = true;
	P.LumenSceneLightingQuality = 1.f;

	// 0.2.1 colour fix. The 0.2.0 colour test showed the green cast is Lumen's bounced light lighting the
	// volumetric fog: with Lumen off the start view is the deep teal of the 0.1.8 editor shots (mid 0,120,133),
	// but Lumen off everywhere also turns the fish's top fins black. So Lumen stays on for rock, sand and fish,
	// and only its light into the fog is switched off. -FTOff=foglumen puts the old look back for comparison.
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.TranslucencyVolume.Enable")))
	{
		V->Set(IsOff(TEXT("foglumen")) ? 1 : 0, ECVF_SetByGameSetting);
	}

	// 0.1.9 test switches (see -FTOff in the header).
	if (IsOff(TEXT("lumen")))
	{
		P.bOverride_DynamicGlobalIlluminationMethod = true;
		P.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
		P.bOverride_ReflectionMethod = true;
		P.ReflectionMethod = EReflectionMethod::None;
	}
	if (IsOff(TEXT("fixedexposure")))
	{
		// "Off" here means auto exposure is off: exposure is held at one level, so both runs are measured alike.
		P.AutoExposureMinBrightness = 1.f;
		P.AutoExposureMaxBrightness = 1.f;
	}
	if (IsOff(TEXT("post")))
	{
		Post->bEnabled = false;
	}
}

void AFishtankGameMode::SetDepthLight()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	// About a seventh of the light from the water around is lost for every 5 m down, but never more than 60% of it
	// (0.3.0: gentler than 0.2.x's fifth and 70%, and gentler than real water, as the art spec asks).
	const float Depth = FMath::Max(0.f, -PC->PlayerCameraManager->GetCameraLocation().Z / 100.f);
	const float F = FMath::Clamp(FMath::Exp(-Depth / 34.f), 0.4f, 1.f);
	if (FillLight)
	{
		FillLight->SetIntensity(FillIntensity * F);
	}
	if (SkyLight)
	{
		SkyLight->SetIntensity(IsOff(TEXT("sky")) ? 0.f : 0.6f + 1.3f * F);
	}
	if (WaterFog)
	{
		// Bright clear blue near the surface, deep blue and a little thicker at the drop-off.
		const float Density = GetDefault<UFishtankSettings>()->WaterDensity;
		WaterFog->SetFogInscatteringColor(FMath::Lerp(DeepWater, ShallowWater, F) * (FishtankQuality::Level() < 2 ? PhoneFogLift : 1.f));
		WaterFog->SetFogDensity(FMath::Lerp(DeepFog, ShallowFog, F) * Density);
	}
	// Auto exposure would brighten the deep straight back up; hold it down from +1.3 (Unreal's default is +1),
	// by under a stop at the bottom of the drop-off, so going deeper looks darker but stays readable.
	if (Post)
	{
		Post->Settings.AutoExposureBias = 1.3f - 1.1f * (1.f - F);
	}
}

void AFishtankGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	SetDepthLight();
	ApplyStartSwitches();
	if (ShotPath.IsEmpty())
	{
		return;
	}
	// Screenshot and leave: let the sea settle and the exposure adapt first.
	Clock += Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	// 0.3.0: a test trip (-FTMapGo) only starts from the -FTCam spot, and aboard the boat the camera is the boat's,
	// so neither is held there.
	if (bShotCam && !bStartMapGo && !bStartDrag && PC && PC->GetPawn())
	{
		AFishPawn* Fish = Cast<AFishPawn>(PC->GetPawn());
		if (Fish && !Fish->IsAboard())
		{
			Fish->HoldAt(ShotSpot, ShotView);
		}
	}
	// -FTHero: the detail fish side-on, 45 cm in front of the camera, a little below the middle of the picture.
	if (Hero && PC && PC->PlayerCameraManager)
	{
		const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
		const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
		const FRotationMatrix R(CamRot);
		Hero->SetActorLocation(CamLoc + R.GetUnitAxis(EAxis::X) * 45.f - R.GetUnitAxis(EAxis::Z) * 2.f);
		// Nose to the left of the picture, flank to the camera.
		Hero->SetActorRotation(FRotator(0.f, CamRot.Yaw - 90.f, 0.f));
	}
	if (ShotStage == 0 && Clock > 3.f)
	{
		FrameTimes.Add(Dt);
	}
	if (ShotStage == 0 && Clock > 8.f)
	{
		WriteSettingsNote();
		FScreenshotRequest::RequestScreenshot(ShotPath, bShotHud, false);
		ShotStage = 1;
	}
	else if (ShotStage == 1 && Clock > 11.f)
	{
		ShotStage = 2;
		FPlatformMisc::RequestExit(false, TEXT("Fishtank screenshot taken"));
	}
}

void AFishtankGameMode::ApplyStartSwitches()
{
	if (bStartDone)
	{
		return;
	}
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AFishPawn* Fish = PC ? Cast<AFishPawn>(PC->GetPawn()) : nullptr;
	if (!Fish)
	{
		return; // not in yet: try again next frame
	}
	bStartDone = true;
	if (StartView >= 0)
	{
		Fish->SetView(StartView);
	}
	if (bStartMapGo)
	{
		if (bShotCam)
		{
			Fish->HoldAt(ShotSpot, ShotView);
			Fish->LetGo();
		}
		Fish->TravelTo(StartMapGo);
	}
	// 0.3.2: -FTDrag swims from the -FTCam spot, as -FTMapGo does.
	if (bStartDrag)
	{
		if (bShotCam && !bStartMapGo)
		{
			Fish->HoldAt(ShotSpot, ShotView);
			Fish->LetGo();
		}
		Fish->SetFakeDrag(StartDrag, StartDragFor);
	}
	if (bStartBoat)
	{
		Fish->BoardBoat();
		if (!Fish->IsAboard())
		{
			UE_LOG(LogFishtank, Warning, TEXT("-FTBoat: there is no boat to board (-FTOff=boat, or the layout didn't load)"));
		}
	}
}

void AFishtankGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	Super::EndPlay(Reason);
	// 0.1.8: the packaged game's window closed but the program stayed running for 20 to 90 seconds. Nothing is saved
	// on the way out, so when a player quits, the program ends at once. The editor itself is never ended this way.
	if (Reason == EEndPlayReason::Quit && !GIsEditor)
	{
		FPlatformMisc::RequestExit(true, TEXT("Fishtank quit"));
	}
}

void AFishtankGameMode::WriteSettingsNote() const
{
	static const TCHAR* Names[] = {
		TEXT("sg.ResolutionQuality"), TEXT("sg.ViewDistanceQuality"), TEXT("sg.ShadowQuality"), TEXT("sg.GlobalIlluminationQuality"),
		TEXT("sg.ReflectionQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"),
		TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"), TEXT("r.ScreenPercentage"), TEXT("r.DynamicGlobalIlluminationMethod"),
		TEXT("r.ReflectionMethod"), TEXT("r.Lumen.DiffuseIndirect.Allow"), TEXT("r.Lumen.TraceMeshSDFs"), TEXT("r.DistanceFields"),
		TEXT("r.Nanite"), TEXT("r.Shadow.Virtual.Enable"), TEXT("r.Shadow.NaniteLODBias"), TEXT("r.VolumetricFog"), TEXT("r.VolumetricFog.GridPixelSize"),
		TEXT("r.VolumetricFog.GridSizeZ"), TEXT("r.VolumetricFog.HistoryWeight"), TEXT("r.Fog"), TEXT("r.EyeAdaptationQuality"),
		TEXT("r.DefaultFeature.AutoExposure"), TEXT("r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange"),
		TEXT("r.Tonemapper.Quality"), TEXT("r.HDR.EnableHDROutput"), TEXT("r.SkyLight.RealTimeReflectionCapture"),
		TEXT("r.AntiAliasingMethod"), TEXT("r.MotionBlurQuality"), TEXT("r.SceneColorFringeQuality"), TEXT("r.BloomQuality"),
		TEXT("r.Lumen.HardwareRayTracing"), TEXT("r.RayTracing"), TEXT("r.Substrate"), TEXT("r.LightFunctionQuality"),
		TEXT("r.VolumetricFog.LightFunction"), TEXT("r.SkyLight.RealTimeReflectionCapture.TimeSlice"), TEXT("r.Lumen.ScreenProbeGather"),
		TEXT("r.Lumen.TranslucencyVolume.Enable"), TEXT("r.Lumen.ScreenProbeGather.DownsampleFactor"),
		TEXT("r.Shadow.Virtual.SMRT.ExtrapolateMaxSlopeDirectional"), TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"),
		// 0.3.4: the frame-rate settings by quality level ("(none)" means this engine has no such setting).
		TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"), TEXT("r.Shadow.Virtual.SMRT.SamplesPerRayDirectional"),
		TEXT("r.Lumen.Reflections.Allow"), TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO"), TEXT("r.Tonemapper.Sharpen"),
	};
	FString Note = FString::Printf(TEXT("quality=%d\n"), FishtankQuality::Level());
	Note += FString::Printf(TEXT("build=%s editor=%d rhi=%s featurelevel=%d off=%s\n"),
#if UE_BUILD_SHIPPING
		TEXT("Shipping"),
#elif UE_BUILD_DEVELOPMENT
		TEXT("Development"),
#else
		TEXT("Other"),
#endif
		GIsEditor ? 1 : 0, *FApp::GetGraphicsRHI(), (int32)GetWorld()->GetFeatureLevel(), *FString::Join(Off.Array(), TEXT("+")));
	for (const TCHAR* Name : Names)
	{
		IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		Note += FString::Printf(TEXT("%s=%s\n"), Name, V ? *V->GetString() : TEXT("(none)"));
	}
	if (WaterFog)
	{
		Note += FString::Printf(TEXT("fog.volumetric=%d fog.density=%.4f\n"), WaterFog->bEnableVolumetricFog ? 1 : 0, WaterFog->FogDensity);
	}
	if (Post)
	{
		Note += FString::Printf(TEXT("exposure.bias=%.3f\n"), Post->Settings.AutoExposureBias);
	}
	if (Life)
	{
		Note += FString::Printf(TEXT("fish=%d\n"), Life->CountFish());
	}
	if (Crawlers)
	{
		Note += FString::Printf(TEXT("crawlers=%d\n"), Crawlers->CountCrawlers());
	}
	if (FrameTimes.Num() > 0)
	{
		// Average frames a second, and the slowest 1% of frames as frames a second.
		TArray<float> Sorted = FrameTimes;
		Sorted.Sort();
		float Sum = 0.f;
		for (const float T : Sorted)
		{
			Sum += T;
		}
		const float Slow = Sorted[FMath::Clamp(FMath::FloorToInt(Sorted.Num() * 0.99f), 0, Sorted.Num() - 1)];
		Note += FString::Printf(TEXT("fps.avg=%.1f fps.low1pct=%.1f frames=%d\n"), Sorted.Num() / FMath::Max(Sum, 0.001f), 1.f / FMath::Max(Slow, 0.0001f), Sorted.Num());
	}
	Note += FString::Printf(TEXT("gpu=%s\n"), *FPlatformMisc::GetPrimaryGPUBrand());
	Note += FString::Printf(TEXT("sun.angle=%.2f\n"), SunAngle);
	Note += FString::Printf(TEXT("start.view=%d start.boat=%d start.map=%d start.mapgo=%s\n"), StartView, bStartBoat ? 1 : 0, bStartMap ? 1 : 0,
		bStartMapGo ? *FString::Printf(TEXT("%.0f,%.0f"), StartMapGo.X / 100.0, StartMapGo.Y / 100.0) : TEXT("none"));
	for (const TPair<FString, FString>& C : TestCvars)
	{
		Note += FString::Printf(TEXT("cvar %s=%s\n"), *C.Key, *C.Value);
	}
	Note += SeaMeshAsset::DescribeMaterialLoads();
	FFileHelper::SaveStringToFile(Note, *FPaths::ChangeExtension(ShotPath, TEXT("txt")));
}
