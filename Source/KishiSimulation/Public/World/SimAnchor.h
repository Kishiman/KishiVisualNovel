#pragma once

#include "CoreMinimal.h"
#include "Case/SimCaseTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UObject/Interface.h"

#include "SimAnchor.generated.h"

class USceneComponent;

UINTERFACE(BlueprintType)
class KISHISIMULATION_API USimAnchor : public UInterface
{
	GENERATED_BODY()
};

/**
 * A named place in the level. A case rule only names a location, such as "location": "cockpit"; the anchor with that name says where it is.
 * "cockpit.tina_mucklow" is the spot for one subject or object in the cockpit, and everyone else uses "cockpit".
 * The Sim Anchor Component implements it; an actor or another component can too.
 */
class KISHISIMULATION_API ISimAnchor
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimAnchor|Required", meta = (ToolTip = "Required: return the name of this anchor: a location's id, or <location>.<subject or object> for a spot of their own."))
	FName GetSimAnchorName() const;
	virtual FName GetSimAnchorName_Implementation() const
	{
		UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimAnchor::GetSimAnchorName on %s"), *GetNameSafe(_getUObject()));
		return NAME_None;
	}

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimAnchor|Required", meta = (ToolTip = "Required: return the scene component that marks the place. A subject's feet go at its location, facing along its +X axis."))
	USceneComponent *GetSimAnchorComponent() const;
	virtual USceneComponent *GetSimAnchorComponent_Implementation() const
	{
		UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimAnchor::GetSimAnchorComponent on %s"), *GetNameSafe(_getUObject()));
		return nullptr;
	}
};

/** The anchors in the level. Collect them again after loading or unloading part of it. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimAnchorSet
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	TMap<FName, USceneComponent *> Anchors;
};

UCLASS()
class KISHISIMULATION_API USimAnchorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Find every anchor in the level. Problems lists the names used twice, and the places subjects can go that have no anchor. With a scene, only the places in that scene need one. */
	UFUNCTION(BlueprintCallable, Category = "Sim Anchor Library", meta = (WorldContext = "WorldContextObject"))
	static FSimAnchorSet CollectAnchors(const UObject *WorldContextObject, const FSimCase &Case, TArray<FString> &Problems, FName Scene = NAME_None);

	/** The anchor for a subject or object at a location: their own spot, else the location, else the place that contains it. None if there is none. */
	UFUNCTION(BlueprintPure, Category = "Sim Anchor Library")
	static USceneComponent *FindAnchor(const FSimAnchorSet &Anchors, const FSimCase &Case, FName Location, FName Entity);
};
