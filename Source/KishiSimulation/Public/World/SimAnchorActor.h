#pragma once

#include "CoreMinimal.h"
#include "Components/ArrowComponent.h"
#include "GameFramework/Actor.h"
#include "World/SimAnchor.h"

#include "SimAnchorActor.generated.h"

/** A named place for the simulation. Subjects stand at its location, face along its arrow, and take its scale. The arrow is drawn in the editor only. */
UCLASS(ClassGroup = (Simulation), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent, DisplayName = "Sim Anchor Component"))
class KISHISIMULATION_API USimAnchorComponent : public UArrowComponent, public ISimAnchor
{
	GENERATED_BODY()

public:
	USimAnchorComponent(const FObjectInitializer &ObjectInitializer);

	virtual FName GetSimAnchorName_Implementation() const override { return AnchorName; }
	virtual USceneComponent *GetSimAnchorComponent_Implementation() const override { return const_cast<USimAnchorComponent *>(this); }

	/** A location's id, such as cockpit, or a spot for one subject or object, such as cockpit.tina_mucklow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sim Anchor Component")
	FName AnchorName;
};

/** An actor that is only an anchor, to drop in a level. */
UCLASS(meta = (DisplayName = "Sim Anchor"))
class KISHISIMULATION_API ASimAnchorActor : public AActor
{
	GENERATED_BODY()

public:
	ASimAnchorActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim Anchor")
	USimAnchorComponent *Anchor;
};
