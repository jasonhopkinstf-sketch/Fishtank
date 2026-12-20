#include "FishtankHUD.h"

#include "Engine/Canvas.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "FishPawn.h"
#include "FishtankGameMode.h"
#include "GlassBoat.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "SeaLayout.h"
#include "SeaLife.h"
#include "SeaCrawlers.h"
#include "FishtankSettings.h"

namespace
{
	const FLinearColor Panel(0.f, 0.02f, 0.04f, 0.55f);
	const FLinearColor Ink(0.9f, 0.97f, 1.f, 1.f);
	const FLinearColor Soft(0.65f, 0.8f, 0.85f, 1.f);
	// 0.3.0: the map's markers. A dark edge goes under each so it shows on pale sand as well as deep water.
	const FLinearColor MarkEdge(0.f, 0.f, 0.f, 0.7f);
	const FLinearColor SchoolColour(1.f, 0.85f, 0.15f, 1.f);
	const FLinearColor OctopusColour(0.95f, 0.4f, 0.9f, 1.f);
	const FLinearColor SharkColour(0.95f, 0.97f, 1.f, 1.f);
	const FLinearColor BoatColour(0.35f, 0.95f, 1.f, 1.f);
	const FLinearColor TargetColour(0.35f, 1.f, 0.45f, 1.f);

	const AFishtankGameMode* ModeOf(const UWorld* World)
	{
		return World ? World->GetAuthGameMode<AFishtankGameMode>() : nullptr;
	}

	const FSeaLayout* LayoutOf(const UWorld* World)
	{
		const AFishtankGameMode* Mode = ModeOf(World);
		return Mode ? Mode->GetLayout() : nullptr;
	}

	bool TakingShot(const UWorld* World)
	{
		const AFishtankGameMode* Mode = World ? World->GetAuthGameMode<AFishtankGameMode>() : nullptr;
		return Mode && Mode->IsTakingShot();
	}
}

AFishtankHUD::AFishtankHUD()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AFishtankHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bPhone = FishtankPhone::IsPhone();
	// 0.3.1: -FTMap opens the big map at the start, for screenshots.
	if (!bStartMapRead)
	{
		if (const AFishtankGameMode* Mode = ModeOf(GetWorld()))
		{
			bStartMapRead = true;
			bBigMap = bBigMap || Mode->StartsWithBigMap();
		}
	}
	if (PlayerOwner)
	{
		if (PlayerOwner->WasInputKeyJustPressed(EKeys::H))
		{
			HelpLevel = HelpLevel == 1 ? 2 : (HelpLevel == 2 ? 0 : 1);
		}
		if (PlayerOwner->WasInputKeyJustPressed(EKeys::M) || PlayerOwner->WasInputKeyJustPressed(EKeys::Tab))
		{
			bBigMap = !bBigMap;
		}
		if (PlayerOwner->WasInputKeyJustPressed(EKeys::F))
		{
			bShowFps = !bShowFps;
		}
		// 0.3.0: a click on the big map picks a spot to swim to; a click off it puts the map away.
		if (!bPhone && bBigMap && PlayerOwner->WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			float Mx = 0.f, My = 0.f;
			if (PlayerOwner->GetMousePosition(Mx, My))
			{
				const FVector2D At(Mx, My);
				if (BigMapBox.bIsValid && BigMapBox.IsInside(At))
				{
					PickSpot(At);
				}
				else
				{
					bBigMap = false;
				}
			}
		}
		// 0.3.0: on a PC the mouse pointer shows while the big map is open, so a spot can be clicked, and goes
		// away again with the map, so the mouse turns the fish as before.
		if (!bPhone && bBigMap != bMapPointer)
		{
			bMapPointer = bBigMap;
			PlayerOwner->bShowMouseCursor = bBigMap;
			if (bBigMap)
			{
				FInputModeGameAndUI Mode;
				Mode.SetHideCursorDuringCapture(false);
				Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				PlayerOwner->SetInputMode(Mode);
			}
			else
			{
				PlayerOwner->SetInputMode(FInputModeGameOnly());
				if (FSlateApplication::IsInitialized())
				{
					FSlateApplication::Get().SetAllUserFocusToGameViewport();
				}
			}
		}
	}
	// 0.2.7: on a phone there are no keys, so a tap does it: on the small map for the big map (and anywhere to put
	// it away), on the help box to hide it, and on the hint to bring it back. 0.3.0: a tap on the big map picks a
	// spot to swim to (the map stays open to watch the trip); a tap off it puts it away. 0.3.2: a finger that goes
	// down anywhere else steers the fish (aboard the boat, looks round) until it lifts; the drag goes to the fish.
	if (PlayerOwner && bPhone)
	{
		float Tx = 0.f, Ty = 0.f;
		bool bDown = false;
		PlayerOwner->GetInputTouchState(ETouchIndex::Touch1, Tx, Ty, bDown);
		const FVector2D At(Tx, Ty);
		AFishPawn* Fish = Cast<AFishPawn>(PlayerOwner->GetPawn());
		if (bDown && !bTouchWasDown)
		{
			bSteerTouch = false;
			if (bBigMap)
			{
				if (BigMapBox.bIsValid && BigMapBox.IsInside(At))
				{
					PickSpot(At);
				}
				else
				{
					bBigMap = false;
				}
			}
			else if (Fish && Fish->IsAboard() && LeaveBox.bIsValid && LeaveBox.IsInside(At))
			{
				Fish->LeaveBoat();
			}
			else if (Fish && Fish->CanBoard() && BoardBox.bIsValid && BoardBox.IsInside(At))
			{
				Fish->BoardBoat();
			}
			else if (MapBox.bIsValid && MapBox.IsInside(At))
			{
				bBigMap = true;
			}
			else if (Fish && !Fish->IsAboard() && ViewBox.bIsValid && ViewBox.IsInside(At))
			{
				Fish->NextView();
			}
			else if (HelpBox.bIsValid && HelpBox.IsInside(At))
			{
				HelpLevel = HelpLevel == 1 ? 2 : (HelpLevel == 2 ? 0 : 1);
			}
			else
			{
				bSteerTouch = true;
				SteerStart = At;
			}
		}
		if (!bDown)
		{
			bSteerTouch = false;
		}
		if (bSteerTouch)
		{
			SteerNow = At;
		}
		if (Fish)
		{
			Fish->SetTouchDrag(bSteerTouch, bSteerTouch ? (SteerNow - SteerStart) / FMath::Max(LastClipY, 1.f) : FVector2D::ZeroVector);
		}
		bTouchWasDown = bDown;
	}
	HintTime += DeltaSeconds;
	// 0.3.0: when the camera view changes (V, the View tap, or -FTView), its name shows for 2 seconds.
	if (const AFishPawn* Fish = PlayerOwner ? Cast<AFishPawn>(PlayerOwner->GetPawn()) : nullptr)
	{
		if (Fish->GetView() != ShownView)
		{
			ShownView = Fish->GetView();
			ViewNameTime = 2.f;
		}
	}
	ViewNameTime = FMath::Max(0.f, ViewNameTime - DeltaSeconds);
	SmoothDt = FMath::Lerp(SmoothDt, FMath::Max(DeltaSeconds, 0.0001f), 0.05f);
}

void AFishtankHUD::PickSpot(const FVector2D& Screen)
{
	AFishPawn* Fish = PlayerOwner ? Cast<AFishPawn>(PlayerOwner->GetPawn()) : nullptr;
	const FVector2D Box = BigMapBox.GetSize();
	if (!Fish || Box.X <= 0.0 || Box.Y <= 0.0)
	{
		return;
	}
	// The map drawn backwards (see DrawMap's ToScreen): from the picture to the sea.
	const FVector2D Span = MapArea.GetSize();
	const FVector2D Spot(MapArea.Max.X - (Screen.X - BigMapBox.Min.X) / Box.X * Span.X, MapArea.Max.Y - (Screen.Y - BigMapBox.Min.Y) / Box.Y * Span.Y);
	Fish->TravelTo(Spot);
}

void AFishtankHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || TakingShot(GetWorld()))
	{
		return;
	}
	// Sized for the screen: everything is laid out for 1080 lines and scaled.
	// 0.2.1: text was too small on a laptop. 0.3.4: and far too small on the Fold, whose screens pack two to three
	// times a laptop's pixels into each inch: on a phone the scale is larger, growing with the screen's height but
	// more slowly than it (the square root), so the tall inner screen's text isn't twice the outer one's, and never
	// below 1.1.
	const bool bPhone = FishtankPhone::IsPhone();
	const float Scale = bPhone ? FMath::Max(1.9f * FMath::Sqrt(Canvas->ClipY / 1080.f), 1.1f) : FMath::Max(Canvas->ClipY / 1080.f * 1.4f, 0.8f);
	HudScale = Scale;
	// The small map: its 0.3.3 size, but never more than 30% of the screen's height (the phone's larger scale).
	MiniMapSize = FMath::Min(230.f * Scale, Canvas->ClipY * 0.3f);
	LastClipY = Canvas->ClipY;
	if (const FSeaLayout* Layout = LayoutOf(GetWorld()))
	{
		if (!MapPicture)
		{
			MakeMapPicture(*Layout);
		}
		if (bBigMap)
		{
			// 0.3.0: a little smaller on a phone, to keep clear of the thumb sticks in the bottom corners.
			float Size = FMath::Min(Canvas->ClipY * (bPhone ? 0.72f : 0.8f), Canvas->ClipX * 0.92f);
			// 0.3.3: on a near-square screen (the Fold opened out) the legend had no room beside the map and sat on it,
			// over markers and names. The map shrinks a little (to 60% of the height at the least) until it fits.
			for (int32 Try = 0; Try < 12 && Size > Canvas->ClipY * 0.6f; ++Try)
			{
				const float Ts = MapTextScale(Size);
				const float Room = (Canvas->ClipX - Size) * 0.5f - Size * 0.03f - 8.f * Ts - 4.f;
				if (Room >= LegendSize(Ts).X)
				{
					break;
				}
				Size *= 0.96f;
			}
			const float Bx = (Canvas->ClipX - Size) * 0.5f, By = (Canvas->ClipY - Size) * 0.5f;
			DrawMap(*Layout, Bx, By, Size, true);
			BigMapBox = FBox2D(FVector2D(Bx, By), FVector2D(Bx + Size, By + Size));
		}
		else
		{
			const float Size = MiniMapSize;
			DrawMap(*Layout, Canvas->ClipX - Size - 20.f * Scale, 20.f * Scale, Size, false);
			// The tap box takes in the depth and "Tap: big map" lines under it (up to two lines, DrawMap).
			MapBox = FBox2D(FVector2D(Canvas->ClipX - Size - 20.f * Scale, 20.f * Scale), FVector2D(Canvas->ClipX - 20.f * Scale, 20.f * Scale + Size * 1.06f + 56.f * Scale));
		}
	}
	// 0.2.7: the frame rate always shows on a phone for now, so a slow phone reads as slow, not as stuck. Top
	// middle, clear of the thumb sticks.
	if (bShowFps || bPhone)
	{
		const FString Fps = FString::Printf(TEXT("%.0f frames a second"), 1.f / SmoothDt);
		float Fw = 0.f, Fh = 0.f;
		GetTextSize(Fps, Fw, Fh, GEngine->GetMediumFont(), Scale * 1.2f);
		float Fx = bPhone ? (Canvas->ClipX - Fw) * 0.5f : 20.f * Scale;
		// 0.3.4: with the phone's larger text, kept to the right of the help box (last frame's) if they would touch.
		if (bPhone && HelpBox.bIsValid && Fx < HelpBox.Max.X + 16.f * Scale)
		{
			Fx = static_cast<float>(HelpBox.Max.X) + 16.f * Scale;
		}
		DrawText(Fps, Ink, Fx, 20.f * Scale, GEngine->GetMediumFont(), Scale * 1.2f);
	}
	// 0.3.0 glass-bottom boat: by it at the surface, the prompt to board; aboard, how to leave and look around.
	const AFishPawn* Fish = PlayerOwner ? Cast<AFishPawn>(PlayerOwner->GetPawn()) : nullptr;
	BoardBox = FBox2D(ForceInit);
	LeaveBox = FBox2D(ForceInit);
	ViewBox = FBox2D(ForceInit);
	if (Fish && Fish->IsAboard())
	{
		LeaveBox = DrawBoatPrompt(bPhone ? TEXT("Leave boat") : TEXT("B  leave the boat      Look around:  mouse, touchpad or arrow keys"), Scale);
	}
	else if (Fish && Fish->CanBoard())
	{
		// 0.3.1: B boards on a PC (E turned right and boarded at once); a tap on a phone.
		BoardBox = DrawBoatPrompt(bPhone ? TEXT("Tap to board the boat") : TEXT("Press B to board the boat"), Scale);
	}
	// 0.3.0: on a phone, a small View tap box at the top, just left of the small map, changes the camera view (not
	// aboard the boat, which has its own). Clear of the help box on the left and the frame rate in the middle.
	if (bPhone && !(Fish && Fish->IsAboard()))
	{
		const TCHAR* ViewLabel = TEXT("View");
		float Vw = 0.f, Vh = 0.f;
		GetTextSize(ViewLabel, Vw, Vh, GEngine->GetMediumFont(), Scale * 1.2f);
		const float MapLeft = Canvas->ClipX - MiniMapSize - 20.f * Scale; // as the small map is placed above
		const float Vx = MapLeft - 40.f * Scale - Vw, Vy = 20.f * Scale + 14.f * Scale;
		const float Margin = 14.f * Scale;
		DrawRect(Panel, Vx - Margin, Vy - Margin * 0.6f, Vw + 2.f * Margin, Vh + 1.2f * Margin);
		DrawText(ViewLabel, Ink, Vx, Vy, GEngine->GetMediumFont(), Scale * 1.2f);
		ViewBox = FBox2D(FVector2D(Vx - Margin, Vy - Margin * 0.6f), FVector2D(Vx + Vw + Margin, Vy + Vh + Margin * 0.6f));
	}
	// The view's name, for 2 seconds after it changes, a third of the way down the screen.
	if (ViewNameTime > 0.f)
	{
		const FString Name = FString::Printf(TEXT("View: %s"), AFishPawn::ViewName(ShownView));
		float Nw = 0.f, Nh = 0.f;
		GetTextSize(Name, Nw, Nh, GEngine->GetMediumFont(), Scale * 1.6f);
		const float Nx = (Canvas->ClipX - Nw) * 0.5f, Ny = Canvas->ClipY * 0.3f;
		const FLinearColor Fade(1.f, 1.f, 1.f, FMath::Clamp(ViewNameTime / 0.5f, 0.f, 1.f));
		DrawRect(Panel * Fade, Nx - 16.f * Scale, Ny - 8.f * Scale, Nw + 32.f * Scale, Nh + 16.f * Scale);
		DrawText(Name, Ink * Fade, Nx, Ny, GEngine->GetMediumFont(), Scale * 1.6f);
	}
	// 0.3.1: no help while the big map is open; it covered the map's lower left and its depth line.
	HelpBox = FBox2D(ForceInit);
	if (bBigMap)
	{
		return;
	}
	// 0.3.2: the steering ring and dot, and the first hint.
	DrawSteer(Scale);
	DrawFirstHint(Scale);
	if (HelpLevel > 0)
	{
		DrawControls(Scale, HelpLevel == 2);
	}
	else
	{
		// The hint sits where the help box was: bottom-left on a PC, top-left on a phone (clear of the left stick).
		const TCHAR* Hint = bPhone ? TEXT("Tap here for help") : TEXT("H  help");
		const float Hy = bPhone ? 20.f * Scale : Canvas->ClipY - 40.f * Scale;
		float Hw = 0.f, Hh = 0.f;
		GetTextSize(Hint, Hw, Hh, GEngine->GetMediumFont(), Scale);
		DrawText(Hint, Soft, 20.f * Scale, Hy, GEngine->GetMediumFont(), Scale);
		HelpBox = FBox2D(FVector2D(0.f, Hy - 10.f * Scale), FVector2D(20.f * Scale + Hw + 20.f * Scale, Hy + Hh + 10.f * Scale));
	}
}

void AFishtankHUD::MakeMapPicture(const FSeaLayout& Layout)
{
	const FBox B = Layout.GetBounds();
	MapArea = FBox2D(FVector2D(B.Min.X, B.Min.Y), FVector2D(B.Max.X, B.Max.Y));
	constexpr int32 N = 192;
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(N * N);
	const FLinearColor Sand(0.86f, 0.8f, 0.6f), Shallow(0.3f, 0.75f, 0.78f), Deep(0.02f, 0.12f, 0.3f), Rock(0.33f, 0.3f, 0.27f);
	for (int32 Row = 0; Row < N; ++Row)
	{
		for (int32 Col = 0; Col < N; ++Col)
		{
			// Out to sea is up the picture. 0.2.7: world X runs right to left, so the map is the sea seen from
			// above and not its mirror image (Unreal's Y axis points the other way to a map's); before this, turning
			// left turned the map's arrow right. 0.3.1: so up the picture is north (out to sea), left is west (+X) and
			// right is east (-X). That is the world as you swim it: Unreal's axes are left-handed, so facing out to sea
			// (+Y), +X is on your left. sea.json had called -X west; its words are fixed, the map was right.
			const float X = FMath::Lerp(MapArea.Max.X, MapArea.Min.X, (Col + 0.5f) / N);
			const float Y = FMath::Lerp(MapArea.Max.Y, MapArea.Min.Y, (Row + 0.5f) / N);
			const float Bed = Layout.SeabedZ(X, Y), Top = Layout.GroundZ(X, Y);
			const float Depth = FMath::Max(0.f, -Bed / 100.f); // metres
			FLinearColor C = Depth < 2.f ? FLinearColor::LerpUsingHSV(Sand, Shallow, Depth / 2.f)
				: FLinearColor::LerpUsingHSV(Shallow, Deep, FMath::Clamp((Depth - 2.f) / 45.f, 0.f, 1.f));
			if (Bed > 0.f)
			{
				C = Sand; // the beach
			}
			// Rock standing on the floor shows darker, so reefs and points read as shapes.
			const float Rise = (Top - Bed) / 100.f;
			if (Rise > 0.5f)
			{
				C = FLinearColor::LerpUsingHSV(C, Rock, FMath::Clamp(Rise / 3.f, 0.35f, 0.8f));
			}
			Pixels[Row * N + Col] = C.ToFColor(true);
		}
	}
	MapPicture = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
	if (!MapPicture)
	{
		return;
	}
	MapPicture->Filter = TF_Bilinear;
	MapPicture->SRGB = true;
	FTexture2DMipMap& Mip = MapPicture->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
	Mip.BulkData.Unlock();
	MapPicture->UpdateResource();
}

