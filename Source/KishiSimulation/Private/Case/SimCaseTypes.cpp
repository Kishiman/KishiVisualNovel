#include "Case/SimCaseTypes.h"

FSimTrait FSimCase::GetStartingTrait(FName Subject, FName Trait, const TArray<FName> &EarlierFlags) const
{
	const FSimSubject *Definition = Find(Subjects, Subject);
	FSimTrait Result = Definition ? Definition->Traits.FindRef(Trait) : FSimTrait();
	for (const FSimEvidence &Item : Evidence)
	{
		// The written value already reflects what really happened.
		if (Item.bImaginary && Item.Subject == Subject && Item.Trait == Trait && EarlierFlags.Contains(Item.Flag))
		{
			Result.Value += Item.Weight;
		}
	}
	Result.Value = FMath::Clamp(Result.Value, Result.Min, Result.Max);
	return Result;
}

FString FSimCase::GetTimeText(int32 Time) const
{
	if (StartsAt.GetTicks() == 0)
	{
		return FString::Printf(TEXT("%02d:%02d:%02d"), Time / 3600, Time / 60 % 60, Time % 60);
	}
	const FDateTime Moment = StartsAt + FTimespan::FromSeconds(Time);
	return FString::Printf(TEXT("%d:%02d:%02d %s"), Moment.GetHour12(), Moment.GetMinute(), Moment.GetSecond(), Moment.IsMorning() ? TEXT("AM") : TEXT("PM"));
}

FString FSimCase::GetDateText(int32 Time) const
{
	if (StartsAt.GetTicks() == 0)
	{
		return FString();
	}
	const TCHAR *const Months[] = {TEXT("January"), TEXT("February"), TEXT("March"), TEXT("April"), TEXT("May"), TEXT("June"), TEXT("July"), TEXT("August"), TEXT("September"), TEXT("October"), TEXT("November"), TEXT("December")};
	const FDateTime Moment = StartsAt + FTimespan::FromSeconds(Time);
	return FString::Printf(TEXT("%s %d, %d"), Months[Moment.GetMonth() - 1], Moment.GetDay(), Moment.GetYear());
}

bool FSimCase::FindNextLink(FName From, FName To, FSimLink &OutLink) const
{
	const auto IndexOf = [this](FName LocationId) {
		return Locations.IndexOfByPredicate([LocationId](const FSimLocation &Location) { return Location.Id == LocationId; });
	};
	const int32 Start = IndexOf(From);
	const int32 Goal = IndexOf(To);
	if (Start == INDEX_NONE || Goal == INDEX_NONE || Start == Goal)
	{
		return false;
	}

	// Dijkstra. Ties go to the lower index, so the route never depends on file order.
	TArray<int32> Cost;
	TArray<FSimLink> First;
	TArray<bool> Done;
	Cost.Init(MAX_int32, Locations.Num());
	First.SetNum(Locations.Num());
	Done.Init(false, Locations.Num());
	Cost[Start] = 0;
	while (true)
	{
		int32 Current = INDEX_NONE;
		for (int32 Index = 0; Index < Locations.Num(); ++Index)
		{
			if (!Done[Index] && Cost[Index] < MAX_int32 && (Current == INDEX_NONE || Cost[Index] < Cost[Current]))
			{
				Current = Index;
			}
		}
		if (Current == INDEX_NONE)
		{
			return false;
		}
		if (Current == Goal)
		{
			OutLink = First[Goal];
			return true;
		}
		Done[Current] = true;
		for (const FSimLink &Link : Locations[Current].Links)
		{
			const int32 Next = IndexOf(Link.To);
			if (Next != INDEX_NONE && Cost[Current] + Link.Seconds < Cost[Next])
			{
				Cost[Next] = Cost[Current] + Link.Seconds;
				First[Next] = Current == Start ? Link : First[Current];
			}
		}
	}
}

FVector2D FSimRoute::GetPosition(const FVector2D &Start, float Time, float &OutCourse) const
{
	OutCourse = 0.f;
	if (Points.Num() == 0)
	{
		return Start;
	}
	// North and east, both in degrees of latitude. Exact enough for a route of a few hundred kilometres.
	const auto Between = [](const FVector2D &A, const FVector2D &B) { return FVector2D(B.X - A.X, (B.Y - A.Y) * FMath::Cos(FMath::DegreesToRadians((A.X + B.X) * 0.5f))); };
	float Length = 0.f;
	for (int32 Index = bLoop ? 0 : 1; Index < Points.Num(); ++Index)
	{
		Length += Between(Points[Index == 0 ? Points.Num() - 1 : Index - 1], Points[Index]).Size();
	}

	float Left = Length * FMath::Max(Time, 0.f) / FMath::Max(Seconds, 1);
	const float ToFirst = Between(Start, Points[0]).Size();
	if (bLoop && Length > 0.f && Left > ToFirst)
	{
		Left = ToFirst + FMath::Fmod(Left - ToFirst, Length);
	}
	FVector2D From = Start;
	for (int32 Index = 0; Index < Points.Num() + (bLoop ? 1 : 0); ++Index)
	{
		const FVector2D &To = Points[Index % Points.Num()];
		const FVector2D Part = Between(From, To);
		const float PartLength = Part.Size();
		if (PartLength > 0.f)
		{
			OutCourse = FMath::RadiansToDegrees(FMath::Atan2(Part.Y, Part.X));
			if (Left < PartLength)
			{
				return FMath::Lerp(From, To, Left / PartLength);
			}
		}
		Left -= PartLength;
		From = To;
	}
	return From;
}

FName FSimCase::GetScene(FName Location) const
{
	for (int32 Depth = 0; !Location.IsNone() && Depth <= Locations.Num(); ++Depth)
	{
		const FSimLocation *Found = Find(Locations, Location);
		if (Found && !Found->Scene.IsNone())
		{
			return Found->Scene;
		}
		Location = Found ? Found->Parent : NAME_None;
	}
	return NAME_None;
}

bool FSimCase::IsInside(FName Location, FName Area) const
{
	// The loader rejects parent loops; the limit only guards hand-made data.
	for (int32 Depth = 0; !Location.IsNone() && Depth <= Locations.Num(); ++Depth)
	{
		if (Location == Area)
		{
			return true;
		}
		const FSimLocation *Found = Find(Locations, Location);
		Location = Found ? Found->Parent : NAME_None;
	}
	return false;
}
