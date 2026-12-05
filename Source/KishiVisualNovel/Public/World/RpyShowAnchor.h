#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UObject/Interface.h"

#include "RpyShowAnchor.generated.h"

class USceneComponent;

UINTERFACE(BlueprintType)
class KISHIVISUALNOVEL_API URpyShowAnchor : public UInterface
{
	GENERATED_BODY()
};

/**
 * A named place in the level that a world-space show manager puts showables at: <show asset="augustina" position="throne" />.
 * The VN Show Anchor Component implements it; an actor or another component can too.
 */
class KISHIVISUALNOVEL_API IRpyShowAnchor
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "IRpyShowAnchor|Required", meta = (ToolTip = "Required: return the name a show's position attribute finds this anchor by, as in <show asset=\"augustina\" position=\"throne\" />."))
	FName GetShowAnchorName() const;
	virtual FName GetShowAnchorName_Implementation() const
	{
		UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: IRpyShowAnchor::GetShowAnchorName on %s"), *GetNameSafe(_getUObject()));
		return NAME_None;
	}

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "IRpyShowAnchor|Required", meta = (ToolTip = "Required: return the scene component a showable at this anchor stands on. Its location is where the showable's bottom center (a character's feet) goes, and the showable faces along its +X axis."))
	USceneComponent *GetShowAnchorComponent() const;
	virtual USceneComponent *GetShowAnchorComponent_Implementation() const
	{
		UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: IRpyShowAnchor::GetShowAnchorComponent on %s"), *GetNameSafe(_getUObject()));
		return nullptr;
	}
};

UCLASS()
class KISHIVISUALNOVEL_API URpyShowAnchorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * The scene component of the show anchor named Name: an actor or component implementing IRpyShowAnchor with that name, else the
	 * root of an actor tagged Name (a Target Point works). None, after a warning, when there is none.
	 */
	UFUNCTION(BlueprintPure, Category = "Default|RpyShowAnchor", meta = (WorldContext = "WorldContextObject"))
	static USceneComponent *FindShowAnchor(const UObject *WorldContextObject, FName Name);
};
