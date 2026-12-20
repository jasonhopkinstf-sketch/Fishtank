#include "SeaLayout.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr float M = 100.f; // the file is in metres

	double Num(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, double Default)
	{
		double V = Default;
		if (O.IsValid())
		{
			O->TryGetNumberField(Key, V);
		}
		return V;
	}

	FString Str(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, const FString& Default)
	{
		FString V = Default;
		if (O.IsValid())
		{
			O->TryGetStringField(Key, V);
		}
		return V;
	}

	bool Bool(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, bool Default)
	{
		bool V = Default;
		if (O.IsValid())
		{
			O->TryGetBoolField(Key, V);
		}
		return V;
	}

	/** An array of numbers: [a, b, c]. */
	TArray<double> Nums(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		TArray<double> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.IsValid() && O->TryGetArrayField(Key, A))
		{
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				double D = 0;
				if (V.IsValid() && V->TryGetNumber(D))
				{
					Out.Add(D);
				}
			}
		}
		return Out;
	}

	/** An array of arrays of numbers: [[x, y], [x, y]]. */
	TArray<TArray<double>> Rows(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		TArray<TArray<double>> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.IsValid() && O->TryGetArrayField(Key, A))
		{
			for (const TSharedPtr<FJsonValue>& Row : *A)
			{
				const TArray<TSharedPtr<FJsonValue>>* R = nullptr;
				if (Row.IsValid() && Row->TryGetArray(R))
				{
					TArray<double>& Line = Out.AddDefaulted_GetRef();
					for (const TSharedPtr<FJsonValue>& V : *R)
					{
						double D = 0;
						V->TryGetNumber(D);
						Line.Add(D);
					}
				}
			}
		}
		return Out;
	}

	/** A colour written in the file as [r, g, b], 0 to 1, as it would be picked on screen (sRGB). */
	FLinearColor Colour(const TArray<double>& V, const FLinearColor& Default)
	{
		if (V.Num() < 3)
		{
			return Default;
		}
		const FColor C(static_cast<uint8>(FMath::Clamp(V[0], 0.0, 1.0) * 255.0), static_cast<uint8>(FMath::Clamp(V[1], 0.0, 1.0) * 255.0), static_cast<uint8>(FMath::Clamp(V[2], 0.0, 1.0) * 255.0));
		return FLinearColor::FromSRGBColor(C);
	}

	FLinearColor Colour(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, const FLinearColor& Default)
	{
		return Colour(Nums(O, Key), Default);
	}

	/** A range [min, max] (metres in the file) as centimetres. */
	FVector2f Range(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, float Min, float Max)
	{
		const TArray<double> V = Nums(O, Key);
		if (V.Num() >= 2)
		{
			return FVector2f(V[0] * M, V[1] * M);
		}
		if (V.Num() == 1)
		{
			return FVector2f(V[0] * M, V[0] * M);
		}
		return FVector2f(Min, Max);
	}

	float Smooth(float A, float B, float X)
	{
		const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	/** Distance from P to the segment AB, and how far along it (0..1). */
	float SegmentDistance(const FVector2D& P, const FVector2D& A, const FVector2D& B, float& OutT)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.SizeSquared();
		OutT = L2 > 0 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.f;
		return static_cast<float>(FVector2D::Distance(P, A + AB * OutT));
	}

	/** Points spread along a line of points, Count of them, each nudged up to Jitter sideways. */
	TArray<FVector2D> AlongLine(const TArray<TArray<double>>& Line, int32 Count, float Jitter, int32 Seed)
	{
		TArray<FVector2D> Pts;
		TArray<FVector2D> L;
		for (const TArray<double>& P : Line)
		{
			if (P.Num() >= 2)
			{
				L.Add(FVector2D(P[0] * M, P[1] * M));
			}
		}
		if (L.Num() == 0)
		{
			return Pts;
		}
		if (L.Num() == 1)
		{
			L.Add(L[0]);
		}
		TArray<double> Acc = { 0.0 };
		for (int32 k = 1; k < L.Num(); ++k)
		{
			Acc.Add(Acc.Last() + FVector2D::Distance(L[k - 1], L[k]));
		}
		const double Total = FMath::Max(Acc.Last(), 1.0);
		for (int32 i = 0; i < Count; ++i)
		{
			const double D = Total * (i + 0.5 + 0.6 * (SeaNoise::Rand(i, Seed) - 0.5)) / Count;
			int32 Seg = 0;
			while (Seg + 2 < Acc.Num() && Acc[Seg + 1] < D)
			{
				++Seg;
			}
			const double T = (D - Acc[Seg]) / FMath::Max(Acc[Seg + 1] - Acc[Seg], 1.0);
			const FVector2D A = L[Seg], B = L[Seg + 1];
			const FVector2D Dir = (B - A).GetSafeNormal();
			const FVector2D Side(-Dir.Y, Dir.X);
			Pts.Add(FMath::Lerp(A, B, T) + Side * Jitter * (SeaNoise::Rand(i + 1000, Seed) * 2.0 - 1.0));
		}
		return Pts;
	}

	/** Points scattered in a disc ([x, y, r] in metres). */
	TArray<FVector2D> InDisc(const TArray<double>& Around, int32 Count, int32 Seed)
	{
		TArray<FVector2D> Pts;
		if (Around.Num() < 3)
		{
			return Pts;
		}
		const FVector2D C(Around[0] * M, Around[1] * M);
		const double R = Around[2] * M;
		for (int32 i = 0; i < Count; ++i)
		{
			const double A = 2.0 * PI * SeaNoise::Rand(i * 3 + 1, Seed);
			// Clumped towards the middle, as things grow.
			const double D = R * FMath::Pow(SeaNoise::Rand(i * 3 + 2, Seed), 0.75);
			Pts.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * D);
		}
		return Pts;
	}

	/** Drops points inside any of the feature's "avoid" discs ([[x, y, r], ...] in metres): keeps arch openings clear. */
	TArray<FVector2D> Avoiding(TArray<FVector2D> Pts, const TSharedPtr<FJsonObject>& O)
	{
		const TArray<TArray<double>> Discs = Rows(O, TEXT("avoid"));
		if (Discs.Num() == 0)
		{
			return Pts;
		}
		Pts.RemoveAll([&Discs](const FVector2D& P)
		{
			for (const TArray<double>& D : Discs)
			{
				if (D.Num() >= 3 && FVector2D::DistSquared(P, FVector2D(D[0], D[1]) * M) < FMath::Square(D[2] * M))
				{
					return true;
				}
			}
			return false;
		});
		return Pts;
	}

	SeaShapes::ECoral CoralKind(const FString& S)
	{
		using SeaShapes::ECoral;
		if (S == TEXT("table")) return ECoral::Table;
		if (S == TEXT("brain")) return ECoral::Brain;
		if (S == TEXT("fan")) return ECoral::Fan;
		if (S == TEXT("anemone")) return ECoral::Anemone;
		if (S == TEXT("tube")) return ECoral::Tube;
		if (S == TEXT("sponge")) return ECoral::Sponge;
		if (S == TEXT("weed")) return ECoral::Weed;
		// 0.3.4: new shapes.
		if (S == TEXT("staghorn")) return ECoral::Staghorn;
		if (S == TEXT("plate")) return ECoral::Plate;
		if (S == TEXT("finger")) return ECoral::Finger;
		if (S == TEXT("whip")) return ECoral::Whip;
		if (S == TEXT("grass")) return ECoral::Grass;
		return ECoral::Branch;
	}

	/** 0.3.4: a coral area's "phoneKeep" (a phone draws one in every this many; 1 all), FSeaLayout::PhoneCoralKeep if unset. */
	int32 PhoneKeep(const TSharedPtr<FJsonObject>& O)
	{
		return FMath::Clamp(static_cast<int32>(Num(O, TEXT("phoneKeep"), FSeaLayout::PhoneCoralKeep)), 1, 10);
	}

	int32 Pattern(const FString& S)
	{
		if (S == TEXT("bars")) return 1;
		if (S == TEXT("stripe")) return 2;
		if (S == TEXT("plain")) return 3;
		if (S == TEXT("eyespot")) return 4;
		if (S == TEXT("bands")) return 5;
		return 0;
	}
}

FString FSeaLayout::DefaultPath()
{
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Layout"), TEXT("sea.json"));
}

bool FSeaLayout::LoadDefault(FString& OutError)
{
	return Load(DefaultPath(), OutError);
}

