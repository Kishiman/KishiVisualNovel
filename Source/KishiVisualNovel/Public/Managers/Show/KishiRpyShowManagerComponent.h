#pragma once

#include "CoreMinimal.h"
#include "Managers/Show/RpyShowManager.h"
#include "Player/KishiRpyManagerComponentBase.h"
#include "Settings/KishiVisualNovelSettings.h"

#include "KishiRpyShowManagerComponent.generated.h"

class UKishiShowableLayer;

/**
 * World-space show manager: shows a script's characters and props on a stage in the level instead of on the VN player's canvas.
 * Add it to the actor that has the VN Main Component; the VN player then uses it instead of its show manager widget.
 *
 * Show resolves the world showable class for the image (ImageActorClasses by tag, then ShowableClassOverrides and the registry in
 * Project Settings by asset class, then DefaultWorldShowableClass) and hands the image to its showable layer, which spawns the
 * showable, attaches it to this component, places it at the script position on the stage and plays its transitions. A position
 * that names a show anchor (position="throne") puts it at that VN Show Anchor Component instead. The component keeps the show state.
 */
UCLASS(ClassGroup = (VisualNovel), Blueprintable, meta = (BlueprintSpawnableComponent, DisplayName = "VN Show Manager Component"))
class KISHIVISUALNOVEL_API UKishiRpyShowManagerComponent : public UKishiRpyManagerComponentBase, public IRpyShowManager
{
	GENERATED_BODY()

public:
	UKishiRpyShowManagerComponent();

	// IRpyScriptInterpreterBaseManager
	virtual void SetInterpreter_Implementation(const TScriptInterface<IRpyScriptInterpreter> &InInterpreter) override { Interpreter = InInterpreter; }
	virtual TScriptInterface<IRpyScriptInterpreter> GetInterpreter_Implementation() const override { return Interpreter; }
	virtual void OnInstructionComplete_Implementation() override { OnManagerInstructionComplete(); }
	virtual void OnDialogueViseme_Implementation(FName Name, EMouthViseme Viseme, float TimeOffset) override;
	virtual void OnScriptComplete_Implementation() override { OnManagerScriptComplete(); }
	/** Ends every running show and hide transition at once and reports the completions the script waits for. */
	virtual void OnSkipRequested_Implementation() override;
	virtual void Reset_Implementation() override;

	// IRpyShowManager
	virtual FRpyShowManagerState GetShowManagerState_Implementation() const override { return ShowState; }
	virtual void SetShowManagerState_Implementation(const FRpyShowManagerState &State) override;
	virtual ERpyInstructionResult Show_Implementation(FRpyImage Image, FRpySceneOptions Options) override;
	virtual ERpyInstructionResult Hide_Implementation(FName Tag, FRpySceneOptions Options) override;

	UFUNCTION(BlueprintPure, Category = "Kishi Rpy Show Manager Component|Showables", meta = (ToolTip = "Return the showable tracked under Tag, or None."))
	UObject *FindShowable(FName Tag) const;

	UFUNCTION(BlueprintCallable, Category = "Kishi Rpy Show Manager Component|Showables", meta = (ToolTip = "Stop tracking the showable under Tag and remove it from the world."))
	bool RemoveShowable(FName Tag);

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction) override;

	/** Scale showables down, keeping their bottom center in place, so they never extend past the stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Show Manager Component|Setup")
	bool bFitShowablesToStage = true;
	/**
	 * Actors shown for images, by image tag: with augustina mapped to a Character Blueprint, <show asset="augustina"> spawns that character
	 * instead of the sprite, so one script shows a sprite on the VN player's widget and a character here. Shown again at another position
	 * with transition="walk", a character walks there. A pawn without a showable of its own gets a VN Showable Character Component.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Show Manager Component|Setup")
	TMap<FName, TSubclassOf<AActor>> ImageActorClasses;
	/** Rows checked before the showable registry in Project Settings. Only the world showable class is used. Not needed for sprites, videos and layered sprites: the registry already shows them in the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Show Manager Component|Setup")
	TArray<FKishiShowableClassEntry> ShowableClassOverrides;
	/** The world showable for an asset class that no row gives one. The default, VN Showable Widget Component, shows the asset's widget showable in the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Show Manager Component|Setup", meta = (MustImplement = "Showable"))
	TSubclassOf<UObject> DefaultWorldShowableClass;
	/** Size passed to IShowable::SetShowableAsset; sprite and video showables fit their image to it. TargetSize pixels span the stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Show Manager Component|Setup")
	FVector2D ShowTargetSize = FVector2D(1920.0f, 1080.0f);
	UPROPERTY(BlueprintReadOnly, Category = "Kishi Rpy Show Manager Component|State")
	FRpyShowManagerState ShowState;
	/** The showables on the stage, tracked by tag. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kishi Rpy Show Manager Component|State")
	UKishiShowableLayer *ShowableLayer = nullptr;

	/** Optional hook: pick the showable class for an image. The default uses ImageActorClasses for the image's tag, else resolves the image's asset class in world space against ShowableClassOverrides, then the registry in Project Settings, then uses DefaultWorldShowableClass. */
	UFUNCTION(BlueprintNativeEvent, Category = "Kishi Rpy Show Manager Component|Hooks")
	TSubclassOf<UObject> ResolveShowableClass(const FRpyImage &Image) const;
	virtual TSubclassOf<UObject> ResolveShowableClass_Implementation(const FRpyImage &Image) const;

	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Rpy Show Manager Component|Hooks", meta = (ToolTip = "Optional hook called after an image is shown."))
	void OnShowRequested(const FRpyImage &Image, const FRpySceneOptions &Options);
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Rpy Show Manager Component|Hooks", meta = (ToolTip = "Optional hook called when an image is hidden."))
	void OnHideRequested(FName Tag, const FRpySceneOptions &Options);

private:
	/** The layer, created on first use and kept in step with the Setup properties. */
	UKishiShowableLayer *GetLayer();
};