namespace
{
	/** 0.3.3: the area two boxes share (screen pixels squared), 0 if they don't touch. */
	float OverlapArea(const FBox2D& A, const FBox2D& B)
	{
		const double Ox = FMath::Min(A.Max.X, B.Max.X) - FMath::Max(A.Min.X, B.Min.X);
		const double Oy = FMath::Min(A.Max.Y, B.Max.Y) - FMath::Max(A.Min.Y, B.Min.Y);
		return (Ox > 0.0 && Oy > 0.0) ? static_cast<float>(Ox * Oy) : 0.f;
	}

	/** 0.3.3: how far a marker of each kind reaches from its middle, in R (DrawMarker draws them). */
	FVector2D MarkReach(EMapMark Kind)
	{
		switch (Kind)
		{
		case EMapMark::Octopus: return FVector2D(1.3, 1.3);
		case EMapMark::Shark: return FVector2D(1.4, 1.5);
		case EMapMark::Boat: return FVector2D(1.7, 0.8);
		case EMapMark::Target: return FVector2D(2.3, 2.3);
		default: return FVector2D(1.1, 1.1);
		}
	}
}

float AFishtankHUD::MapTextScale(float Size)
{
	// 0.3.3: a little smaller than 0.3.1's (Size / 400), so the eleven names crowd the map less. It goes with the
	// map's size, so the names cover the same share of the map on any screen, the Fold's included.
	// 0.3.4: 15% larger on a phone, whose screen packs more pixels into each inch.
	return FMath::Max(Size / 450.f, 0.9f) * (FishtankPhone::IsPhone() ? 1.15f : 1.f);
}

FVector2D AFishtankHUD::LegendSize(float TextScale)
{
	UFont* Font = GEngine->GetSmallFont();
	const float Ls = TextScale * 0.8f;
	float W = 0.f;
	for (int32 i = 0; i < NumLegendRows; ++i)
	{
		float Tw = 0.f, Th = 0.f;
		GetTextSize(LegendText(i), Tw, Th, Font, Ls);
		W = FMath::Max(W, Tw);
	}
	const float Margin = 6.f * Ls;
	return FVector2D(W + 26.f * Ls + 2.f * Margin, 20.f * Ls * NumLegendRows + 2.f * Margin);
}

const TCHAR* AFishtankHUD::LegendText(int32 Row)
{
	static const TCHAR* Texts[NumLegendRows] = { TEXT("School of fish"), TEXT("Shark"), TEXT("Octopus"), TEXT("Glass-bottom boat"), TEXT("Swimming to") };
	return Texts[FMath::Clamp(Row, 0, NumLegendRows - 1)];
}

