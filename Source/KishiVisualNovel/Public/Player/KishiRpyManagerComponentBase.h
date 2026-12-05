#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Player/RpyScriptInterpreter.h"
#include "Player/RpyScriptInterpreterBaseManager.h"

#include "KishiRpyManagerComponentBase.generated.h"

/**
 * Shared native behavior for world-space manager components, the counterpart of the manager widget Base (UKishiRpyManagerWidgetBase).
 * Add a concrete manager component, such as the VN Show Manager Component, to the actor that has the VN Main Component: the VN player
 * uses it instead of its manager widget of the same kind.
 *
 * The component is the stage its showables stand on: StageSize centimeters wide and tall, its bottom center at the component, upright
 * on the component's Y and Z (up) axes and seen from its +X side (the viewer's right is the component's -Y). Point the component's X
 * axis at the camera. Script positions are fractions of the stage, as on screen.
 */
UCLASS(Abstract, Blueprintable, meta = (DisplayName = "VN Manager Component Base"))
class KISHIVISUALNOVEL_API UKishiRpyManagerComponentBase : public USceneComponent
{
	GENERATED_BODY()

public:
	UKishiRpyManagerComponentBase();

	/** The stage width and height in centimeters. TargetSize pixels span it, so a 1920 x 1080 background fills a 320 x 180 stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Manager Component Base|Stage", meta = (ClampMin = "1.0"))
	FVector2D StageSize = FVector2D(320.0f, 180.0f);

	/** Draws the stage outline in the world while the game runs, to line it up with the level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Manager Component Base|Stage")
	bool bDrawStage = false;

protected:
	/** Reports a stage whose component is scaled: StageSize sizes the stage, and a scale of 0 on an axis flattens every showable on it. */
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction) override;

	/** The camera scene managers move: the view target of the controller of the pawn that owns this component, else of the first player. */
	AActor *FindViewTarget() const;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kishi Rpy Manager Component Base")
	TScriptInterface<IRpyScriptInterpreter> Interpreter;

	/** Optional hook called when the interpreter reports a completed instruction. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Rpy Manager Component Base|Hooks")
	void OnManagerInstructionComplete();
	/** Optional hook called when the dialogue viseme changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Rpy Manager Component Base|Hooks")
	void OnManagerViseme(FName Name, EMouthViseme Viseme, float TimeOffset);
	/** Optional hook called when the script completes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Rpy Manager Component Base|Hooks")
	void OnManagerScriptComplete();
	/** Optional hook called when the manager resets. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Rpy Manager Component Base|Hooks")
	void OnManagerReset();
};
