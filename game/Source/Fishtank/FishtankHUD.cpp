#include "FishtankHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "FishtankGameMode.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "SeaLayout.h"
#include "FishtankSettings.h"

namespace
{
	const FLinearColor Panel(0.f, 0.02f, 0.04f, 0.55f);
	const FLinearColor Ink(0.9f, 0.97f, 1.f, 1.f);
	const FLinearColor Soft(0.65f, 0.8f, 0.85f, 1.f);

	const FSeaLayout* LayoutOf(const UWorld* World)
	{
		const AFishtankGameMode* Mode = World ? World->GetAuthGameMode<AFishtankGameMode>() : nullptr;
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
	if (PlayerOwner)
	{
		if (PlayerOwner->WasInputKeyJustPressed(EKeys::H))
		{
			bShowControls = !bShowControls;
		}
		if (PlayerOwner->WasInputKeyJustPressed(EKeys::M) || PlayerOwner->WasInputKeyJustPressed(EKeys::Tab))
		{
			bBigMap = !bBigMap;
		}
		if (PlayerOwner->WasInputKeyJustPressed(EKeys::F))
		{
			bShowFps = !bShowFps;
		}
	}
	// 0.2.7: on a phone there are no keys, so a tap does it: on the small map for the big map (and anywhere to put
	// it away), on the help box to hide it, and on the hint to bring it back.
	if (PlayerOwner && FishtankPhone::IsPhone())
	{
		float Tx = 0.f, Ty = 0.f;
		bool bDown = false;
		PlayerOwner->GetInputTouchState(ETouchIndex::Touch1, Tx, Ty, bDown);
		if (bDown && !bTouchWasDown)
		{
			const FVector2D At(Tx, Ty);
			if (bBigMap)
			{
				bBigMap = false;
			}
			else if (MapBox.bIsValid && MapBox.IsInside(At))
			{
				bBigMap = true;
			}
			else if (HelpBox.bIsValid && HelpBox.IsInside(At))
			{
				bShowControls = !bShowControls;
			}
		}
		bTouchWasDown = bDown;
	}
	SmoothDt = FMath::Lerp(SmoothDt, FMath::Max(DeltaSeconds, 0.0001f), 0.05f);
}

void AFishtankHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || TakingShot(GetWorld()))
	{
		return;
	}
	// Sized for the screen: everything is laid out for 1080 lines and scaled.
	const float Scale = FMath::Max(Canvas->ClipY / 1080.f * 1.4f, 0.8f); // 0.2.1: text was too small on a laptop
	const bool bPhone = FishtankPhone::IsPhone();
	if (const FSeaLayout* Layout = LayoutOf(GetWorld()))
	{
		if (!MapPicture)
		{
			MakeMapPicture(*Layout);
		}
		if (bBigMap)
		{
			const float Size = Canvas->ClipY * 0.8f;
			DrawMap(*Layout, (Canvas->ClipX - Size) * 0.5f, (Canvas->ClipY - Size) * 0.5f, Size, true);
		}
		else
		{
			const float Size = 230.f * Scale;
			DrawMap(*Layout, Canvas->ClipX - Size - 20.f * Scale, 20.f * Scale, Size, false);
			MapBox = FBox2D(FVector2D(Canvas->ClipX - Size - 20.f * Scale, 20.f * Scale), FVector2D(Canvas->ClipX - 20.f * Scale, 20.f * Scale + Size * 1.15f));
		}
	}
	// 0.2.7: the frame rate always shows on a phone for now, so a slow phone reads as slow, not as stuck. Top
	// middle, clear of the thumb sticks.
	if (bShowFps || bPhone)
	{
		const FString Fps = FString::Printf(TEXT("%.0f frames a second"), 1.f / SmoothDt);
		float Fw = 0.f, Fh = 0.f;
		GetTextSize(Fps, Fw, Fh, GEngine->GetMediumFont(), Scale * 1.2f);
		const float Fx = bPhone ? (Canvas->ClipX - Fw) * 0.5f : 20.f * Scale;
		DrawText(Fps, Ink, Fx, 20.f * Scale, GEngine->GetMediumFont(), Scale * 1.2f);
	}
	if (bShowControls)
	{
		DrawControls(Scale);
	}
	else
	{
		// The hint sits where the help box was: bottom-left on a PC, top-left on a phone (clear of the left stick).
		const TCHAR* Hint = bPhone ? TEXT("Tap here for help") : TEXT("H  show controls");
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
			// left turned the map's arrow right.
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
	const float TextScale = FMath::Max(Size / 400.f, 0.9f);
	if (bLabels)
	{
		for (const FSeaLandmark& L : Layout.GetLandmarks())
		{
			const FVector2D P = ToScreen(L.At);
			float W = 0.f, H = 0.f;
			GetTextSize(L.Label, W, H, Font, TextScale);
			DrawText(L.Label, Ink, P.X - W * 0.5f, P.Y - H * 0.5f, Font, TextScale);
		}
		DrawText(TEXT("Beach"), Ink, X + Size * 0.5f - 20.f * TextScale, Y + Size - 30.f * TextScale, Font, TextScale);
		DrawText(TEXT("Open sea"), Ink, X + Size * 0.5f - 35.f * TextScale, Y + 6.f * TextScale, Font, TextScale);
	}

	// You: an arrow pointing the way you face.
	const APawn* Me = PlayerOwner ? PlayerOwner->GetPawn() : nullptr;
	if (Me && PlayerOwner)
	{
		const FVector Loc = Me->GetActorLocation();
		const FVector2D P = ToScreen(FVector2D(Loc.X, Loc.Y));
		const float Yaw = FMath::DegreesToRadians(PlayerOwner->GetControlRotation().Yaw);
		const FVector2D F(-FMath::Cos(Yaw), -FMath::Sin(Yaw)); // screen: up the picture is +Y, left is +X (0.2.7)
		const FVector2D Side(-F.Y, F.X);
		const float Len = FMath::Max(Size * 0.035f, 8.f);
		const FVector2D Tip = P + F * Len, A = P - F * Len * 0.6f + Side * Len * 0.6f, Bk = P - F * Len * 0.6f - Side * Len * 0.6f;
		const FLinearColor Arrow(1.f, 0.35f, 0.25f, 1.f);
		const float T = FMath::Max(Size / 180.f, 2.f);
		DrawLine(Tip.X, Tip.Y, A.X, A.Y, Arrow, T);
		DrawLine(A.X, A.Y, Bk.X, Bk.Y, Arrow, T);
		DrawLine(Bk.X, Bk.Y, Tip.X, Tip.Y, Arrow, T);
		const FString DepthText = FString::Printf(TEXT("Depth %d m"), FMath::RoundToInt(FMath::Max(0.f, -Loc.Z / 100.f)));
		DrawText(DepthText, Ink, X, Y + Size + Size * 0.04f, GEngine->GetMediumFont(), TextScale * (bLabels ? 1.f : 1.2f));
	}
	if (!bLabels)
	{
		DrawText(FishtankPhone::IsPhone() ? TEXT("Tap: big map") : TEXT("M  big map"), Soft, X + Size * 0.5f, Y + Size + Size * 0.04f, GEngine->GetMediumFont(), TextScale);
	}
}

void AFishtankHUD::DrawControls(float Scale)
{
	static const TCHAR* PcLines[] = {
		TEXT("Turn:  arrow keys,  or Q and E,  or mouse / touchpad"),
		TEXT("Swim:  W forward,  S back,  A and D sideways"),
		TEXT("Up and down:  Space up,  C or Ctrl down"),
		TEXT("Faster:  hold Shift"),
		TEXT("Map:  M      Frame rate:  F      Full screen:  F11      Hide this:  H      Quit:  Esc"),
	};
	// 0.2.7: a phone has thumb sticks, not keys. The box sits top-left, clear of the left stick.
	static const TCHAR* PhoneLines[] = {
		TEXT("Left stick:  swim forward, back and sideways"),
		TEXT("Right stick:  turn, and look up or down"),
		TEXT("Up and down:  look that way and swim"),
		TEXT("Map:  tap it      Hide this:  tap it"),
	};
	const bool bPhone = FishtankPhone::IsPhone();
	const TCHAR* const* Lines = bPhone ? PhoneLines : PcLines;
	const int32 Count = bPhone ? static_cast<int32>(UE_ARRAY_COUNT(PhoneLines)) : static_cast<int32>(UE_ARRAY_COUNT(PcLines));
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