void AFishtankHUD::DrawMap(const FSeaLayout& Layout, float X, float Y, float Size, bool bLabels)
{
	const float Pad = Size * 0.03f;
	DrawRect(Panel, X - Pad, Y - Pad, Size + 2.f * Pad, Size + 2.f * Pad);
	if (MapPicture)
	{
		DrawTexture(MapPicture, X, Y, Size, Size, 0.f, 0.f, 1.f, 1.f);
	}
	const FVector2D Span = MapArea.GetSize();
	auto ToScreen = [&](const FVector2D& W)
	{
		return FVector2D(X + (MapArea.Max.X - W.X) / Span.X * Size, Y + (MapArea.Max.Y - W.Y) / Span.Y * Size);
	};
	UFont* Font = bLabels ? GEngine->GetMediumFont() : GEngine->GetSmallFont();
	// 0.3.4: the small map's text (its depth and "Tap: big map") is the size of the rest of the HUD's; it was 0.9,
	// unreadable on the Fold.
	const float TextScale = bLabels ? MapTextScale(Size) : HudScale;

	// 0.3.0: what lives where, as it moves: the middle of each school of fish, each shark and each octopus, the boat,
	// and where you're swimming to. 0.3.3: gathered first, so the place names can keep clear of them.
	const float Mark = FMath::Max(Size * (bLabels ? 0.01f : 0.016f), 3.f);
	TArray<TPair<EMapMark, FVector2D>> Marks;
	auto MarkAt = [&](EMapMark Kind, const FVector& W)
	{
		if (MapArea.IsInside(FVector2D(W.X, W.Y)))
		{
			Marks.Emplace(Kind, ToScreen(FVector2D(W.X, W.Y)));
		}
	};
	const AFishtankGameMode* Mode = ModeOf(GetWorld());
	if (const ASeaLife* Life = Mode ? Mode->GetLife() : nullptr)
	{
		TArray<FVector> Schools, Sharks;
		Life->GetMapSpots(Schools, Sharks);
		for (const FVector& W : Schools)
		{
			MarkAt(EMapMark::School, W);
		}
		for (const FVector& W : Sharks)
		{
			MarkAt(EMapMark::Shark, W);
		}
	}
	if (const ASeaCrawlers* Crawlers = Mode ? Mode->GetCrawlers() : nullptr)
	{
		for (const FVector& W : Crawlers->GetOctopusSpots())
		{
			MarkAt(EMapMark::Octopus, W);
		}
	}
	if (const AGlassBoat* Boat = Mode ? Mode->GetBoat() : nullptr)
	{
		MarkAt(EMapMark::Boat, Boat->GetActorLocation());
	}
	const AFishPawn* Traveller = PlayerOwner ? Cast<AFishPawn>(PlayerOwner->GetPawn()) : nullptr;
	if (Traveller && Traveller->IsTravelling())
	{
		const FVector2D Goal = Traveller->GetTravelTarget();
		MarkAt(EMapMark::Target, FVector(Goal.X, Goal.Y, 0.0));
	}
	// 0.3.4: markers of one kind that pile up (the schools and sharks round the wreck) become one marker with a count
	// beside it on the big map. Each joins the first group of its kind whose middle is within about two markers
	// across, then groups that have drifted together join up. The boat and where you're swimming to stay apart.
	struct FMarkGroup
	{
		EMapMark Kind = EMapMark::School;
		FVector2D Sum = FVector2D::ZeroVector;
		int32 Count = 0;
		FVector2D Middle() const { return Sum / static_cast<double>(FMath::Max(Count, 1)); }
		// 0.3.4: where it is drawn: its middle, or pushed a little off it to keep clear of the others (below).
		FVector2D At = FVector2D::ZeroVector;
	};
	TArray<FMarkGroup> Groups;
	auto Joins = [](EMapMark Kind) { return Kind != EMapMark::Boat && Kind != EMapMark::Target; };
	{
		// 0.3.4: on the big map markers of one kind join from further apart (about four and a half markers across, was
		// two and a half): round the wreck the sharks and schools still crowded it.
		const double Near = Mark * (bLabels ? 4.5f : 2.6f);
		for (const TPair<EMapMark, FVector2D>& M : Marks)
		{
			FMarkGroup* Into = nullptr;
			if (Joins(M.Key))
			{
				for (FMarkGroup& G : Groups)
				{
					if (G.Kind == M.Key && FVector2D::Distance(G.Middle(), M.Value) < Near)
					{
						Into = &G;
						break;
					}
				}
			}
			if (!Into)
			{
				Into = &Groups.AddDefaulted_GetRef();
				Into->Kind = M.Key;
			}
			Into->Sum += M.Value;
			++Into->Count;
		}
		for (bool bMerged = true; bMerged;)
		{
			bMerged = false;
			for (int32 i = 0; i < Groups.Num() && !bMerged; ++i)
			{
				for (int32 j = i + 1; j < Groups.Num(); ++j)
				{
					if (Groups[i].Kind == Groups[j].Kind && Joins(Groups[i].Kind) && FVector2D::Distance(Groups[i].Middle(), Groups[j].Middle()) < Near)
					{
						Groups[i].Sum += Groups[j].Sum;
						Groups[i].Count += Groups[j].Count;
						Groups.RemoveAt(j);
						bMerged = true;
						break;
					}
				}
			}
		}
	}
	// 0.3.4: markers that still sit on or against each other (a group of sharks beside a school beside an octopus) are
	// pushed apart until about two and a half markers separate them, each by at most three and a half markers from
	// where it really is and staying on the map. The boat and where you're swimming to stay put; the others move round them.
	{
		for (FMarkGroup& G : Groups)
		{
			G.At = G.Middle();
		}
		const double Apart = Mark * 2.6f, MostShift = Mark * 3.5f;
		for (int32 Pass = 0; Pass < 8; ++Pass)
		{
			for (int32 i = 0; i < Groups.Num(); ++i)
			{
				for (int32 j = i + 1; j < Groups.Num(); ++j)
				{
					const bool bMoveI = Joins(Groups[i].Kind), bMoveJ = Joins(Groups[j].Kind);
					if (!bMoveI && !bMoveJ)
					{
						continue;
					}
					FVector2D D = Groups[j].At - Groups[i].At;
					double Len = D.Size();
					if (Len >= Apart)
					{
						continue;
					}
					if (Len < 0.01)
					{
						// Exactly on top of each other: part them along a direction that depends only on which they are.
						const float A = 2.4f * static_cast<float>(i) + 1.3f * static_cast<float>(j);
						D = FVector2D(FMath::Cos(A), FMath::Sin(A));
						Len = 1.0;
					}
					const FVector2D Push = D / Len * (Apart - Len);
					const double ShareI = bMoveI && bMoveJ ? 0.5 : (bMoveI ? 1.0 : 0.0);
					Groups[i].At -= Push * ShareI;
					Groups[j].At += Push * (1.0 - ShareI);
				}
			}
			for (FMarkGroup& G : Groups)
			{
				const FVector2D Off = G.At - G.Middle();
				if (Off.Size() > MostShift)
				{
					G.At = G.Middle() + Off.GetSafeNormal() * MostShift;
				}
				G.At.X = FMath::Clamp(G.At.X, static_cast<double>(X + Mark), static_cast<double>(X + Size - Mark));
				G.At.Y = FMath::Clamp(G.At.Y, static_cast<double>(Y + Mark), static_cast<double>(Y + Size - Mark));
			}
		}
	}
	UFont* CountFont = GEngine->GetSmallFont();
	const float CountScale = FMath::Max(TextScale * 0.75f, 0.8f);
	// Where a group's count goes: just above and to the right of its marker.
	auto CountAt = [Mark](const FMarkGroup& G) { return G.At + FVector2D(Mark * 1.5f, -Mark * 2.4f); };

	// You: where the arrow goes, and its size. 0.3.4: bigger (was 3.5% of the map), so you stand out from the markers.
	const APawn* Me = PlayerOwner ? PlayerOwner->GetPawn() : nullptr;
	const float ArrowLen = FMath::Max(Size * (bLabels ? 0.045f : 0.06f), 11.f);
	const FVector2D MePos = Me ? ToScreen(FVector2D(Me->GetActorLocation().X, Me->GetActorLocation().Y)) : FVector2D::ZeroVector;

	// 0.3.1: the big map's place names, drawn after the markers on a backing. 0.3.3: each is placed where it covers
	// the fewest markers and other names (on its spot, or just above, below or beside it, with a short line back to
	// the spot when it moved), then nudged apart; the legend is placed first so the names keep off it too.
	TArray<FMapLabel> Labels;
	FBox2D Legend(ForceInit);
	const float LabelMargin = 4.f * TextScale;
	if (bLabels)
	{
		auto AddLabel = [&](const FString& Text, const FVector2D& Centre, bool bEdge)
		{
			FMapLabel& L = Labels.AddDefaulted_GetRef();
			L.Text = Text;
			GetTextSize(Text, L.W, L.H, Font, TextScale);
			L.C = Centre;
			L.Anchor = Centre;
			L.bEdge = bEdge;
		};
		// Out to sea is north, up the picture (see MakeMapPicture), and the beach south. These two go first: they
		// can only slide along the map's edge.
		AddLabel(TEXT("Open sea (north)"), FVector2D(X + Size * 0.5f, Y + 22.f * TextScale), true);
		AddLabel(TEXT("Beach (south)"), FVector2D(X + Size * 0.5f, Y + Size - 22.f * TextScale), true);
		// 0.3.4: one name per place. Landmarks that share a name and sit in the same area (within a fifth of the map
		// of each other) are one name at their middle; two of a name in different areas are told apart by which is
		// west and which east (or north and south) of the other, and three or more are numbered west to east.
		struct FNamed
		{
			FString Text;
			FVector2D Sum = FVector2D::ZeroVector;
			int32 Count = 0;
			FVector2D Middle() const { return Sum / static_cast<double>(FMath::Max(Count, 1)); }
		};
		TArray<FNamed> Named;
		for (const FSeaLandmark& L : Layout.GetLandmarks())
		{
			const FVector2D At = ToScreen(L.At);
			FNamed* Same = nullptr;
			for (FNamed& N : Named)
			{
				if (N.Text == L.Label && FVector2D::Distance(N.Middle(), At) < Size * 0.2f)
				{
					Same = &N;
					break;
				}
			}
			if (!Same)
			{
				Same = &Named.AddDefaulted_GetRef();
				Same->Text = L.Label;
			}
			Same->Sum += At;
			++Same->Count;
		}
		TArray<bool> Done;
		Done.Init(false, Named.Num());
		for (int32 i = 0; i < Named.Num(); ++i)
		{
			if (Done[i])
			{
				continue;
			}
			TArray<int32> Twins;
			for (int32 j = i; j < Named.Num(); ++j)
			{
				if (!Done[j] && Named[j].Text == Named[i].Text)
				{
					Twins.Add(j);
					Done[j] = true;
				}
			}
			if (Twins.Num() == 1)
			{
				AddLabel(Named[i].Text, Named[i].Middle(), false);
				continue;
			}
			// West is left on the map and north up (MakeMapPicture).
			Twins.Sort([&Named](int32 A, int32 B) { return Named[A].Middle().X < Named[B].Middle().X; });
			const FString& Base = Named[i].Text;
			const FString Lower = Base.Left(1).ToLower() + Base.Mid(1);
			if (Twins.Num() == 2)
			{
				const FVector2D A = Named[Twins[0]].Middle(), B = Named[Twins[1]].Middle();
				if (FMath::Abs(A.X - B.X) >= FMath::Abs(A.Y - B.Y))
				{
					AddLabel(TEXT("West ") + Lower, A, false);
					AddLabel(TEXT("East ") + Lower, B, false);
				}
				else
				{
					const bool bAUp = A.Y < B.Y;
					AddLabel((bAUp ? TEXT("North ") : TEXT("South ")) + Lower, A, false);
					AddLabel((bAUp ? TEXT("South ") : TEXT("North ")) + Lower, B, false);
				}
			}
			else
			{
				for (int32 k = 0; k < Twins.Num(); ++k)
				{
					AddLabel(FString::Printf(TEXT("%s %d"), *Base, k + 1), Named[Twins[k]].Middle(), false);
				}
			}
		}
		Legend = PlaceLegend(X, Y, Size, Pad, TextScale, Labels);
		TArray<FBox2D> Avoid;
		for (const FMarkGroup& G : Groups)
		{
			const FVector2D Reach = MarkReach(G.Kind) * Mark + FVector2D(3.0, 3.0);
			Avoid.Add(FBox2D(G.At - Reach, G.At + Reach));
			if (G.Count > 1)
			{
				const FVector2D C = CountAt(G);
				Avoid.Add(FBox2D(C - FVector2D(Mark, Mark), C + FVector2D(Mark * 3.f, Mark * 3.f)));
			}
		}
		if (Me)
		{
			Avoid.Add(FBox2D(MePos - FVector2D(ArrowLen, ArrowLen), MePos + FVector2D(ArrowLen, ArrowLen)));
		}
		if (Legend.bIsValid && OverlapArea(Legend, FBox2D(FVector2D(X, Y), FVector2D(X + Size, Y + Size))) > 0.f)
		{
			Avoid.Add(FBox2D(Legend.Min - FVector2D(LabelMargin, LabelMargin), Legend.Max + FVector2D(LabelMargin, LabelMargin)));
		}
		PlaceLabels(Labels, Avoid, FVector2D(X, Y), FVector2D(X + Size, Y + Size), LabelMargin, Mark * 2.f + LabelMargin);
	}

	for (const FMarkGroup& G : Groups)
	{
		// A group's marker a little larger than a lone one, its count on a dark backing (big map only).
		DrawMarker(G.Kind, G.At, G.Count > 1 ? Mark * 1.2f : Mark);
		if (G.Count > 1 && bLabels)
		{
			const FString Num = FString::Printf(TEXT("%d"), G.Count);
			float Cw = 0.f, Ch = 0.f;
			GetTextSize(Num, Cw, Ch, CountFont, CountScale);
			const FVector2D C = CountAt(G);
			const float M = 2.f * CountScale;
			DrawRect(FLinearColor(0.f, 0.02f, 0.04f, 0.8f), C.X - M, C.Y - M * 0.5f, Cw + 2.f * M, Ch + M);
			DrawText(Num, Ink, C.X, C.Y, CountFont, CountScale);
		}
	}

	// You: an arrow pointing the way you face.
	float DepthW = 0.f, DepthH = 0.f;
	if (Me && PlayerOwner)
	{
		const FVector Loc = Me->GetActorLocation();
		const float Yaw = FMath::DegreesToRadians(PlayerOwner->GetControlRotation().Yaw);
		const FVector2D F(-FMath::Cos(Yaw), -FMath::Sin(Yaw)); // screen: up the picture is +Y, left is +X (0.2.7)
		DrawPlayerArrow(MePos, F, ArrowLen);
		const FString DepthText = FString::Printf(TEXT("Depth %d m"), FMath::RoundToInt(FMath::Max(0.f, -Loc.Z / 100.f)));
		GetTextSize(DepthText, DepthW, DepthH, GEngine->GetMediumFont(), TextScale);
		DrawText(DepthText, Ink, X, Y + Size + Size * 0.04f, GEngine->GetMediumFont(), TextScale);
	}

	if (bLabels)
	{
		// 0.3.3: a firmer backing (0.45 in 0.3.1), and for a name that moved off its spot, a thin line back to a dot
		// on the spot.
		const FLinearColor Backing(0.f, 0.02f, 0.04f, 0.68f);
		const FLinearColor Leader(0.85f, 0.95f, 1.f, 0.75f);
		const float M = LabelMargin;
		for (const FMapLabel& L : Labels)
		{
			const FBox2D Box(FVector2D(L.C.X - L.W * 0.5f - M, L.C.Y - L.H * 0.5f - M * 0.5f), FVector2D(L.C.X + L.W * 0.5f + M, L.C.Y + L.H * 0.5f + M * 0.5f));
			if (!L.bEdge && !Box.IsInside(L.Anchor))
			{
				const FVector2D Near(FMath::Clamp(L.Anchor.X, Box.Min.X, Box.Max.X), FMath::Clamp(L.Anchor.Y, Box.Min.Y, Box.Max.Y));
				const float Th = FMath::Max(TextScale, 1.f);
				DrawLine(L.Anchor.X, L.Anchor.Y, Near.X, Near.Y, Leader, Th);
				const float D = FMath::Max(2.f * TextScale, 2.f);
				DrawRect(MarkEdge, L.Anchor.X - D - 1.f, L.Anchor.Y - D - 1.f, 2.f * D + 2.f, 2.f * D + 2.f);
				DrawRect(Leader, L.Anchor.X - D, L.Anchor.Y - D, 2.f * D, 2.f * D);
			}
			DrawRect(Backing, Box.Min.X, Box.Min.Y, Box.Max.X - Box.Min.X, Box.Max.Y - Box.Min.Y);
			DrawText(L.Text, Ink, L.C.X - L.W * 0.5f, L.C.Y - L.H * 0.5f, Font, TextScale);
		}
		// West and east beside the map, outside it (Unreal's axes are left-handed: with north up the picture, the
		// world's +X is on the left, which is west; see MakeMapPicture). 0.3.4: on the same dark backing and in the
		// same colour as the place names (they were pale text straight on the sea, and West was hard to read).
		float Ww = 0.f, Wh = 0.f, Ew = 0.f, Eh = 0.f;
		GetTextSize(TEXT("West"), Ww, Wh, Font, TextScale);
		GetTextSize(TEXT("East"), Ew, Eh, Font, TextScale);
		const float Wx = FMath::Max(2.f + M, X - Pad - Ww - M - 6.f * TextScale);
		const float Ex = FMath::Min(Canvas->ClipX - Ew - M - 2.f, X + Size + Pad + M + 6.f * TextScale);
		const float Wy = Y + (Size - Wh) * 0.5f, Ey = Y + (Size - Eh) * 0.5f;
		DrawRect(Backing, Wx - M, Wy - M * 0.5f, Ww + 2.f * M, Wh + M);
		DrawText(TEXT("West"), Ink, Wx, Wy, Font, TextScale);
		DrawRect(Backing, Ex - M, Ey - M * 0.5f, Ew + 2.f * M, Eh + M);
		DrawText(TEXT("East"), Ink, Ex, Ey, Font, TextScale);
		DrawLegendAt(Legend, Size, TextScale);
		const TCHAR* Pick = FishtankPhone::IsPhone() ? TEXT("Tap a spot to swim there") : TEXT("Click a spot to swim there.  Any key stops.");
		DrawText(Pick, Ink, X, Y - Pad - 34.f * TextScale, GEngine->GetMediumFont(), TextScale);
	}
	if (!bLabels)
	{
		// 0.3.4: the HUD's text size (it was 0.9, tiny on the Fold), at the map's right edge, and on a second line
		// when it would run into the depth.
		const TCHAR* Big = FishtankPhone::IsPhone() ? TEXT("Tap: big map") : TEXT("M  big map");
		float Bw = 0.f, Bh = 0.f;
		GetTextSize(Big, Bw, Bh, GEngine->GetMediumFont(), TextScale);
		float By = Y + Size + Size * 0.04f;
		const float Bx = X + Size - Bw;
		if (DepthW > 0.f && X + DepthW + 12.f * TextScale > Bx)
		{
			By += FMath::Max(DepthH, Bh) * 1.1f;
		}
		DrawText(Big, Ink, Bx, By, GEngine->GetMediumFont(), TextScale);
	}
}