bool FSeaLayout::Load(const FString& JsonPath, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *JsonPath))
	{
		OutError = FString::Printf(TEXT("Couldn't read the layout at %s"), *JsonPath);
		return false;
	}
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = FString::Printf(TEXT("The layout at %s isn't valid JSON: %s"), *JsonPath, *Reader->GetErrorMessage());
		return false;
	}

	// Where the player starts, and how far they may swim.
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	if (Root->TryGetObjectField(TEXT("start"), Obj))
	{
		const TArray<double> At = Nums(*Obj, TEXT("at"));
		if (At.Num() >= 3)
		{
			Start = FVector(At[0], At[1], At[2]) * M;
		}
		StartYaw = Num(*Obj, TEXT("yaw"), StartYaw);
	}
	if (Root->TryGetObjectField(TEXT("bounds"), Obj))
	{
		const TArray<double> Mn = Nums(*Obj, TEXT("min")), Mx = Nums(*Obj, TEXT("max"));
		if (Mn.Num() >= 3 && Mx.Num() >= 3)
		{
			Bounds = FBox(FVector(Mn[0], Mn[1], Mn[2]) * M, FVector(Mx[0], Mx[1], Mx[2]) * M);
		}
	}

	// The shape of the floor: a profile out from the beach, and ridges raised across it.
	if (Root->TryGetObjectField(TEXT("floor"), Obj))
	{
		const TArray<double> Mn = Nums(*Obj, TEXT("min")), Mx = Nums(*Obj, TEXT("max"));
		if (Mn.Num() >= 2 && Mx.Num() >= 2)
		{
			FloorBox = FBox2D(FVector2D(Mn[0], Mn[1]) * M, FVector2D(Mx[0], Mx[1]) * M);
		}
		FloorCell = FMath::Clamp(static_cast<float>(Num(*Obj, TEXT("cell"), 0.5)) * M, 20.f, 400.f);
		FloorTiles = FMath::Clamp(static_cast<int32>(Num(*Obj, TEXT("tiles"), 6)), 1, 32);
		for (const TArray<double>& P : Rows(*Obj, TEXT("profile")))
		{
			if (P.Num() >= 2)
			{
				Profile.Add(FVector2D(P[0] * M, P[1] * M));
			}
		}
		Profile.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X; });
		const TArray<TSharedPtr<FJsonValue>>* RidgeList = nullptr;
		if ((*Obj)->TryGetArrayField(TEXT("ridges"), RidgeList))
		{
			for (const TSharedPtr<FJsonValue>& V : *RidgeList)
			{
				const TSharedPtr<FJsonObject> R = V->AsObject();
				const TArray<double> A = Nums(R, TEXT("from")), B = Nums(R, TEXT("to"));
				if (A.Num() >= 2 && B.Num() >= 2)
				{
					FRidge& Ridge = Ridges.AddDefaulted_GetRef();
					Ridge.A = FVector2D(A[0], A[1]) * M;
					Ridge.B = FVector2D(B[0], B[1]) * M;
					Ridge.Width = Num(R, TEXT("width"), 10.0) * M;
					Ridge.Height = Num(R, TEXT("height"), 2.0) * M;
					Ridge.Rock = Num(R, TEXT("rock"), 1.0);
				}
			}
		}
	}
	if (Profile.Num() == 0)
	{
		Profile = { FVector2D(-10000, 200), FVector2D(10000, -3000) };
	}

	// Species and where they live.
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Root->TryGetArrayField(TEXT("species"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> S = V->AsObject();
			if (!S.IsValid())
			{
				continue;
			}
			FSeaSpecies& Sp = Species.AddDefaulted_GetRef();
			Sp.Id = Str(S, TEXT("id"), TEXT(""));
			Sp.Name = Str(S, TEXT("name"), Sp.Id);
			Sp.Body = Str(S, TEXT("body"), TEXT("fish"));
			SeaShapes::FFishLook& L = Sp.Look;
			L.Length = Num(S, TEXT("length"), 0.4) * M;
			L.Height = Num(S, TEXT("height"), L.Height);
			L.Width = Num(S, TEXT("width"), L.Width);
			L.Tail = Num(S, TEXT("tail"), L.Tail);
			L.Fin = Num(S, TEXT("fin"), L.Fin);
			L.FinStart = Num(S, TEXT("finStart"), L.FinStart);
			L.FinLength = Num(S, TEXT("finLength"), L.FinLength);
			L.Snout = Num(S, TEXT("snout"), L.Snout);
			L.bCrescentTail = Bool(S, TEXT("crescent"), false);
			L.Back = Colour(S, TEXT("back"), L.Back);
			L.Belly = Colour(S, TEXT("belly"), L.Belly);
			L.Marks = Colour(S, TEXT("marks"), L.Marks);
			L.FinColour = Colour(S, TEXT("fins"), L.FinColour);
			L.Pattern = Pattern(Str(S, TEXT("pattern"), TEXT("plain")));
			Sp.RaySpan = Num(S, TEXT("span"), 1.2) * M;
			Sp.Speed = Num(S, TEXT("speed"), 0.8) * M;
			Sp.Schooling = Num(S, TEXT("schooling"), 1.0);
			Sp.Role = Str(S, TEXT("role"), TEXT("prey"));
			Sp.Habit = Str(S, TEXT("habit"), TEXT(""));
			Sp.WiggleRate = Num(S, TEXT("wiggle"), 8.0);
		}
	}
	if (Root->TryGetArrayField(TEXT("groups"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> G = V->AsObject();
			const TArray<double> Around = Nums(G, TEXT("around"));
			if (!G.IsValid() || Around.Num() < 3)
			{
				continue;
			}
			FSeaGroup& Gr = Groups.AddDefaulted_GetRef();
			Gr.Species = Str(G, TEXT("species"), TEXT(""));
			Gr.Count = FMath::Clamp(static_cast<int32>(Num(G, TEXT("count"), 10)), 1, 2000);
			Gr.Radius = Around[2] * M;
			const FVector2f Depth = Range(G, TEXT("depth"), 100.f, 3000.f);
			Gr.MinDepth = Depth.X;
			Gr.MaxDepth = Depth.Y;
			Gr.Home = FVector(Around[0] * M, Around[1] * M, 0.0);
		}
	}

	// 0.2.4: crabs, crayfish, octopus and sea stars that move about on the bottom.
	if (Root->TryGetArrayField(TEXT("crawlers"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> G = V->AsObject();
			if (!G.IsValid())
			{
				continue;
			}
			const TArray<double> Around = Nums(G, TEXT("around"));
			if (Around.Num() < 3)
			{
				continue;
			}
			FSeaCrawlerGroup& Gr = Crawlers.AddDefaulted_GetRef();
			Gr.Kind = Str(G, TEXT("kind"), TEXT("crab"));
			Gr.Count = FMath::Clamp(static_cast<int32>(Num(G, TEXT("count"), 10)), 1, 500);
			Gr.Home = FVector(Around[0] * M, Around[1] * M, 0.0);
			Gr.Radius = Around[2] * M;
			Gr.Size = Range(G, TEXT("size"), 10.f, 20.f);
			for (const TArray<double>& C : Rows(G, TEXT("colours")))
			{
				Gr.Colours.Add(Colour(C, FLinearColor::White));
			}
			if (Gr.Colours.Num() == 0)
			{
				Gr.Colours.Add(FLinearColor(0.8f, 0.45f, 0.3f));
			}
		}
	}

	if (Root->TryGetArrayField(TEXT("features"), List))
	{
		Features = *List;
	}
	// Named places for the map: where a labelled feature sits, or the middle of its line or path.
	for (const TSharedPtr<FJsonValue>& V : Features)
	{
		if (!V.IsValid())
		{
			continue;
		}
		const TSharedPtr<FJsonObject> F = V->AsObject();
		const FString Label = F.IsValid() ? Str(F, TEXT("label"), TEXT("")) : FString();
		if (Label.IsEmpty())
		{
			continue;
		}
		TArray<double> At = Nums(F, TEXT("at"));
		if (At.Num() < 2)
		{
			At = Nums(F, TEXT("around"));
		}
		FVector2D Where;
		if (At.Num() >= 2)
		{
			Where = FVector2D(At[0], At[1]) * M;
		}
		else
		{
			TArray<TArray<double>> Points = Rows(F, TEXT("path"));
			if (Points.Num() == 0)
			{
				Points = Rows(F, TEXT("line"));
			}
			FVector2D Sum = FVector2D::ZeroVector;
			int32 N = 0;
			for (const TArray<double>& P : Points)
			{
				if (P.Num() >= 2)
				{
					Sum += FVector2D(P[0], P[1]);
					++N;
				}
			}
			if (N == 0)
			{
				continue;
			}
			Where = Sum / N * M;
		}
		Landmarks.Add({ Label, Where });
	}
	PlaceRocks();
	// Each group's home sits halfway between its depths, but never inside the floor.
	for (FSeaGroup& G : Groups)
	{
		const float Floor = GroundZ(G.Home.X, G.Home.Y);
		G.Home.Z = FMath::Max(-0.5f * (G.MinDepth + G.MaxDepth), Floor + 150.f);
	}
	return true;
}

float FSeaLayout::RidgeLift(float X, float Y, float* OutRockiness) const
{
	float Lift = 0.f, Rocky = 0.f;
	const FVector2D P(X, Y);
	for (const FRidge& R : Ridges)
	{
		float T = 0.f;
		const float D = SegmentDistance(P, R.A, R.B, T);
		if (D < R.Width)
		{
			// Rounded across, with knobbly edges.
			const float Edge = R.Width * (0.8f + 0.2f * SeaNoise::Fbm(FVector3f(X / 900.f, Y / 900.f, 3.f), 3, 41));
			const float K = 1.f - Smooth(0.f, Edge, D);
			Lift = FMath::Max(Lift, R.Height * K);
			// 0.3.4: rock to nearly the ridge's foot (was from 15% of its height, fully rock from 60%). The lower flanks
			// were sand, and between the reef's rocks they showed as pale caustic-lit triangles (the "net-patterned fans
			// at the foot of the far reef" in the 0.3.3 shots), so the reef seemed to stand on bare sand mounds.
			Rocky = FMath::Max(Rocky, R.Rock * Smooth(0.02f, 0.28f, K));
		}
	}
	if (OutRockiness)
	{
		*OutRockiness = Rocky;
	}
	return Lift;
}

float FSeaLayout::SeabedZ(float X, float Y) const
{
	// Along the bay: a smooth curve through the profile's points that never overshoots them (monotone cubic,
	// Fritsch and Butland). Easing each stretch on its own went flat at every point and twice as steep between,
	// which made terraces: flat bright sand, then a band steep enough to turn to rock (in front of the wreck).
	float Z = Profile[0].Y;
	if (Y >= Profile.Last().X)
	{
		Z = Profile.Last().Y;
	}
	else if (Y > Profile[0].X)
	{
		const int32 Last = Profile.Num() - 1;
		auto Secant = [this](int32 k) -> double
		{
			return (Profile[k + 1].Y - Profile[k].Y) / FMath::Max(Profile[k + 1].X - Profile[k].X, 1.0);
		};
		auto Tangent = [this, Last, &Secant](int32 i) -> double
		{
			if (i <= 0)
			{
				return Secant(0);
			}
			if (i >= Last)
			{
				return Secant(Last - 1);
			}
			const double A = Secant(i - 1), B = Secant(i);
			if (A * B <= 0.0)
			{
				return 0.0;
			}
			const double H0 = Profile[i].X - Profile[i - 1].X, H1 = Profile[i + 1].X - Profile[i].X;
			const double W1 = 2.0 * H1 + H0, W2 = H1 + 2.0 * H0;
			return (W1 + W2) / (W1 / A + W2 / B);
		};
		for (int32 k = 0; k < Last; ++k)
		{
			if (Y <= Profile[k + 1].X)
			{
				const double H = FMath::Max(Profile[k + 1].X - Profile[k].X, 1.0);
				const double T = (Y - Profile[k].X) / H, T2 = T * T, T3 = T2 * T;
				Z = static_cast<float>((2.0 * T3 - 3.0 * T2 + 1.0) * Profile[k].Y + (T3 - 2.0 * T2 + T) * H * Tangent(k)
					+ (3.0 * T2 - 2.0 * T3) * Profile[k + 1].Y + (T3 - T2) * H * Tangent(k + 1));
				break;
			}
		}
	}
	const FVector3f Q(X / 2500.f, Y / 2500.f, 0.5f);
	// Long swells in the sand, a little rubble, and ripples across the bay.
	Z += 120.f * SeaNoise::Fbm(Q, 4, 7);
	Z += 6.f * FMath::Sin(Y / 45.f + 2.f * SeaNoise::Value(FVector3f(X / 600.f, Y / 600.f, 0.f), 9));
	// 0.3.1: rock ridges stay under the water. The points rose 9 m from a floor 6 m down and broke the surface,
	// which from below read as flat-topped dark walls cut off at the surface. The lift now eases off smoothly as it
	// nears RockCeiling, so a ridge flattens into a shallow reef flat with a rounded edge instead of a cut. Where the
	// sand itself is already that shallow (the beach), a ridge adds nothing.
	float Lift = RidgeLift(X, Y);
	const float Room = RockCeiling - Z;
	if (Room <= 1.f)
	{
		Lift = 0.f;
	}
	else
	{
		const float Ease = FMath::Min(250.f, 0.5f * Room);
		if (Lift > Room - Ease)
		{
			Lift = Room - Ease * FMath::Exp(-(Lift - (Room - Ease)) / Ease);
		}
	}
	return Z + Lift;
}

float FSeaLayout::GroundZ(float X, float Y) const
{
	float Z = SeabedZ(X, Y);
	for (const FSeaObstacle& O : Obstacles)
	{
		const float Dx0 = X - O.Centre.X, Dy0 = Y - O.Centre.Y;
		if (FMath::Abs(Dx0) > O.Radii.X + O.Radii.Y || FMath::Abs(Dy0) > O.Radii.X + O.Radii.Y)
		{
			continue;
		}
		const float Yaw = FMath::DegreesToRadians(O.Yaw);
		const float Dx = Dx0 * FMath::Cos(Yaw) + Dy0 * FMath::Sin(Yaw);
		const float Dy = -Dx0 * FMath::Sin(Yaw) + Dy0 * FMath::Cos(Yaw);
		const float E = 1.f - FMath::Square(Dx / O.Radii.X) - FMath::Square(Dy / O.Radii.Y);
		if (E > 0.f)
		{
			// A little below the true top: the rock's bumps go both ways.
			Z = FMath::Max(Z, static_cast<float>(O.Centre.Z + O.Radii.Z * FMath::Sqrt(E) * 0.88f));
		}
	}
	return Z;
}

namespace
{
	/** How finely a rock the layout placed is cut (SeaShapes::Rock's Detail), from its size. */
	int32 RockDetail(const FSeaObstacle& O)
	{
		// 0.3.3: cut finer (was 5 above 5 m and 4 above 1.5 m): Nanite draws the extra triangles cheaply, and the rock
		// no longer shows facets.
		const float Largest = O.Radii.GetMax();
		return Largest > 350.f ? 5 : (Largest > 120.f ? 4 : 3);
	}
}

void FSeaLayout::AddRock(int32 Feature, const FVector2D& At, const FVector& Radii, float Yaw, float Sink, bool bPile, float Lift, int32 Seed, float Roughness, float Undercut, float CapVary)
{
	const float Base = bPile ? GroundZ(At.X, At.Y) : SeabedZ(At.X, At.Y);
	FVector R = Radii;
	float S = Sink;
	// 0.3.1: no rock reaches the surface. SeaShapes::Rock pushes a point out by up to about 1 + 0.7 * Roughness of
	// its radius, so the top is kept under RockTop with that much to spare.
	// 0.3.3: 0.3.1 squashed every rock that was too tall down to RockTop, so the reef's rocks all ended in flat tops at
	// one height, like tables. Now each rock has its own ceiling: lower by up to CapVary, by a slow wave along the reef
	// (about 20 m) and a little from rock to rock. A rock too tall for it is first sunk deeper, then shrunk whole (it
	// keeps its rounded shape), and only squashed when it would have to shrink by more than 40%.
	const float Wave = FMath::Clamp(0.5f + 0.8f * SeaNoise::Fbm(FVector3f(At.X / 2000.f, At.Y / 2000.f, 3.1f), 3, 4041), 0.f, 1.f);
	const float Cap = RockTop - CapVary * (0.7f * Wave + 0.3f * SeaNoise::Rand(Seed, 4043));
	const float Bulge = 1.f + 0.8f * Roughness;
	const float Room = Cap - Base - Lift;
	auto Reach = [Bulge](float Height, float SinkBy) { return Height * (1.f - 2.f * SinkBy + Bulge); };
	if (Reach(static_cast<float>(R.Z), S) > Room)
	{
		S = FMath::Max(S, 0.42f);
		const float Fit = Room / FMath::Max(Reach(static_cast<float>(R.Z), S), 1.f);
		if (Fit >= 0.6f)
		{
			R *= Fit;
		}
		else
		{
			R.X *= 0.75f;
			R.Y *= 0.75f;
			R.Z = FMath::Max(Room / FMath::Max(1.f - 2.f * S + Bulge, 0.1f), static_cast<float>(R.Z) * 0.3f);
		}
	}
	const float CentreZ = FMath::Min(Base + static_cast<float>(R.Z) * (1.f - 2.f * S) + Lift, RockTop - static_cast<float>(R.Z) * Bulge);
	if (CentreZ + static_cast<float>(R.Z) * Bulge < Base + 20.f || R.Z < 15.f)
	{
		return; // it would be buried whole (on the beach): leave it out
	}
	FSeaObstacle& O = Obstacles.AddDefaulted_GetRef();
	O.Centre = FVector(At.X, At.Y, CentreZ);
	O.Radii = R;
	O.Yaw = Yaw;
	O.Feature = Feature;
	O.Seed = Seed;
	O.Roughness = Roughness;
	O.Undercut = Undercut;
}

void FSeaLayout::PlaceRocks()
{
	Obstacles.Reset();
	for (int32 F = 0; F < Features.Num(); ++F)
	{
		const TSharedPtr<FJsonObject> O = Features[F]->AsObject();
		if (!O.IsValid())
		{
			continue;
		}
		const FString Type = Str(O, TEXT("type"), TEXT(""));
		const int32 Seed = static_cast<int32>(Num(O, TEXT("seed"), F * 101 + 7));
		if (Type == TEXT("rocks"))
		{
			const int32 Count = FMath::Clamp(static_cast<int32>(Num(O, TEXT("count"), 10)), 1, 500);
			const FVector2f Size = Range(O, TEXT("size"), 150.f, 400.f);
			const float Squash = Num(O, TEXT("squash"), 0.7);
			const float Sink = Num(O, TEXT("sink"), 0.3);
			const float Lift = Num(O, TEXT("lift"), 0.0) * M;
			const bool bPile = Bool(O, TEXT("pile"), true);
			const float Rough = Num(O, TEXT("roughness"), 0.35);
			// 0.3.3, for a skyline: "outcrops" is the share of rocks made tall and narrow (spires and knobs standing up
			// from the reef), "overhang" the share undercut into ledges, and "capVary" (m) how far below the highest
			// allowed level a rock's top may be held, varying along the line (see AddRock).
			const float Outcrops = Num(O, TEXT("outcrops"), 0.0);
			const float Overhang = Num(O, TEXT("overhang"), 0.0);
			const float CapVary = Num(O, TEXT("capVary"), 0.0) * M;
			const TArray<FVector2D> Pts = Avoiding(Rows(O, TEXT("line")).Num() ? AlongLine(Rows(O, TEXT("line")), Count, Num(O, TEXT("jitter"), 2.0) * M, Seed) : InDisc(Nums(O, TEXT("around")), Count, Seed), O);
			for (int32 i = 0; i < Pts.Num(); ++i)
			{
				const float R = FMath::Lerp(Size.X, Size.Y, FMath::Pow(SeaNoise::Rand(i + 200, Seed), 1.6f));
				FVector Radii(R * (0.8f + 0.5f * SeaNoise::Rand(i + 300, Seed)), R * (0.7f + 0.4f * SeaNoise::Rand(i + 400, Seed)), R * Squash * (0.75f + 0.5f * SeaNoise::Rand(i + 500, Seed)));
				if (SeaNoise::Rand(i + 700, Seed) < Outcrops)
				{
					// 0.3.4: stouter (was 0.55, 0.6 and 1.9): the narrowest read as spikes from close by.
					Radii.X *= 0.7f;
					Radii.Y *= 0.75f;
					Radii.Z *= 1.6f;
				}
				const float Undercut = SeaNoise::Rand(i + 800, Seed) < Overhang ? 0.25f + 0.2f * SeaNoise::Rand(i + 801, Seed) : 0.f;
				AddRock(F, Pts[i], Radii, 360.f * SeaNoise::Rand(i + 600, Seed), Sink, bPile, Lift, Seed * 1000 + i, Rough, Undercut, CapVary);
			}
		}
		else if (Type == TEXT("pinnacle"))
		{
			// A stack of rocks, each narrower, from the floor up to the given top.
			const TArray<double> At = Nums(O, TEXT("at"));
			if (At.Num() < 2)
			{
				continue;
			}
			const FVector2D C(At[0] * M, At[1] * M);
			const float Base = Num(O, TEXT("base"), 6.0) * M;
			const float Top = Num(O, TEXT("top"), -12.0) * M;
			const float Floor = SeabedZ(C.X, C.Y);
			const int32 Layers = FMath::Clamp(static_cast<int32>(Num(O, TEXT("layers"), 5)), 2, 12);
			const float Step = (Top - Floor) / Layers;
			for (int32 k = 0; k < Layers; ++k)
			{
				const float t = static_cast<float>(k) / (Layers - 1);
				const float R = FMath::Lerp(Base, Base * 0.35f, t);
				const FVector2D Off = FVector2D(SeaNoise::Rand(k, Seed) - 0.5, SeaNoise::Rand(k + 9, Seed) - 0.5) * R * 0.4;
				FSeaObstacle& Ob = Obstacles.AddDefaulted_GetRef();
				Ob.Centre = FVector(C.X + Off.X, C.Y + Off.Y, Floor + Step * (k + 0.5f));
				Ob.Radii = FVector(R, R * (0.8f + 0.3f * SeaNoise::Rand(k + 3, Seed)), FMath::Abs(Step) * 0.75f);
				Ob.Yaw = 360.f * SeaNoise::Rand(k + 5, Seed);
				Ob.Feature = F;
				Ob.Seed = Seed * 1000 + k;
				Ob.Roughness = 0.4f;
			}
		}
		else if (Type == TEXT("arch"))
		{
			// Fish steer round the ring: a few balls along it.
			const TArray<double> At = Nums(O, TEXT("at"));
			if (At.Num() < 2)
			{
				continue;
			}
			const float Hole = Num(O, TEXT("hole"), 3.0) * M, Thick = Num(O, TEXT("thick"), 2.0) * M;
			const float Yaw = Num(O, TEXT("yaw"), 0.0);
			const FVector C(At[0] * M, At[1] * M, SeabedZ(At[0] * M, At[1] * M) + Hole * 0.85f);
			const FVector Along = FRotator(0.f, Yaw, 0.f).RotateVector(FVector::ForwardVector);
			for (int32 k = 0; k <= 6; ++k)
			{
				const float A = PI * k / 6.f;
				FSeaObstacle& Ob = Obstacles.AddDefaulted_GetRef();
				Ob.Centre = C + Along * FMath::Cos(A) * (Hole + Thick) + FVector::UpVector * FMath::Sin(A) * (Hole + Thick);
				Ob.Radii = FVector(Thick);
			}
		}
		else if (Type == TEXT("wreck"))
		{
			const TArray<double> At = Nums(O, TEXT("at"));
			if (At.Num() < 2)
			{
				continue;
			}
			const float Length = Num(O, TEXT("length"), 22.0) * M;
			const float Yaw = Num(O, TEXT("yaw"), 0.0);
			const FVector C(At[0] * M, At[1] * M, SeabedZ(At[0] * M, At[1] * M) + Length * 0.06f);
			FSeaObstacle& Ob = Obstacles.AddDefaulted_GetRef();
			Ob.Centre = C;
			Ob.Radii = FVector(Length * 0.5f, Length * 0.15f, Length * 0.1f);
			Ob.Yaw = Yaw;
		}
	}
}

const FSeaSpecies* FSeaLayout::FindSpecies(const FString& Id) const
{
	return Species.FindByPredicate([&Id](const FSeaSpecies& S) { return S.Id == Id; });
}

TArray<FSeaLayout::FCoralSpot> FSeaLayout::CoralPlan(const TSharedPtr<FJsonObject>& O, int32 Seed, int32 Count) const
{
	TArray<FCoralSpot> Plan;
	if (Count < 0)
	{
		Count = static_cast<int32>(Num(O, TEXT("pieces"), Num(O, TEXT("count"), 20)));
	}
	Count = FMath::Clamp(Count, 0, 2000);
	if (Count == 0)
	{
		return Plan;
	}
	const FVector2f Size = Range(O, TEXT("size"), 40.f, 120.f);
	TArray<FString> Kinds;
	O->TryGetStringArrayField(TEXT("kinds"), Kinds);
	const int32 NumKinds = FMath::Max(Kinds.Num(), 1);
	const int32 NumColours = FMath::Max(Rows(O, TEXT("colours")).Num(), 1);
	const int32 Clusters = FMath::Clamp(static_cast<int32>(Num(O, TEXT("clusters"), FMath::Max(1, Count / 7))), 1, Count);
	const float Spread = FMath::Max(Num(O, TEXT("spread"), 1.8), 0.3) * M;
	const float OnRock = Num(O, TEXT("onRock"), 0.75);
	// 0.3.3: coral grew only on rock tops (set down from above), so a reef wall seen from the side was bare under a
	// fringe of coral. "onSide" is the share of clumps growing on the sides of the rocks in or beside the area, and
	// "onBase" the share round their feet on the sand; the rest are placed as before ("onRock" of them on rock tops).
	const float OnSide = FMath::Clamp(static_cast<float>(Num(O, TEXT("onSide"), 0.0)), 0.f, 1.f);
	const float OnBase = FMath::Clamp(static_cast<float>(Num(O, TEXT("onBase"), 0.0)), 0.f, 1.f - OnSide);

	// The rocks in or beside the area, each as likely to be picked as its footprint is big.
	const TArray<TArray<double>> Line = Rows(O, TEXT("line"));
	const TArray<double> Around = Nums(O, TEXT("around"));
	const float Jitter = Num(O, TEXT("jitter"), 3.0) * M;
	TArray<FVector2D> L;
	for (const TArray<double>& P : Line)
	{
		if (P.Num() >= 2)
		{
			L.Add(FVector2D(P[0] * M, P[1] * M));
		}
	}
	TArray<int32> Rocks;
	TArray<float> Weights;
	float TotalWeight = 0.f;
	for (int32 r = 0; r < Obstacles.Num(); ++r)
	{
		const FSeaObstacle& R = Obstacles[r];
		if (R.Feature < 0 || R.Radii.Z < 40.f)
		{
			continue;
		}
		const FVector2D C(R.Centre.X, R.Centre.Y);
		bool bNear = false;
		if (L.Num() >= 2)
		{
			for (int32 k = 0; k + 1 < L.Num() && !bNear; ++k)
			{
				float T = 0.f;
				bNear = SegmentDistance(C, L[k], L[k + 1], T) < Jitter + 300.f;
			}
		}
		else if (Around.Num() >= 3)
		{
			bNear = FVector2D::Distance(C, FVector2D(Around[0], Around[1]) * M) < Around[2] * M + 200.f;
		}
		if (bNear)
		{
			const float Footprint = static_cast<float>(R.Radii.X * R.Radii.Y);
			Rocks.Add(r);
			Weights.Add(Footprint);
			TotalWeight += Footprint;
		}
	}

	// Where each clump grows: on a rock's upper surface, or on the area's own spots.
	const TArray<FVector2D> Open = L.Num() ? AlongLine(Line, Clusters, Jitter, Seed) : InDisc(Around, Clusters, Seed);
	if (Open.Num() == 0 && Rocks.Num() == 0)
	{
		return Plan;
	}
	auto PickRock = [&Rocks, &Weights, TotalWeight](float U) -> int32
	{
		float Pick = U * TotalWeight;
		int32 k = 0;
		while (k + 1 < Rocks.Num() && Pick > Weights[k])
		{
			Pick -= Weights[k];
			++k;
		}
		return Rocks[k];
	};
	// A point at Local (cm, the rock's own frame) on rock R, turned into the world.
	auto ToWorld = [](const FSeaObstacle& R, const FVector& Local) -> FVector
	{
		const double Yaw = FMath::DegreesToRadians(static_cast<double>(R.Yaw));
		return FVector(R.Centre.X + Local.X * FMath::Cos(Yaw) - Local.Y * FMath::Sin(Yaw), R.Centre.Y + Local.X * FMath::Sin(Yaw) + Local.Y * FMath::Cos(Yaw), R.Centre.Z + Local.Z);
	};
	// A unit direction from azimuth A (radians) and height H (-1 to 1).
	auto Direction = [](float A, float H) -> FVector3f
	{
		const float Across = FMath::Sqrt(FMath::Max(1.f - H * H, 0.f));
		return FVector3f(FMath::Cos(A) * Across, FMath::Sin(A) * Across, H);
	};
	TArray<FVector2D> Centres;
	// 0.3.3: for a clump on a rock's side, the rock and where on it (azimuth, height); -1 for the other clumps.
	TArray<int32> SideRock;
	TArray<FVector2f> SideAt;
	// 0.3.3: for a clump round a rock's foot, the rock; -1 for the others.
	TArray<int32> BaseRock;
	for (int32 c = 0; c < Clusters; ++c)
	{
		SideRock.Add(-1);
		SideAt.Add(FVector2f::ZeroVector);
		BaseRock.Add(-1);
		const float Where = SeaNoise::Rand(c, Seed + 505);
		if (Rocks.Num() > 0 && Where < OnSide + OnBase)
		{
			const int32 k = PickRock(SeaNoise::Rand(c, Seed + 506));
			const FSeaObstacle& R = Obstacles[k];
			const float A = 2.f * PI * SeaNoise::Rand(c, Seed + 507);
			if (Where < OnSide)
			{
				// Somewhere from a little below its middle to well up its side, but above the sand.
				float H = FMath::Lerp(-0.25f, 0.6f, SeaNoise::Rand(c, Seed + 508));
				for (int32 Try = 0; Try < 4; ++Try)
				{
					const FVector3f D = Direction(A, H);
					const FVector P = ToWorld(R, FVector(D) * R.Radii);
					if (P.Z > SeabedZ(P.X, P.Y) + 40.f)
					{
						break;
					}
					H = FMath::Min(H + 0.2f, 0.8f);
				}
				SideRock[c] = k;
				SideAt[c] = FVector2f(A, H);
				const FVector P = ToWorld(R, FVector(Direction(A, H)) * R.Radii);
				Centres.Add(FVector2D(P.X, P.Y));
			}
			else
			{
				// Round its foot, just out from where it meets the sand.
				const float Out = 1.f + 0.2f * SeaNoise::Rand(c, Seed + 509);
				const FVector P = ToWorld(R, FVector(FMath::Cos(A) * R.Radii.X * Out, FMath::Sin(A) * R.Radii.Y * Out, 0.0));
				BaseRock[c] = k;
				Centres.Add(FVector2D(P.X, P.Y));
			}
		}
		else if (Rocks.Num() > 0 && (Open.Num() == 0 || SeaNoise::Rand(c, Seed + 501) < OnRock))
		{
			const FSeaObstacle& R = Obstacles[PickRock(SeaNoise::Rand(c, Seed + 502))];
			const float A = 2.f * PI * SeaNoise::Rand(c, Seed + 503);
			const float D = 0.7f * FMath::Sqrt(SeaNoise::Rand(c, Seed + 504));
			const FVector P = ToWorld(R, FVector(FMath::Cos(A) * D * R.Radii.X, FMath::Sin(A) * D * R.Radii.Y, 0.0));
			Centres.Add(FVector2D(P.X, P.Y));
		}
		else
		{
			Centres.Add(Open[c % Open.Num()]);
		}
	}

	// The pieces of each clump: mostly the clump's own kind and colour, the biggest in the middle.
	for (int32 i = 0; i < Count; ++i)
	{
		const int32 c = i % Clusters;
		const float A = 2.f * PI * SeaNoise::Rand(i, Seed + 511);
		const float D = FMath::Sqrt(SeaNoise::Rand(i, Seed + 512));
		FCoralSpot& Spot = Plan.AddDefaulted_GetRef();
		Spot.Index = i;
		Spot.At = Centres[c] + FVector2D(FMath::Cos(A), FMath::Sin(A)) * D * Spread;
		Spot.Size = FMath::Lerp(Size.X, Size.Y, SeaNoise::Rand(i + 70, Seed)) * (1.25f - 0.4f * D);
		if (SideRock[c] >= 0)
		{
			// 0.3.3: a clump on a rock's side spreads round and up the rock by about Spread.
			const FSeaObstacle& R = Obstacles[SideRock[c]];
			const float Round = static_cast<float>(FMath::Max(R.Radii.X, R.Radii.Y));
			const float Az = SideAt[c].X + FMath::Cos(A) * D * Spread / FMath::Max(Round, 100.f);
			const float H = FMath::Clamp(SideAt[c].Y + FMath::Sin(A) * D * Spread / FMath::Max(static_cast<float>(R.Radii.Z), 100.f), -0.45f, 0.85f);
			Spot.Rock = SideRock[c];
			Spot.Dir = Direction(Az, H);
			const FVector P = ToWorld(R, FVector(Spot.Dir) * R.Radii);
			Spot.At = FVector2D(P.X, P.Y);
			// Smaller on a wall than on top, so a clump hugs the rock.
			Spot.Size *= 0.8f;
		}
		else if (BaseRock[c] >= 0)
		{
			// 0.3.3: a clump round a rock's foot is pushed out of the rock, so it stands on the sand beside it.
			const FSeaObstacle& R = Obstacles[BaseRock[c]];
			const FVector2D Off = Spot.At - FVector2D(R.Centre.X, R.Centre.Y);
			const double Reach = FMath::Max(R.Radii.X, R.Radii.Y);
			if (Off.Size() < Reach)
			{
				Spot.At = FVector2D(R.Centre.X, R.Centre.Y) + Off.GetSafeNormal() * Reach;
			}
		}
		const bool bOwnKind = SeaNoise::Rand(i, Seed + 513) < 0.6f;
		const bool bOwnColour = SeaNoise::Rand(i, Seed + 514) < 0.5f;
		Spot.Kind = FMath::Min(static_cast<int32>(SeaNoise::Rand(bOwnKind ? c : i + 72, bOwnKind ? Seed + 515 : Seed) * NumKinds), NumKinds - 1);
		Spot.Colour = FMath::Min(static_cast<int32>(SeaNoise::Rand(bOwnColour ? c : i + 71, bOwnColour ? Seed + 516 : Seed) * NumColours), NumColours - 1);
	}

	// Keep clear of what the area avoids (an arch's opening, the reef's channel).
	const TArray<TArray<double>> Discs = Rows(O, TEXT("avoid"));
	Plan.RemoveAll([&Discs](const FCoralSpot& P)
	{
		for (const TArray<double>& D : Discs)
		{
			if (D.Num() >= 3 && FVector2D::DistSquared(P.At, FVector2D(D[0], D[1]) * M) < FMath::Square(D[2] * M))
			{
				return true;
			}
		}
		return false;
	});
	return Plan;
}

bool FSeaLayout::SideSpot(const FCoralSpot& Spot, FVector3f& OutAt, FVector3f& OutOut) const
{
	if (!Obstacles.IsValidIndex(Spot.Rock))
	{
		return false;
	}
	const FSeaObstacle& R = Obstacles[Spot.Rock];
	const FVector3f Radii(R.Radii);
	const int32 Detail = RockDetail(R);
	auto Surface = [&](const FVector3f& Toward) { return SeaShapes::RockPoint(Radii, R.Seed, R.Roughness, Detail, Toward, R.Undercut); };
	const FVector3f D = Spot.Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
	const FVector3f Here = Surface(D);
	// Which way is out: across two nearby points of the surface.
	const FVector3f T1 = FVector3f::CrossProduct(D, FMath::Abs(D.Z) < 0.9f ? FVector3f::UpVector : FVector3f::ForwardVector).GetSafeNormal();
	const FVector3f T2 = FVector3f::CrossProduct(D, T1);
	const FVector3f A = Surface((D + T1 * 0.04f).GetSafeNormal()) - Here;
	const FVector3f B = Surface((D + T2 * 0.04f).GetSafeNormal()) - Here;
	FVector3f Out = FVector3f::CrossProduct(A, B).GetSafeNormal(UE_SMALL_NUMBER, D);
	if (FVector3f::DotProduct(Out, D) < 0.f)
	{
		Out = -Out;
	}
	// Into the world, as the rock's mesh is (BuildPieces).
	const FRotator3f Turn(0.f, R.Yaw, 0.f);
	OutAt = Turn.RotateVector(Here) + FVector3f(R.Centre);
	OutOut = Turn.RotateVector(Out);
	// Not where it would hang upside down, nor buried in the sand.
	if (OutOut.Z < -0.3f || OutAt.Z < SeabedZ(OutAt.X, OutAt.Y) + 15.f)
	{
		return false;
	}
	// Not inside another rock (where two rocks of a pile meet).
	for (int32 k = 0; k < Obstacles.Num(); ++k)
	{
		const FSeaObstacle& O = Obstacles[k];
		if (k == Spot.Rock || O.Feature < 0)
		{
			continue;
		}
		const FVector Rel = FVector(OutAt) - O.Centre;
		if (FMath::Abs(Rel.X) > O.Radii.X + O.Radii.Y || FMath::Abs(Rel.Y) > O.Radii.X + O.Radii.Y || FMath::Abs(Rel.Z) > O.Radii.Z * 1.6)
		{
			continue;
		}
		const double Yaw = FMath::DegreesToRadians(static_cast<double>(O.Yaw));
		const double Lx = Rel.X * FMath::Cos(Yaw) + Rel.Y * FMath::Sin(Yaw);
		const double Ly = -Rel.X * FMath::Sin(Yaw) + Rel.Y * FMath::Cos(Yaw);
		if (FMath::Square(Lx / O.Radii.X) + FMath::Square(Ly / O.Radii.Y) + FMath::Square(Rel.Z / O.Radii.Z) < 0.85)
		{
			return false;
		}
	}
	return true;
}

FSeaMesh FSeaLayout::BuildSpecies(const FSeaSpecies& Sp) const
{
	if (Sp.Body == TEXT("ray"))
	{
		return SeaShapes::Ray(Sp.RaySpan, Sp.Look.Back, Sp.Look.Marks);
	}
	return SeaShapes::Fish(Sp.Look);
}

namespace
{
	/**
	 * The tops of everything solid (rock, arches, caves, the wreck), for setting life down on the real surface.
	 * The rocks the layout steers round are smooth ellipsoids; the meshes are broken up, so life placed on the
	 * ellipsoids floated where the rock dipped. This drops a line straight down onto the meshes themselves.
	 */
	struct FGroundGrid
	{
		static constexpr float Cell = 200.f;
		TArray<FVector3f> Tris; // three corners per triangle
		TMultiMap<FIntPoint, int32> Cells;

		void Add(const FSeaMesh& Mesh)
		{
			for (int32 t = 0; t + 2 < Mesh.I.Num(); t += 3)
			{
				const FVector3f& A = Mesh.P[Mesh.I[t]];
				const FVector3f& B = Mesh.P[Mesh.I[t + 1]];
				const FVector3f& C = Mesh.P[Mesh.I[t + 2]];
				const int32 Index = Tris.Num() / 3;
				Tris.Add(A);
				Tris.Add(B);
				Tris.Add(C);
				const int32 X0 = FMath::FloorToInt(FMath::Min3(A.X, B.X, C.X) / Cell), X1 = FMath::FloorToInt(FMath::Max3(A.X, B.X, C.X) / Cell);
				const int32 Y0 = FMath::FloorToInt(FMath::Min3(A.Y, B.Y, C.Y) / Cell), Y1 = FMath::FloorToInt(FMath::Max3(A.Y, B.Y, C.Y) / Cell);
				for (int32 y = Y0; y <= Y1; ++y)
				{
					for (int32 x = X0; x <= X1; ++x)
					{
						Cells.Add(FIntPoint(x, y), Index);
					}
				}
			}
		}

		/** The highest solid surface straight below (or above) X, Y, or false if there is none. */
		bool Top(float X, float Y, float& OutZ, float& OutUp) const
		{
			bool bHit = false;
			TArray<int32> Found;
			Cells.MultiFind(FIntPoint(FMath::FloorToInt(X / Cell), FMath::FloorToInt(Y / Cell)), Found);
			for (const int32 Index : Found)
			{
				const FVector3f& A = Tris[Index * 3];
				const FVector3f& B = Tris[Index * 3 + 1];
				const FVector3f& C = Tris[Index * 3 + 2];
				const float D = (B.Y - C.Y) * (A.X - C.X) + (C.X - B.X) * (A.Y - C.Y);
				if (FMath::Abs(D) < 1e-3f)
				{
					continue;
				}
				const float L1 = ((B.Y - C.Y) * (X - C.X) + (C.X - B.X) * (Y - C.Y)) / D;
				const float L2 = ((C.Y - A.Y) * (X - C.X) + (A.X - C.X) * (Y - C.Y)) / D;
				const float L3 = 1.f - L1 - L2;
				if (L1 < 0.f || L2 < 0.f || L3 < 0.f)
				{
					continue;
				}
				const float Z = L1 * A.Z + L2 * B.Z + L3 * C.Z;
				if (!bHit || Z > OutZ)
				{
					bHit = true;
					OutZ = Z;
					// The highest surface of a closed shape always faces up, whichever way its corners wind.
					OutUp = FMath::Abs(FVector3f::CrossProduct(B - A, C - A).GetSafeNormal().Z);
				}
			}
			return bHit;
		}
	};
}

TArray<FSeaPiece> FSeaLayout::BuildPieces(bool bWithGeometry) const
{
	TArray<FSeaPiece> Pieces;

	// The floor, in tiles so only what is near gets drawn in detail.
	{
		const FVector2D Size = FloorBox.GetSize();
		const int32 Cells = FMath::Max(4, FMath::RoundToInt(Size.X / FloorTiles / FloorCell));
		for (int32 ty = 0; ty < FloorTiles; ++ty)
		{
			for (int32 tx = 0; tx < FloorTiles; ++tx)
			{
				FSeaPiece& Piece = Pieces.AddDefaulted_GetRef();
				Piece.Name = FString::Printf(TEXT("Floor_%d_%d"), tx, ty);
				Piece.Surface = ESeaSurface::Floor;
				if (!bWithGeometry)
				{
					continue;
				}
				FSeaMesh& Mesh = Piece.Mesh;
				const FVector2D Min = FloorBox.Min + FVector2D(Size.X * tx / FloorTiles, Size.Y * ty / FloorTiles);
				const FVector2D Step(Size.X / FloorTiles / Cells, Size.Y / FloorTiles / Cells);
				for (int32 y = 0; y <= Cells; ++y)
				{
					for (int32 x = 0; x <= Cells; ++x)
					{
						const float X = Min.X + Step.X * x, Y = Min.Y + Step.Y * y;
						float Rocky = 0.f;
						RidgeLift(X, Y, &Rocky);
						// Rock shows where ridges rise and where the floor is steeper than sand lies (about 35 degrees,
						// a slope of 0.7): red is how sandy it is. The outer slope (about 0.45) stays sand.
						const float Dz = FMath::Abs(SeabedZ(X, Y + 100.f) - SeabedZ(X, Y - 100.f)) / 200.f;
						const float Sand = FMath::Clamp(1.f - FMath::Max(Rocky, Smooth(0.75f, 1.2f, Dz)), 0.f, 1.f);
						Mesh.Add(FVector3f(X, Y, SeabedZ(X, Y)), FVector2f(X / 100.f, Y / 100.f), FLinearColor(Sand, 0.f, 0.f, 1.f));
					}
				}
				for (int32 y = 0; y < Cells; ++y)
				{
					for (int32 x = 0; x < Cells; ++x)
					{
						const int32 A = y * (Cells + 1) + x, B = A + Cells + 1;
						// Facing up (see the note on winding in SeaMesh.cpp).
						Mesh.Quad(A, A + 1, B + 1, B);
					}
				}
				Mesh.ComputeNormals();
			}
		}
	}

	// Rock that the layout placed (rock lines and pinnacles), one piece per feature.
	FGroundGrid Ground;
	TMap<int32, int32> RockPiece;
	for (const FSeaObstacle& O : Obstacles)
	{
		if (O.Feature < 0)
		{
			continue;
		}
		int32* Index = RockPiece.Find(O.Feature);
		if (!Index)
		{
			FSeaPiece& Piece = Pieces.AddDefaulted_GetRef();
			Piece.Name = FString::Printf(TEXT("Rock_%02d"), O.Feature);
			Piece.Surface = ESeaSurface::Rock;
			Index = &RockPiece.Add(O.Feature, Pieces.Num() - 1);
		}
		if (!bWithGeometry)
		{
			continue;
		}
		FSeaMesh Rock = SeaShapes::Rock(FVector3f(O.Radii), O.Seed, O.Roughness, RockDetail(O), O.Undercut);
		Rock.Transform(FTransform3f(FRotator3f(0.f, O.Yaw, 0.f), FVector3f(O.Centre)));
		Ground.Add(Rock);
		Pieces[*Index].Mesh.Append(Rock);
	}

	// Arches, caves and the wreck are built first, so life anywhere in the layout can be set down on them.
	TMap<int32, FSeaMesh> Solid;
	if (bWithGeometry)
	{
		for (int32 F = 0; F < Features.Num(); ++F)
		{
			const TSharedPtr<FJsonObject> O = Features[F]->AsObject();
			if (!O.IsValid())
			{
				continue;
			}
			const FString Type = Str(O, TEXT("type"), TEXT(""));
			const int32 Seed = static_cast<int32>(Num(O, TEXT("seed"), F * 101 + 7));
			const TArray<double> At = Nums(O, TEXT("at"));
			if (Type == TEXT("arch") && At.Num() >= 2)
			{
				const float Hole = Num(O, TEXT("hole"), 3.0) * M, Thick = Num(O, TEXT("thick"), 2.0) * M;
				FSeaMesh Mesh = SeaShapes::Arch(Hole, Thick, Seed);
				const FVector3f C(At[0] * M, At[1] * M, SeabedZ(At[0] * M, At[1] * M) + Hole * 0.85f);
				Mesh.Transform(FTransform3f(FRotator3f(0.f, Num(O, TEXT("yaw"), 0.0), Num(O, TEXT("lean"), 0.0)), C));
				Ground.Add(Mesh);
				Solid.Add(F, MoveTemp(Mesh));
			}
			else if (Type == TEXT("cave"))
			{
				TArray<FVector3f> Path;
				for (const TArray<double>& P : Rows(O, TEXT("path")))
				{
					if (P.Num() >= 3)
					{
						Path.Add(FVector3f(P[0] * M, P[1] * M, SeabedZ(P[0] * M, P[1] * M) + P[2] * M));
					}
				}
				FSeaMesh Mesh = SeaShapes::Tunnel(Path, Num(O, TEXT("radius"), 2.5) * M, Num(O, TEXT("wall"), 2.0) * M, Seed);
				Ground.Add(Mesh);
				Solid.Add(F, MoveTemp(Mesh));
			}
			else if (Type == TEXT("wreck") && At.Num() >= 2)
			{
				const float Length = Num(O, TEXT("length"), 22.0) * M;
				FSeaMesh Mesh = SeaShapes::Wreck(Length, Seed);
				// The keel sits Sink into the sand; it lies over by Roll.
				const float Sink = Num(O, TEXT("sink"), 0.6) * M;
				const FVector3f C(At[0] * M, At[1] * M, SeabedZ(At[0] * M, At[1] * M) - Sink);
				Mesh.Transform(FTransform3f(FRotator3f(Num(O, TEXT("pitch"), 0.0), Num(O, TEXT("yaw"), 0.0), Num(O, TEXT("roll"), 20.0)), C));
				Ground.Add(Mesh);
				Solid.Add(F, MoveTemp(Mesh));
			}
		}
	}
	// Where life stands: the sand, or the top of whatever solid is over it. Up is how level that spot is (1 flat).
	auto Stand = [this, &Ground](float X, float Y, float& Up) -> float
	{
		float Z = SeabedZ(X, Y);
		Up = 1.f;
		float Top = 0.f, TopUp = 1.f;
		if (Ground.Top(X, Y, Top, TopUp) && Top > Z)
		{
			Z = Top;
			Up = TopUp;
		}
		return Z;
	};

	// 0.3.1: the coral piece a planned coral goes in, by kind, size, cell and whether a phone draws it (see
	// FSeaLayout::CoralCell): its index in Pieces, made the first time it is asked for.
	TMap<FString, int32> CoralPieces;
	// 0.3.4: Keep is the area's "phoneKeep": a phone draws one coral in every Keep (1 draws them all; the default is
	// PhoneCoralKeep), so the reef round the start can keep most of its coral on a phone while the far reef thins out.
	auto CoralPieceFor = [&Pieces, &CoralPieces](int32 F, const FCoralSpot& Spot, SeaShapes::ECoral Kind, int32 Keep) -> int32
	{
		using SeaShapes::ECoral;
		const bool bSoft = Kind == ECoral::Anemone || Kind == ECoral::Fan || Kind == ECoral::Weed || Kind == ECoral::Finger || Kind == ECoral::Whip || Kind == ECoral::Grass;
		const bool bBig = !bSoft && Spot.Size >= BigCoral;
		const bool bMore = Keep > 1 && Spot.Index % Keep != 0;
		const int32 Cx = FMath::Clamp(FMath::FloorToInt(Spot.At.X / CoralCell) + 20, 0, 99);
		const int32 Cy = FMath::Clamp(FMath::FloorToInt(Spot.At.Y / CoralCell) + 20, 0, 99);
		const FString Name = FString::Printf(TEXT("%s%s_%02d_%02d_%02d"), bSoft ? TEXT("Soft") : (bBig ? TEXT("Reef") : TEXT("Coral")), bMore ? TEXT("More") : TEXT(""), F, Cx, Cy);
		if (const int32* Found = CoralPieces.Find(Name))
		{
			return *Found;
		}
		FSeaPiece& Piece = Pieces.AddDefaulted_GetRef();
		Piece.Name = Name;
		Piece.Surface = bSoft ? ESeaSurface::Life : ESeaSurface::Coral;
		Piece.bCollision = false;
		// Only the big hard coral casts a shadow: small or swaying pieces' shadows are a few pixels each, and a
		// swaying one's shadow has to be drawn again every frame.
		Piece.bShadow = bBig;
		// The water hides almost everything past 50 to 60 m, so small pieces stop being drawn a little beyond that
		// (measured from the middle of their cell, which is up to about 18 m from its edge).
		Piece.CullDistance = bBig ? 11000.f : (bSoft ? 6000.f : 7500.f);
		Piece.bPhoneExtra = bMore;
		Piece.PhoneNearCull = bMore && !bBig ? PhoneNearCoral : 0.f;
		// A cell can come out empty once coral that would hang over a drop is left out.
		Piece.bOptional = true;
		return CoralPieces.Add(Name, Pieces.Num() - 1);
	};

	// Everything else, in the order the layout lists it.
	for (int32 F = 0; F < Features.Num(); ++F)
	{
		const TSharedPtr<FJsonObject> O = Features[F]->AsObject();
		if (!O.IsValid())
		{
			continue;
		}
		const FString Type = Str(O, TEXT("type"), TEXT(""));
		const int32 Seed = static_cast<int32>(Num(O, TEXT("seed"), F * 101 + 7));
		const TArray<double> At = Nums(O, TEXT("at"));
		auto NewPiece = [&Pieces, F](const TCHAR* Prefix, ESeaSurface Surface, bool bCollision) -> FSeaPiece&
		{
			FSeaPiece& Piece = Pieces.AddDefaulted_GetRef();
			Piece.Name = FString::Printf(TEXT("%s_%02d"), Prefix, F);
			Piece.Surface = Surface;
			Piece.bCollision = bCollision;
			return Piece;
		};
		if (!bWithGeometry)
		{
			// Only the names: the same pieces as below, with nothing in them.
			if (Type == TEXT("arch") && At.Num() >= 2) NewPiece(TEXT("Arch"), ESeaSurface::Rock, true);
			else if (Type == TEXT("cave")) NewPiece(TEXT("Cave"), ESeaSurface::Rock, true);
			else if (Type == TEXT("wreck") && At.Num() >= 2) NewPiece(TEXT("Wreck"), ESeaSurface::Wreck, true);
			else if (Type == TEXT("kelp")) NewPiece(TEXT("Kelp"), ESeaSurface::Kelp, false);
			else if (Type == TEXT("coral"))
			{
				TArray<FString> Kinds;
				O->TryGetStringArrayField(TEXT("kinds"), Kinds);
				const int32 Keep = PhoneKeep(O);
				for (const FCoralSpot& Spot : CoralPlan(O, Seed))
				{
					CoralPieceFor(F, Spot, CoralKind(Kinds.IsValidIndex(Spot.Kind) ? Kinds[Spot.Kind] : FString()), Keep);
				}
			}
			else if (Type == TEXT("kina"))
			{
				FSeaPiece& Kina = NewPiece(TEXT("Kina"), ESeaSurface::Coral, false);
				Kina.bShadow = false;
				Kina.CullDistance = 6000.f;
			}
			else if (Type == TEXT("crustaceans")) NewPiece(TEXT("Crawlers"), ESeaSurface::Life, false);
			continue;
		}
		auto Spots = [&O, Seed](int32 Count)
		{
			return Avoiding(Rows(O, TEXT("line")).Num() ? AlongLine(Rows(O, TEXT("line")), Count, Num(O, TEXT("jitter"), 3.0) * M, Seed) : InDisc(Nums(O, TEXT("around")), Count, Seed), O);
		};

		if (Type == TEXT("arch") && At.Num() >= 2)
		{
			NewPiece(TEXT("Arch"), ESeaSurface::Rock, true).Mesh = MoveTemp(Solid.FindChecked(F));
		}
		else if (Type == TEXT("cave"))
		{
			NewPiece(TEXT("Cave"), ESeaSurface::Rock, true).Mesh = MoveTemp(Solid.FindChecked(F));
		}
		else if (Type == TEXT("wreck") && At.Num() >= 2)
		{
			NewPiece(TEXT("Wreck"), ESeaSurface::Wreck, true).Mesh = MoveTemp(Solid.FindChecked(F));
		}
		else if (Type == TEXT("kelp"))
		{
			const int32 Count = FMath::Clamp(static_cast<int32>(Num(O, TEXT("count"), 30)), 1, 2000);
			const FVector2f Height = Range(O, TEXT("height"), 200.f, 500.f);
			const int32 Fronds = static_cast<int32>(Num(O, TEXT("fronds"), 6));
			const FLinearColor Tint = Colour(O, TEXT("colour"), FLinearColor(-1.f, 0.f, 0.f));
			FSeaPiece& Piece = NewPiece(TEXT("Kelp"), ESeaSurface::Kelp, false);
			const TArray<FVector2D> Pts = Spots(Count);
			for (int32 i = 0; i < Pts.Num(); ++i)
			{
				const float H = FMath::Lerp(Height.X, Height.Y, SeaNoise::Rand(i + 70, Seed));
				FSeaMesh Plant = SeaShapes::KelpPlant(H, Fronds, SeaNoise::Rand(i + 80, Seed), Seed * 1000 + i);
				if (Tint.R >= 0.f)
				{
					for (FLinearColor& C : Plant.C)
					{
						C = FLinearColor(C.R * Tint.R * 2.f, C.G * Tint.G * 2.f, C.B * Tint.B * 2.f, 1.f);
					}
				}
				float Up = 1.f;
				// Sunk a little, deeper on a slope, so the holdfast grips the rock rather than hanging off it.
				const float Z = Stand(Pts[i].X, Pts[i].Y, Up) - 15.f - 25.f * (1.f - Up);
				Plant.Transform(FTransform3f(FRotator3f(0.f, 360.f * SeaNoise::Rand(i + 90, Seed), 0.f), FVector3f(Pts[i].X, Pts[i].Y, Z)));
				Piece.Mesh.Append(Plant);
			}
		}
		else if (Type == TEXT("coral"))
		{
			TArray<FString> Kinds;
			O->TryGetStringArrayField(TEXT("kinds"), Kinds);
			TArray<FLinearColor> Colours;
			for (const TArray<double>& C : Rows(O, TEXT("colours")))
			{
				Colours.Add(Colour(C, FLinearColor::White));
			}
			if (Colours.Num() == 0)
			{
				Colours.Add(FLinearColor(0.8f, 0.3f, 0.5f));
			}
			const int32 Keep = PhoneKeep(O);
			for (const FCoralSpot& Spot : CoralPlan(O, Seed))
			{
				const SeaShapes::ECoral Kind = CoralKind(Kinds.IsValidIndex(Spot.Kind) ? Kinds[Spot.Kind] : FString());
				if (Spot.Rock >= 0)
				{
					// 0.3.3: on a rock's side, growing out from it and a little upward, sunk a little into it.
					FVector3f On, Out;
					if (!SideSpot(Spot, On, Out))
					{
						continue;
					}
					const FVector3f Grow = (Out * 0.7f + FVector3f::UpVector * 0.3f).GetSafeNormal();
					const float Room = -60.f - On.Z;
					if (Room < 0.4f * Spot.Size)
					{
						continue;
					}
					const float S = FMath::Min(Spot.Size, Room / 1.2f);
					FSeaMesh Thing = SeaShapes::Coral(Kind, S, Colours[FMath::Clamp(Spot.Colour, 0, Colours.Num() - 1)], Seed * 1000 + Spot.Index);
					const FQuat4f Spin(FVector3f::UpVector, 2.f * PI * SeaNoise::Rand(Spot.Index + 90, Seed));
					const FQuat4f Tilt = FQuat4f::FindBetweenNormals(FVector3f::UpVector, Grow);
					Thing.Transform(FTransform3f(Tilt * Spin, On - Grow * (S * 0.14f)));
					Pieces[CoralPieceFor(F, Spot, Kind, Keep)].Mesh.Append(Thing);
					continue;
				}
				const float X = Spot.At.X, Y = Spot.At.Y;
				float Up = 1.f;
				const float Here = Stand(X, Y, Up);
				// 0.3.1: nothing grows to within 60 cm of the surface. Coral stands up to about 1.2 times its size, so on
				// a shallow rock top it is made smaller, or left out where there is little room. (Which piece it goes in
				// still follows the plan's size, so the editor's build and the game agree on the names.)
				const float Room = -60.f - Here;
				if (Room < 0.4f * Spot.Size)
				{
					continue;
				}
				const float S = FMath::Min(Spot.Size, Room / 1.2f);
				// On rock or the wreck, only where there is something to stand on all round: a spot on a thin beam
				// or the very edge of a rock has a drop close by, and whatever stood there would hang over it, so it
				// is skipped. The sea floor itself, steep as the drop-off is, always counts as firm.
				bool bFirm = Here <= SeabedZ(X, Y) + 10.f;
				for (int32 k = 0; k < 4 && !bFirm; ++k)
				{
					const float A = PI * 0.5f * k + 0.4f;
					float NearUp = 1.f;
					if (Stand(X + FMath::Cos(A) * S * 0.3f, Y + FMath::Sin(A) * S * 0.3f, NearUp) < Here - S * 0.35f)
					{
						break;
					}
					bFirm = k == 3;
				}
				if (!bFirm)
				{
					continue;
				}
				FSeaMesh Thing = SeaShapes::Coral(Kind, S, Colours[FMath::Clamp(Spot.Colour, 0, Colours.Num() - 1)], Seed * 1000 + Spot.Index);
				// Sunk a little into the surface, more on a slope, so no edge of it hangs in the water.
				const float Z = Here - S * (0.08f + 0.25f * (1.f - Up));
				Thing.Transform(FTransform3f(FRotator3f(0.f, 360.f * SeaNoise::Rand(Spot.Index + 90, Seed), 0.f), FVector3f(X, Y, Z)));
				Pieces[CoralPieceFor(F, Spot, Kind, Keep)].Mesh.Append(Thing);
			}
		}
		else if (Type == TEXT("kina") || Type == TEXT("crustaceans"))
		{
			const int32 Count = FMath::Clamp(static_cast<int32>(Num(O, TEXT("count"), 20)), 1, 2000);
			const FVector2f Size = Range(O, TEXT("size"), 40.f, 120.f);
			TArray<FLinearColor> Colours;
			for (const TArray<double>& C : Rows(O, TEXT("colours")))
			{
				Colours.Add(Colour(C, FLinearColor::White));
			}
			if (Colours.Num() == 0)
			{
				Colours.Add(FLinearColor(0.8f, 0.3f, 0.5f));
			}
			const bool bCrab = Bool(O, TEXT("crab"), false);
			const bool bKina = Type == TEXT("kina");
			// 0.3.1: urchins stay still, so they are drawn with the hard coral (no swaying, no shadow).
			FSeaPiece& Piece = NewPiece(bKina ? TEXT("Kina") : TEXT("Crawlers"), bKina ? ESeaSurface::Coral : ESeaSurface::Life, false);
			if (bKina)
			{
				Piece.bShadow = false;
				Piece.CullDistance = 6000.f;
			}
			const TArray<FVector2D> Pts = Spots(Count);
			for (int32 i = 0; i < Pts.Num(); ++i)
			{
				const float S = FMath::Lerp(Size.X, Size.Y, SeaNoise::Rand(i + 70, Seed));
				const FLinearColor Col = Colours[FMath::Min(static_cast<int32>(SeaNoise::Rand(i + 71, Seed) * Colours.Num()), Colours.Num() - 1)];
				FSeaMesh Thing = bKina ? SeaShapes::Kina(S * 0.5f, Seed * 1000 + i) : SeaShapes::Crustacean(S, bCrab, Col, Seed * 1000 + i);
				float Up = 1.f;
				const float Here = Stand(Pts[i].X, Pts[i].Y, Up);
				const float Z = Here - S * (0.08f + 0.25f * (1.f - Up));
				Thing.Transform(FTransform3f(FRotator3f(0.f, 360.f * SeaNoise::Rand(i + 90, Seed), 0.f), FVector3f(Pts[i].X, Pts[i].Y, Z)));
				Piece.Mesh.Append(Thing);
			}
		}
	}

	// Drop anything that came out empty (a feature with too few points).
	if (bWithGeometry)
	{
		Pieces.RemoveAll([](const FSeaPiece& P) { return P.Mesh.IsEmpty(); });
	}
	return Pieces;
}

TArray<FVector> FSeaLayout::CoralSpots(int32 Count, int32 Seed) const
{
	TArray<FVector> Out;
	TArray<TSharedPtr<FJsonObject>> Areas;
	TArray<int32> Weights;
	int32 Total = 0;
	for (const TSharedPtr<FJsonValue>& Value : Features)
	{
		if (!Value.IsValid())
		{
			continue;
		}
		const TSharedPtr<FJsonObject> O = Value->AsObject();
		if (!O.IsValid() || Str(O, TEXT("type"), TEXT("")) != TEXT("coral"))
		{
			continue;
		}
		TArray<FString> Kinds;
		O->TryGetStringArrayField(TEXT("kinds"), Kinds);
		bool bReef = Kinds.Num() == 0;
		for (const FString& Kind : Kinds)
		{
			bReef |= Kind != TEXT("weed");
		}
		if (!bReef)
		{
			continue;
		}
		const int32 W = FMath::Max(1, static_cast<int32>(Num(O, TEXT("pieces"), Num(O, TEXT("count"), 20))));
		Areas.Add(O);
		Weights.Add(W);
		Total += W;
	}
	if (Total == 0 || Count <= 0)
	{
		return Out;
	}
	for (int32 a = 0; a < Areas.Num(); ++a)
	{
		const TSharedPtr<FJsonObject>& O = Areas[a];
		const int32 N = FMath::RoundToInt(static_cast<float>(Count) * Weights[a] / Total);
		if (N <= 0)
		{
			continue;
		}
		// 0.3.1: in clumps on the rocks, as the area's own coral (CoralPlan), with a seed of their own.
		const int32 S = Seed + static_cast<int32>(Num(O, TEXT("seed"), a)) * 7919;
		for (const FCoralSpot& Spot : CoralPlan(O, S, N))
		{
			// 0.3.3: scanned pieces stand upright on top of things, so the spots on rock sides are left to the reef's own coral.
			if (Spot.Rock >= 0)
			{
				continue;
			}
			Out.Add(FVector(Spot.At.X, Spot.At.Y, GroundZ(Spot.At.X, Spot.At.Y)));
		}
	}
	return Out;
}
