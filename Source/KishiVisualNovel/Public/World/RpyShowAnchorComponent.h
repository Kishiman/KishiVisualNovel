#pragma once

#include "CoreMinimal.h"
#include "Components/ArrowComponent.h"
#include "World/RpyShowAnchor.h"

#include "RpyShowAnchorComponent.generated.h"

/**
 * A named place where a world-space show manager puts showables: <show asset="augustina" position="throne" /> stands augustina here.
 * The component's location is where the showable's bottom center (a character's feet) goes, and its arrow (+X) is the way the
 * showable faces, so point it at the camera for a sprite. The arrow is drawn in the editor only.
 */
UCLASS(ClassGroup = (VisualNovel), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent, DisplayName = "VN Show Anchor Component"))
class KISHIVISUALNOVEL_API URpyShowAnchorComponent : public UArrowComponent, public IRpyShowAnchor
{
	GENERATED_BODY()

public:
	URpyShowAnchorComponent(const FObjectInitializer &ObjectInitializer);

	virtual FName GetShowAnchorName_Implementation() const override { return AnchorName; }
	virtual USceneComponent *GetShowAnchorComponent_Implementation() const override { return const_cast<URpyShowAnchorComponent *>(this); }

protected:
	/** The name scripts use in a show's position attribute, as in position="throne". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VN Show Anchor Component")
	FName AnchorName = TEXT("anchor");
};