void AFishtankHUD::DrawControls(float Scale, bool bFull)
{
	// 0.3.1: three short lines to start with (the 0.3.0 box had grown to eight and covered much of the lower left);
	// H shows the full list.
	static const TCHAR* PcShort[] = {
		TEXT("WASD  swim,   arrows or mouse  turn"),
		TEXT("M  map,   V  view,   B  boat"),
		TEXT("H  more help"),
	};
	static const TCHAR* PcLines[] = {
		TEXT("Turn:  arrow keys,  or Q and E,  or mouse / touchpad"),
		TEXT("Swim:  W forward,  S back,  A and D sideways"),
		TEXT("Up and down:  Space up,  C or Ctrl down"),
		TEXT("Faster:  hold Shift"),
		TEXT("Map:  M,  then click a spot to swim there (any key stops)"),
		TEXT("Camera view:  V"),
		TEXT("Glass-bottom boat:  swim up under it and press B;  B again to leave"),
		TEXT("Frame rate:  F      Full screen:  F11      Hide help:  H      Quit:  Esc"),
	};
	// 0.3.2: on a phone you drag a finger anywhere to swim. The box sits top-left.
	static const TCHAR* PhoneShort[] = {
		TEXT("Drag anywhere to swim.  Drag up or down to climb or dive."),
		TEXT("Tap the map for the big map"),
		TEXT("Tap here for more help"),
	};
	static const TCHAR* PhoneLines[] = {
		TEXT("Swim:  put a finger down anywhere and drag the way to go"),
		TEXT("Turn:  drag left or right;  further turns harder"),
		TEXT("Up and down:  drag up to climb,  down to dive"),
		TEXT("Speed:  drag further to go faster;  let go to glide to a stop"),
		TEXT("Map:  tap it,  then tap a spot to go there;  a drag stops the trip"),
		TEXT("Camera:  follows you;  tap View for other views"),
		TEXT("Boat:  swim up under it,  tap to board;  drag to look around"),
		TEXT("Hide this:  tap it"),
	};
	// 0.2.7 to 0.3.1: the thumb sticks, still there with the setting bTouchSticks or -FTSticks.
	static const TCHAR* SticksShort[] = {
		TEXT("Left stick  swim,   right stick  turn"),
		TEXT("Tap the map for the big map"),
		TEXT("Tap here for more help"),
	};
	static const TCHAR* SticksLines[] = {
		TEXT("Left stick:  swim forward, back and sideways"),
		TEXT("Right stick:  turn, and look up or down"),
		TEXT("Up and down:  look that way and swim"),
		TEXT("Map:  tap it,  then tap a spot to go there"),
		TEXT("Camera:  tap View"),
		TEXT("Boat:  swim up under it,  tap to board"),
		TEXT("Hide this:  tap it"),
	};
	const bool bPhone = FishtankPhone::IsPhone();
	const bool bSticks = bPhone && FishtankPhone::UseSticks();
	const TCHAR* const* Lines = nullptr;
	int32 Count = 0;
	if (bSticks)
	{
		Lines = bFull ? SticksLines : SticksShort;
		Count = bFull ? static_cast<int32>(UE_ARRAY_COUNT(SticksLines)) : static_cast<int32>(UE_ARRAY_COUNT(SticksShort));
	}
	else if (bPhone)
	{
		Lines = bFull ? PhoneLines : PhoneShort;
		Count = bFull ? static_cast<int32>(UE_ARRAY_COUNT(PhoneLines)) : static_cast<int32>(UE_ARRAY_COUNT(PhoneShort));
	}
	else
	{
		Lines = bFull ? PcLines : PcShort;
		Count = bFull ? static_cast<int32>(UE_ARRAY_COUNT(PcLines)) : static_cast<int32>(UE_ARRAY_COUNT(PcShort));
	}
	UFont* Font = GEngine->GetMediumFont();
	const float Line = 26.f * Scale;
	const float X = 20.f * Scale;
	const float Y = bPhone ? 20.f * Scale + 8.f * Scale : Canvas->ClipY - 20.f * Scale - Line * Count;
	float W = 0.f;
	for (int32 i = 0; i < Count; ++i)
	{
		float Lw = 0.f, Lh = 0.f;
		GetTextSize(Lines[i], Lw, Lh, Font, Scale);
		W = FMath::Max(W, Lw);
	}
	DrawRect(Panel, X - 10.f * Scale, Y - 8.f * Scale, W + 20.f * Scale, Line * Count + 12.f * Scale);
	HelpBox = FBox2D(FVector2D(X - 10.f * Scale, Y - 8.f * Scale), FVector2D(X + W + 10.f * Scale, Y + Line * Count + 4.f * Scale));
	for (int32 i = 0; i < Count; ++i)
	{
		DrawText(Lines[i], i == 0 ? Ink : Soft, X, Y + i * Line, Font, Scale);
	}
}

