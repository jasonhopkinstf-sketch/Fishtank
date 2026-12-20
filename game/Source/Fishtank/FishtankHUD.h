#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "FishtankHUD.generated.h"

class FSeaLayout;
class UTexture2D;

/** 0.3.0: the kinds of marker on the maps. Each has its own colour and shape. */
enum class EMapMark : uint8 { School, Octopus, Shark, Boat, Target };

/** 0.3.1: a place name on the big map: its text, size and where its middle is drawn (screen). */
struct FMapLabel
{
	FString Text;
	FVector2D C = FVector2D::ZeroVector;
	float W = 0.f;
	float H = 0.f;
	/** 0.3.3: the spot it names (screen); C may move off it, clear of markers and other names. */
	FVector2D Anchor = FVector2D::ZeroVector;
	/** 0.3.3: "Open sea (north)" and "Beach (south)": they only slide along the map's edge. */
	bool bEdge = false;
};

/**
 * What is drawn over the sea (0.2.0): the controls in the bottom-left corner (0.3.1: three short lines; H shows the
 * full list, then hides it), a map of the cove in the top-right with you on it (M makes it big), and how deep you
 * are. Nothing is drawn while a screenshot is taken.
 */
UCLASS()
class FISHTANK_API AFishtankHUD : public AHUD
{
	GENERATED_BODY()

public:
	AFishtankHUD();
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;

private:
	/** The map's picture: the seabed seen from above, shaded by depth, rock darker. Made once. */
	void MakeMapPicture(const FSeaLayout& Layout);
	void DrawMap(const FSeaLayout& Layout, float X, float Y, float Size, bool bLabels);
	/** 0.3.1: the help box: three short lines, or the full list (bFull). */
	void DrawControls(float Scale, bool bFull);
	/** 0.3.0: one marker, R across (half its size), centred on At (screen). */
	void DrawMarker(EMapMark Kind, const FVector2D& At, float R);
	/** 0.3.0: what each marker means. 0.3.1: small, beside the big map where there is room, or else in the map's
	 *  corner that covers no place name (or the least of them). 0.3.3: placed (PlaceLegend) before the names, so
	 *  they can keep clear of it, and drawn after them (DrawLegendAt). */
	FBox2D PlaceLegend(float X, float Y, float Size, float Pad, float TextScale, const TArray<FMapLabel>& Labels);
	void DrawLegendAt(const FBox2D& Box, float Size, float TextScale);
	/** 0.3.3: the legend's width and height at this text scale. */
	FVector2D LegendSize(float TextScale);
	static constexpr int32 NumLegendRows = 5;
	static const TCHAR* LegendText(int32 Row);
	/** 0.3.3: the big map's text scale for a map Size across (screen pixels). */
	static float MapTextScale(float Size);
	/** 0.3.1: moves overlapping place names apart, keeping them inside the map (Min to Max, screen). */
	static void SpreadLabels(TArray<FMapLabel>& Labels, const FVector2D& Min, const FVector2D& Max, float Gap);
	/**
	 * 0.3.3: puts each place name where its backing covers the fewest markers (Avoid: markers, your arrow, the legend)
	 * and names already placed: on its spot, or just off it (Clear past the spot), then nudges any still touching
	 * apart. Margin is the backing's border. Each name keeps last frame's place unless another is clearly better.
	 */
	void PlaceLabels(TArray<FMapLabel>& Labels, const TArray<FBox2D>& Avoid, const FVector2D& Min, const FVector2D& Max, float Margin, float Clear);
	/** 0.3.0: a spot picked on the big map: the fish swims there by itself. */
	void PickSpot(const FVector2D& Screen);
	/** 0.3.0: the boat's prompt (board, or leave and look around), in a box at the bottom middle. Returns the box. */
	FBox2D DrawBoatPrompt(const FString& Text, float Scale);
	/** 0.3.2: while a finger steers (or -FTDrag), a soft ring where it went down and a dot under it. */
	void DrawSteer(float Scale);
	/** 0.3.2: the phone's first hint, for the first few seconds or until the first drag. */
	void DrawFirstHint(float Scale);
	/** 0.3.2: a ring of short lines (the canvas has no circles). 0.3.4: leaving out the lines within SkipR of SkipAt. */
	void DrawRing(const FVector2D& At, float Radius, const FLinearColor& Colour, float Thick, const FVector2D& SkipAt = FVector2D::ZeroVector, float SkipR = 0.f);
	/** 0.3.4: you on the map: a solid arrow with a dark outline, Len from its middle to its tip, pointing along F. */
	void DrawPlayerArrow(const FVector2D& At, const FVector2D& F, float Len);

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MapPicture;

	/** 0.3.3: where each big-map name went last frame (an index into PlaceLabels' places), so names don't flicker. */
	TArray<int32> LabelPicks;

	FBox2D MapArea = FBox2D(FVector2D(-12000.0, -10000.0), FVector2D(12000.0, 12000.0)); // cm, world
	/** 0.3.1: how much help shows: 1 three short lines (at the start), 2 the full list, 0 none but a hint. H (or a
	 *  tap on the box on a phone) steps 1, 2, 0 and round again. */
	int32 HelpLevel = 1;
	bool bBigMap = false;
	bool bStartMapRead = false; // 0.3.1: whether -FTMap (start with the big map open) has been looked at
	bool bShowFps = false;   // F (0.2.1)
	// 0.2.7: where the small map and the help box (or its hint) were drawn, for a tap on a phone.
	FBox2D MapBox = FBox2D(ForceInit);
	FBox2D HelpBox = FBox2D(ForceInit);
	bool bTouchWasDown = false;
	// 0.3.2 drag steering: whether the finger now down went down off the tap boxes (so it steers), where it went
	// down and where it is (screen), and the screen's height last drawn (to measure the drag in screen heights).
	bool bSteerTouch = false;
	FVector2D SteerStart = FVector2D::ZeroVector;
	FVector2D SteerNow = FVector2D::ZeroVector;
	float LastClipY = 1080.f;
	float HintTime = 0.f; // seconds since the start, for the first hint
	// 0.3.0: where the big map was drawn, for a click or tap on it; and whether the pointer is out for it (PC).
	FBox2D BigMapBox = FBox2D(ForceInit);
	bool bMapPointer = false;
	// 0.3.0 camera views: the view last seen, how long its name has left on screen, and the phone's View tap box.
	int32 ShownView = 0;
	float ViewNameTime = 0.f;
	FBox2D ViewBox = FBox2D(ForceInit);
	// 0.3.0 glass-bottom boat: the phone's tap boxes for boarding and leaving.
	FBox2D BoardBox = FBox2D(ForceInit);
	FBox2D LeaveBox = FBox2D(ForceInit);
	float SmoothDt = 1.f / 60.f;
	/** 0.3.4: this frame's text and layout scale (DrawHUD), and the small map's size, for the small map's text. */
	float HudScale = 1.f;
	float MiniMapSize = 230.f;
};
