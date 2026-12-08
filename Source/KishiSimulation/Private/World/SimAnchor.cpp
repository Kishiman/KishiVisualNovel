#include "World/SimAnchor.h"

#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

FSimAnchorSet USimAnchorLibrary::CollectAnchors(const UObject *WorldContextObject, const FSimCase &Case, TArray<FString> &Problems, FName Scene)
{
	FSimAnchorSet Result;
	Problems.Reset();
	UWorld *World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (!World)
	{
		return Result;
	}

	const auto Add = [&](UObject *Object) {
		if (!IsValid(Object) || !Object->GetClass()->ImplementsInterface(USimAnchor::StaticClass()))
		{
			return;
		}
		const FName Name = ISimAnchor::Execute_GetSimAnchorName(Object);
		USceneComponent *Component = ISimAnchor::Execute_GetSimAnchorComponent(Object);
		if (Name.IsNone() || !Component)
		{
			Problems.Add(FString::Printf(TEXT("%s has no anchor name or component"), *Object->GetPathName(World)));
		}
		else if (Result.Anchors.Contains(Name))
		{
			Problems.Add(FString::Printf(TEXT("two anchors are named \"%s\""), *Name.ToString()));
		}
		else
		{
			Result.Anchors.Add(Name, Component);
		}
	};
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		Add(*It);
		for (UActorComponent *Component : It->GetComponents())
		{
			Add(Component);
		}
	}

	TArray<FName> Places;
	for (const FSimLocation &Location : Case.Locations)
	{
		if (Location.Links.Num() > 0)
		{
			Places.Add(Location.Id);
		}
	}
	for (const FSimSubject &Subject : Case.Subjects)
	{
		Places.AddUnique(Subject.StartLocation);
	}
	for (const FName Place : Places)
	{
		if (!Result.Anchors.Contains(Place) && (Scene.IsNone() || Case.GetScene(Place) == Scene))
		{
			Problems.Add(FString::Printf(TEXT("there is no anchor named \"%s\""), *Place.ToString()));
		}
	}
	return Result;
}

USceneComponent *USimAnchorLibrary::FindAnchor(const FSimAnchorSet &Anchors, const FSimCase &Case, FName Location, FName Entity)
{
	if (USceneComponent *const *Own = Anchors.Anchors.Find(FName(*FString::Printf(TEXT("%s.%s"), *Location.ToString(), *Entity.ToString()))))
	{
		return *Own;
	}
	for (int32 Depth = 0; !Location.IsNone() && Depth <= Case.Locations.Num(); ++Depth)
	{
		if (USceneComponent *const *Found = Anchors.Anchors.Find(Location))
		{
			return *Found;
		}
		const FSimLocation *Definition = FSimCase::Find(Case.Locations, Location);
		Location = Definition ? Definition->Parent : NAME_None;
	}
	return nullptr;
}