void AFishtankHUD::DrawMarker(EMapMark Kind, const FVector2D& At, float R)
{
	const float T = FMath::Max(R * 0.4f, 1.5f); // line thickness
	// A ring of short lines (the canvas has no circles), for the octopus and the travel target.
	auto Ring = [this, &At](float Radius, const FLinearColor& Colour, float Thick)
	{
		constexpr int32 Sides = 12;
		for (int32 k = 0; k < Sides; ++k)
		{
			const float A0 = 2.f * PI * k / Sides, A1 = 2.f * PI * (k + 1) / Sides;
			DrawLine(At.X + FMath::Cos(A0) * Radius, At.Y + FMath::Sin(A0) * Radius, At.X + FMath::Cos(A1) * Radius, At.Y + FMath::Sin(A1) * Radius, Colour, Thick);
		}
	};
	switch (Kind)
	{
	case EMapMark::School:
		// A filled yellow square.
		DrawRect(MarkEdge, At.X - R - 1.f, At.Y - R - 1.f, 2.f * R + 2.f, 2.f * R + 2.f);
		DrawRect(SchoolColour, At.X - R, At.Y - R, 2.f * R, 2.f * R);
		break;
	case EMapMark::Octopus:
		// A pink ring with a dot in the middle.
		Ring(R * 1.1f, MarkEdge, T + 2.f);
		Ring(R * 1.1f, OctopusColour, T);
		DrawRect(OctopusColour, At.X - R * 0.3f, At.Y - R * 0.3f, R * 0.6f, R * 0.6f);
		break;
	case EMapMark::Shark:
	{
		// A white triangle, point up, like a fin.
		const FVector2D Tip(At.X, At.Y - R * 1.4f), L(At.X - R * 1.2f, At.Y + R), Rt(At.X + R * 1.2f, At.Y + R);
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const FLinearColor& C = Pass == 0 ? MarkEdge : SharkColour;
			const float Th = Pass == 0 ? T + 2.f : T;
			DrawLine(Tip.X, Tip.Y, L.X, L.Y, C, Th);
			DrawLine(L.X, L.Y, Rt.X, Rt.Y, C, Th);
			DrawLine(Rt.X, Rt.Y, Tip.X, Tip.Y, C, Th);
		}
		DrawRect(SharkColour, At.X - R * 0.35f, At.Y - R * 0.1f, R * 0.7f, R * 0.7f);
		break;
	}
	case EMapMark::Boat:
		// A pale blue bar, longer than it is wide.
		DrawRect(MarkEdge, At.X - R * 1.6f - 1.f, At.Y - R * 0.7f - 1.f, R * 3.2f + 2.f, R * 1.4f + 2.f);
		DrawRect(BoatColour, At.X - R * 1.6f, At.Y - R * 0.7f, R * 3.2f, R * 1.4f);
		break;
	case EMapMark::Target:
		// A green ring with a cross through it.
		Ring(R * 1.6f, MarkEdge, T + 2.f);
		Ring(R * 1.6f, TargetColour, T);
		DrawLine(At.X - R * 2.2f, At.Y, At.X + R * 2.2f, At.Y, TargetColour, T);
		DrawLine(At.X, At.Y - R * 2.2f, At.X, At.Y + R * 2.2f, TargetColour, T);
		break;
	}
}

FBox2D AFishtankHUD::PlaceLegend(float X, float Y, float Size, float Pad, float TextScale, const TArray<FMapLabel>& Labels)
{
	// 0.3.1: smaller than 0.3.0's, which covered the map's bottom-left quarter and the Beach and Swim-through names.
	const float Ls = TextScale * 0.8f;
	const FVector2D Box = LegendSize(TextScale);
	const float BoxW = static_cast<float>(Box.X), BoxH = static_cast<float>(Box.Y);
	// Where the box goes (its top-left corner). Beside the map, to the right of its top, when the screen has room
	// there; otherwise in whichever corner of the map holds no place name (or the fewest).
	float Bx = X + Size + Pad + 10.f * Ls, By = Y - Pad;
	if (Bx + BoxW > Canvas->ClipX - 4.f)
	{
		const float Inset = 6.f * Ls;
		const FVector2D Corners[] = {
			FVector2D(X + Size - BoxW - Inset, Y + Size - BoxH - Inset), // bottom right
			FVector2D(X + Inset, Y + Inset),                             // top left
			FVector2D(X + Size - BoxW - Inset, Y + Inset),               // top right
			FVector2D(X + Inset, Y + Size - BoxH - Inset),               // bottom left
		};
		float Best = -1.f;
		for (const FVector2D& C : Corners)
		{
			const FBox2D Here(C, C + FVector2D(BoxW, BoxH));
			float Covered = 0.f;
			for (const FMapLabel& L : Labels)
			{
				Covered += OverlapArea(Here, FBox2D(L.C - FVector2D(L.W * 0.5f, L.H * 0.5f), L.C + FVector2D(L.W * 0.5f, L.H * 0.5f)));
			}
			if (Best < 0.f || Covered < Best)
			{
				Best = Covered;
				Bx = static_cast<float>(C.X);
				By = static_cast<float>(C.Y);
			}
			if (Covered <= 0.f)
			{
				break;
			}
		}
	}
	return FBox2D(FVector2D(Bx, By), FVector2D(Bx + BoxW, By + BoxH));
}

void AFishtankHUD::DrawLegendAt(const FBox2D& Box, float Size, float TextScale)
{
	if (!Box.bIsValid)
	{
		return;
	}
	static const EMapMark Kinds[NumLegendRows] = { EMapMark::School, EMapMark::Shark, EMapMark::Octopus, EMapMark::Boat, EMapMark::Target };
	UFont* Font = GEngine->GetSmallFont();
	const float Ls = TextScale * 0.8f;
	const float Line = 20.f * Ls;
	const float R = FMath::Max(Size * 0.008f, 3.f);
	const float Margin = 6.f * Ls;
	const float Bx = static_cast<float>(Box.Min.X), By = static_cast<float>(Box.Min.Y);
	DrawRect(Panel, Bx, By, static_cast<float>(Box.Max.X - Box.Min.X), static_cast<float>(Box.Max.Y - Box.Min.Y));
	for (int32 i = 0; i < NumLegendRows; ++i)
	{
		const float Ry = By + Margin + i * Line;
		DrawMarker(Kinds[i], FVector2D(Bx + Margin + 8.f * Ls, Ry + Line * 0.5f), R);
		DrawText(LegendText(i), Ink, Bx + Margin + 22.f * Ls, Ry + 2.f * Ls, Font, Ls);
	}
}

void AFishtankHUD::PlaceLabels(TArray<FMapLabel>& Labels, const TArray<FBox2D>& Avoid, const FVector2D& Min, const FVector2D& Max, float Margin, float Clear)
{
	// Each name's backing, as drawn (DrawMap): Margin beyond the text on each side, half that above and below.
	auto BoxOf = [Margin](const FMapLabel& L, const FVector2D& C)
	{
		return FBox2D(FVector2D(C.X - L.W * 0.5f - Margin, C.Y - L.H * 0.5f - Margin * 0.5f), FVector2D(C.X + L.W * 0.5f + Margin, C.Y + L.H * 0.5f + Margin * 0.5f));
	};
	// Kept inside the map.
	auto Keep = [&Min, &Max, Margin](const FMapLabel& L, FVector2D C)
	{
		const float Hw = L.W * 0.5f + Margin, Hh = L.H * 0.5f + Margin * 0.5f;
		C.X = FMath::Clamp(C.X, Min.X + Hw, FMath::Max(Min.X + Hw, Max.X - Hw));
		C.Y = FMath::Clamp(C.Y, Min.Y + Hh, FMath::Max(Min.Y + Hh, Max.Y - Hh));
		return C;
	};
	if (LabelPicks.Num() != Labels.Num())
	{
		LabelPicks.Init(0, Labels.Num());
	}
	TArray<FBox2D> Placed;
	for (int32 i = 0; i < Labels.Num(); ++i)
	{
		FMapLabel& L = Labels[i];
		// Where it may go, best first: on its spot, then just above, below, right of or left of it (clear of a marker
		// on the spot), then the corners, then further up or down. The two edge names only slide along their edge.
		const float Dx = L.W * 0.5f + Margin + Clear, Dy = L.H * 0.5f + Margin * 0.5f + Clear;
		TArray<FVector2D> Offsets;
		if (L.bEdge)
		{
			for (const float K : { 0.f, 0.35f, -0.35f, 0.7f, -0.7f, 1.05f, -1.05f })
			{
				Offsets.Add(FVector2D(K * L.W, 0.0));
			}
		}
		else
		{
			const float Kx[] = { 0.f, 0.f, 0.f, 1.f, -1.f, 1.f, -1.f, 1.f, -1.f, 0.f, 0.f };
			const float Ky[] = { 0.f, -1.f, 1.f, 0.f, 0.f, -1.f, -1.f, 1.f, 1.f, -2.f, 2.f };
			for (int32 k = 0; k < static_cast<int32>(UE_ARRAY_COUNT(Kx)); ++k)
			{
				Offsets.Add(FVector2D(Kx[k] * Dx, Ky[k] * Dy));
			}
			// 0.3.5: more places further out (half a name sideways, then a second and third ring), so a name in a
			// crowded corner can still find a spot clear of the others.
			const float Hx[] = { 0.5f, -0.5f, 0.5f, -0.5f, 2.f, -2.f, 1.f, -1.f, 1.f, -1.f, 2.f, -2.f, 2.f, -2.f, 0.f, 0.f, 1.f, -1.f, 1.f, -1.f };
			const float Hy[] = { -1.f, -1.f, 1.f, 1.f, 0.f, 0.f, -2.f, -2.f, 2.f, 2.f, -1.f, -1.f, 1.f, 1.f, -3.f, 3.f, -3.f, -3.f, 3.f, 3.f };
			for (int32 k = 0; k < static_cast<int32>(UE_ARRAY_COUNT(Hx)); ++k)
			{
				Offsets.Add(FVector2D(Hx[k] * Dx, Hy[k] * Dy));
			}
		}
		int32 Best = 0;
		float BestScore = 0.f;
		bool bAny = false;
		FVector2D BestC = L.Anchor;
		for (int32 k = 0; k < Offsets.Num(); ++k)
		{
			const FVector2D C = Keep(L, L.Anchor + Offsets[k]);
			const FBox2D Box = BoxOf(L, C);
			float Score = 0.f;
			// 0.3.5: a spot where its backing would touch another name's, or come within a margin of it, is ruled out
			// (it was only scored, so in a crowded corner such as the lagoon's two names could still end up stacked
			// against each other); only if every spot is ruled out does the least overlap win.
			const FBox2D Room(Box.Min - FVector2D(Margin, Margin), Box.Max + FVector2D(Margin, Margin));
			for (const FBox2D& P : Placed)
			{
				if (OverlapArea(Room, P) > 0.f)
				{
					Score += 1.0e7f + 8.f * OverlapArea(Room, P); // another name: never, if there is any other way
				}
			}
			for (const FBox2D& A : Avoid)
			{
				Score += 6.f * OverlapArea(Box, A); // a marker, the arrow or the legend
			}
			// Nearer its spot is better (the edge names have no spot, only a side of the map, so moving costs them less).
			Score += (L.bEdge ? 0.1f : 0.25f) * L.H * static_cast<float>((C - L.Anchor).Size());
			if (k == LabelPicks[i])
			{
				Score = Score * 0.75f - L.H; // keep last frame's place unless another is clearly better (no flicker)
			}
			if (!bAny || Score < BestScore)
			{
				bAny = true;
				BestScore = Score;
				Best = k;
				BestC = C;
			}
		}
		LabelPicks[i] = Best;
		L.C = BestC;
		Placed.Add(BoxOf(L, L.C));
	}
	// Anything still touching is pushed apart, with room for both backings between them.
	// 0.3.5: and a clear gap between the backings (2.5 margins left them a margin and a half apart up and down, which
	// read as touching).
	SpreadLabels(Labels, Min, Max, Margin * 4.f);
}

void AFishtankHUD::SpreadLabels(TArray<FMapLabel>& Labels, const FVector2D& Min, const FVector2D& Max, float Gap)
{
	// Push each overlapping pair apart along whichever way needs the smaller move (mostly up and down, as names are
	// wide), half each, a few rounds, keeping every name inside the map.
	auto Keep = [&Min, &Max](FMapLabel& L)
	{
		L.C.X = FMath::Clamp(L.C.X, Min.X + L.W * 0.5f, FMath::Max(Min.X + L.W * 0.5f, Max.X - L.W * 0.5f));
		L.C.Y = FMath::Clamp(L.C.Y, Min.Y + L.H * 0.5f, FMath::Max(Min.Y + L.H * 0.5f, Max.Y - L.H * 0.5f));
	};
	for (FMapLabel& L : Labels)
	{
		Keep(L);
	}
	for (int32 Round = 0; Round < 40; ++Round)
	{
		bool bMoved = false;
		for (int32 i = 0; i < Labels.Num(); ++i)
		{
			for (int32 j = i + 1; j < Labels.Num(); ++j)
			{
				FMapLabel& A = Labels[i];
				FMapLabel& B = Labels[j];
				const float Ox = (A.W + B.W) * 0.5f + Gap - static_cast<float>(FMath::Abs(A.C.X - B.C.X));
				const float Oy = (A.H + B.H) * 0.5f + Gap - static_cast<float>(FMath::Abs(A.C.Y - B.C.Y));
				if (Ox <= 0.f || Oy <= 0.f)
				{
					continue;
				}
				bMoved = true;
				if (Oy <= Ox)
				{
					const float Dir = A.C.Y <= B.C.Y ? -1.f : 1.f;
					A.C.Y += Dir * Oy * 0.5f;
					B.C.Y -= Dir * Oy * 0.5f;
				}
				else
				{
					const float Dir = A.C.X <= B.C.X ? -1.f : 1.f;
					A.C.X += Dir * Ox * 0.5f;
					B.C.X -= Dir * Ox * 0.5f;
				}
				Keep(A);
				Keep(B);
			}
		}
		if (!bMoved)
		{
			break;
		}
	}
}

FBox2D AFishtankHUD::DrawBoatPrompt(const FString& Text, float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const float TextScale = Scale * 1.3f;
	float W = 0.f, H = 0.f;
	GetTextSize(Text, W, H, Font, TextScale);
	const float X = (Canvas->ClipX - W) * 0.5f, Y = Canvas->ClipY * 0.72f;
	const float Margin = 16.f * Scale;
	const FBox2D Box(FVector2D(X - Margin, Y - Margin * 0.7f), FVector2D(X + W + Margin, Y + H + Margin * 0.7f));
	DrawRect(Panel, Box.Min.X, Box.Min.Y, Box.Max.X - Box.Min.X, Box.Max.Y - Box.Min.Y);
	DrawText(Text, BoatColour, X, Y, Font, TextScale);
	return Box;
}

void AFishtankHUD::DrawRing(const FVector2D& At, float Radius, const FLinearColor& Colour, float Thick, const FVector2D& SkipAt, float SkipR)
{
	constexpr int32 Sides = 24;
	for (int32 k = 0; k < Sides; ++k)
	{
		const float A0 = 2.f * PI * k / Sides, A1 = 2.f * PI * (k + 1) / Sides;
		const FVector2D P0(At.X + FMath::Cos(A0) * Radius, At.Y + FMath::Sin(A0) * Radius);
		const FVector2D P1(At.X + FMath::Cos(A1) * Radius, At.Y + FMath::Sin(A1) * Radius);
		if (SkipR > 0.f && FVector2D::Distance((P0 + P1) * 0.5, SkipAt) < SkipR)
		{
			continue;
		}
		DrawLine(P0.X, P0.Y, P1.X, P1.Y, Colour, Thick);
	}
}

void AFishtankHUD::DrawPlayerArrow(const FVector2D& At, const FVector2D& F, float Len)
{
	// 0.3.4: solid and bright with a dark outline (it was a thin hollow triangle, easy to lose among the markers):
	// an arrowhead with a notch at the back. The canvas fills no triangles, so it is filled with lines fanned out from
	// the tip to the back edge, close enough together to leave no gaps.
	const FVector2D Side(-F.Y, F.X);
	const FVector2D Tip = At + F * Len;
	const FVector2D A = At - F * (Len * 0.7f) + Side * (Len * 0.75f);
	const FVector2D Bk = At - F * (Len * 0.7f) - Side * (Len * 0.75f);
	const FVector2D Notch = At - F * (Len * 0.3f);
	const FLinearColor Outline(0.04f, 0.02f, 0.02f, 0.95f);
	const FLinearColor Fill(1.f, 0.45f, 0.18f, 1.f);
	const float O = FMath::Max(Len * 0.2f, 3.f);
	DrawLine(Tip.X, Tip.Y, A.X, A.Y, Outline, O);
	DrawLine(A.X, A.Y, Notch.X, Notch.Y, Outline, O);
	DrawLine(Notch.X, Notch.Y, Bk.X, Bk.Y, Outline, O);
	DrawLine(Bk.X, Bk.Y, Tip.X, Tip.Y, Outline, O);
	const float Back = static_cast<float>(FVector2D::Distance(A, Notch) + FVector2D::Distance(Notch, Bk));
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Back / 1.2f), 8, 160);
	for (int32 k = 0; k <= Steps; ++k)
	{
		const float T = static_cast<float>(k) / Steps;
		const FVector2D End = T < 0.5f ? A + (Notch - A) * (T * 2.f) : Notch + (Bk - Notch) * (T * 2.f - 1.f);
		DrawLine(Tip.X, Tip.Y, End.X, End.Y, Fill, 2.f);
	}
}

void AFishtankHUD::DrawSteer(float Scale)
{
	const AFishPawn* Fish = PlayerOwner ? Cast<AFishPawn>(PlayerOwner->GetPawn()) : nullptr;
	if (!Fish || !Fish->UsesDragSteer())
	{
		return;
	}
	const float H = Canvas->ClipY;
	FVector2D Start = FVector2D::ZeroVector, Now = FVector2D::ZeroVector;
	if (bSteerTouch && FishtankPhone::IsPhone())
	{
		Start = SteerStart;
		Now = SteerNow;
	}
	else if (Fish->HasFakeDrag())
	{
		// -FTDrag: drawn as if the finger went down a little below the middle of the screen.
		Start = FVector2D(Canvas->ClipX * 0.5f, H * 0.62f);
		Now = Start + Fish->GetFakeDrag() * H;
	}
	else
	{
		return;
	}
	const float Len = static_cast<float>((Now - Start).Size()) / FMath::Max(H, 1.f);
	const float Speed = FMath::Clamp((Len - AFishPawn::SteerDead) / (AFishPawn::SteerFull - AFishPawn::SteerDead), 0.f, 1.f);
	const float RingR = H * 0.035f;
	const float D = H * 0.014f;
	// 0.3.4: the ring covered the fish (the finger, or -FTDrag's start, is often right on it). Where the fish is on
	// the screen and how big (from its length), so the drawing keeps off it: the ring and dot move away from the
	// fish's middle, together, until they clear it, and the faint full-speed ring and the line leave out what would
	// cross it.
	FVector2D FishAt = FVector2D::ZeroVector;
	float FishR = 0.f;
	if (PlayerOwner->ProjectWorldLocationToScreen(Fish->GetActorLocation(), FishAt))
	{
		FVector Right = FVector::RightVector;
		if (PlayerOwner->PlayerCameraManager)
		{
			Right = FRotationMatrix(PlayerOwner->PlayerCameraManager->GetCameraRotation()).GetUnitAxis(EAxis::Y);
		}
		FVector2D Edge = FVector2D::ZeroVector;
		if (PlayerOwner->ProjectWorldLocationToScreen(Fish->GetActorLocation() + Right * (Fish->GetLength() * 0.65f), Edge))
		{
			FishR = static_cast<float>((Edge - FishAt).Size());
		}
		FishR = FMath::Clamp(FishR, H * 0.05f, H * 0.4f);
	}
	if (FishR > 0.f)
	{
		FVector2D Away = (Start + Now) * 0.5 - FishAt;
		Away = Away.SizeSquared() < 1.0 ? FVector2D(0.0, 1.0) : Away.GetSafeNormal();
		const float Gap = H * 0.02f;
		FVector2D Shift = FVector2D::ZeroVector;
		for (int32 k = 0; k < 100; ++k)
		{
			const bool bStartClear = FVector2D::Distance(Start + Shift, FishAt) >= FishR + RingR + Gap;
			const bool bNowClear = FVector2D::Distance(Now + Shift, FishAt) >= FishR + D * 1.2f + Gap;
			if (bStartClear && bNowClear)
			{
				break;
			}
			Shift += Away * (H * 0.01f);
		}
		Start += Shift;
		Now += Shift;
	}
	// Faint: pale and thin, so the drawing hints at the drag without hiding the sea (the colours are kept pale as
	// well as see-through, as the canvas may not blend a line's alpha).
	const FLinearColor RingColour(0.8f, 0.9f, 0.95f, 0.35f);
	const FLinearColor FarColour(0.75f, 0.85f, 0.9f, 0.15f);
	const FLinearColor DotColour(0.9f, 0.97f, 1.f, 0.45f);
	// A soft ring where the finger went down, and a faint one as far out as full speed.
	DrawRing(Start, RingR, RingColour, FMath::Max(1.5f * Scale, 1.f), FishAt, FishR);
	DrawRing(Start, H * AFishPawn::SteerFull, FarColour, FMath::Max(1.f * Scale, 1.f), FishAt, FishR);
	// A line out to the finger, brighter the faster you swim, in short pieces, leaving out any over the fish; and a
	// dot under it.
	if (Speed > 0.f)
	{
		const FLinearColor LineColour = FLinearColor(0.75f, 0.85f, 0.9f, 0.3f) * (0.6f + 0.4f * Speed);
		constexpr int32 Pieces = 8;
		for (int32 k = 0; k < Pieces; ++k)
		{
			const FVector2D P0 = Start + (Now - Start) * (static_cast<float>(k) / Pieces);
			const FVector2D P1 = Start + (Now - Start) * (static_cast<float>(k + 1) / Pieces);
			if (FishR > 0.f && FVector2D::Distance((P0 + P1) * 0.5, FishAt) < FishR)
			{
				continue;
			}
			DrawLine(P0.X, P0.Y, P1.X, P1.Y, LineColour, FMath::Max(1.5f * Scale, 1.f));
		}
	}
	DrawRect(DotColour, Now.X - D, Now.Y - D * 0.6f, 2.f * D, 1.2f * D);
	DrawRect(DotColour, Now.X - D * 0.6f, Now.Y - D, 1.2f * D, 2.f * D);
	DrawRing(Now, D * 1.05f, RingColour, FMath::Max(1.2f * Scale, 1.f));
}

void AFishtankHUD::DrawFirstHint(float Scale)
{
	const AFishPawn* Fish = PlayerOwner ? Cast<AFishPawn>(PlayerOwner->GetPawn()) : nullptr;
	constexpr float ShowFor = 8.f; // seconds
	if (!FishtankPhone::IsPhone() || !Fish || !Fish->UsesDragSteer() || Fish->HasSteered() || Fish->IsAboard() || HintTime > ShowFor)
	{
		return;
	}
	// Two lines in the middle of the screen, a little low, fading out over the last second.
	static const TCHAR* Lines[] = {
		TEXT("Drag anywhere to swim."),
		TEXT("Drag up or down to climb or dive."),
	};
	UFont* Font = GEngine->GetMediumFont();
	const float TextScale = Scale * 1.3f;
	const FLinearColor Fade(1.f, 1.f, 1.f, FMath::Clamp(ShowFor - HintTime, 0.f, 1.f));
	float W = 0.f, LineH = 0.f;
	for (const TCHAR* L : Lines)
	{
		float Lw = 0.f, Lh = 0.f;
		GetTextSize(L, Lw, Lh, Font, TextScale);
		W = FMath::Max(W, Lw);
		LineH = FMath::Max(LineH, Lh);
	}
	const float Gap = LineH * 1.25f;
	const float Y = Canvas->ClipY * 0.56f;
	const float Margin = 18.f * Scale;
	DrawRect(Panel * Fade, (Canvas->ClipX - W) * 0.5f - Margin, Y - Margin * 0.7f, W + 2.f * Margin, Gap + LineH + Margin * 1.4f);
	for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(Lines)); ++i)
	{
		float Lw = 0.f, Lh = 0.f;
		GetTextSize(Lines[i], Lw, Lh, Font, TextScale);
		DrawText(Lines[i], (i == 0 ? Ink : Soft) * Fade, (Canvas->ClipX - Lw) * 0.5f, Y + i * Gap, Font, TextScale);
	}
}
