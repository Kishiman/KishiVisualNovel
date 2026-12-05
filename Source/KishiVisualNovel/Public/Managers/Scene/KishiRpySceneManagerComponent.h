#pragma once

#include "CoreMinimal.h"
#include "Managers/Scene/RpySceneManager.h"
#include "Player/KishiRpyManagerComponentBase.h"
#include "Settings/KishiVisualNovelSettings.h"

#include "KishiRpySceneManagerComponent.generated.h"

class ALevelSequenceActor;
class UKishiShowableLayer;
class ULevelSequence;
class ULevelSequencePlayer;

/**
 * World-space scene manager: shows a script's backgrounds on a stage in the level instead of behind the VN player's widgets, and
 * moves the camera like the scene manager widget does. Add it to the actor that has the VN Main Component; the VN player then
 * uses it instead of its scene manager widget.
 *
 * A background image fills the stage (it is scaled to cover StageSize) and plays its transition over the previous one, which stays
 * under it until the transition ends. A level sequence image plays on the scene camera, and a scene's "layer" attaches the camera to
 * a scene anchor (a VN Camera Anchor Component, or an AnchorClass actor tagged with the layer).
 */
UCLASS(ClassGroup = (VisualNovel), Blueprintable, meta = (BlueprintSpawnableComponent, DisplayName = "VN Scene Manager Component"))
class KISHIVISUALNOVEL_API UKishiRpySceneManagerComponent : public UKishiRpyManagerComponentBase, public IRpySceneManager
{
	GENERATED_BODY()

public:
	UKishiRpySceneManagerComponent();

	// IRpyScriptInterpreterBaseManager
	virtual void SetInterpreter_Implementation(const TScriptInterface<IRpyScriptInterpreter> &InInterpreter) override { Interpreter = InInterpreter; }
	virtual TScriptInterface<IRpyScriptInterpreter> GetInterpreter_Implementation() const override { return Interpreter; }
	virtual void OnInstructionComplete_Implementation() override { OnManagerInstructionComplete(); }
	virtual void OnDialogueViseme_Implementation(FName Name, EMouthViseme Viseme, float TimeOffset) override { OnManagerViseme(Name, Viseme, TimeOffset); }
	virtual void OnScriptComplete_Implementation() override { OnManagerScriptComplete(); }
	/** Ends a running background transition at once and reports the completion the script waits for. */
	virtual void OnSkipRequested_Implementation() override;
	virtual void Reset_Implementation() override;

	// IRpySceneManager
	virtual FRpySceneManagerState GetSceneManagerState_Implementation() const override { return SceneState; }
	virtual void SetSceneManagerState_Implementation(const FRpySceneManagerState &State) override;
	virtual ERpyInstructionResult Scene_Implementation(FRpyImage Image, FRpySceneOptions Options) override;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction) override;

	/** Rows checked before the showable registry in Project Settings. Only the world showable class is used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Scene Manager Component|Setup")
	TArray<FKishiShowableClassEntry> ShowableClassOverrides;
	/** The world showable for an asset class that no row gives one. The default, VN Showable Widget Component, shows the asset's widget showable in the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Scene Manager Component|Setup", meta = (MustImplement = "Showable"))
	TSubclassOf<UObject> DefaultWorldShowableClass;
	/** Size passed to IShowable::SetShowableAsset; the background is then scaled to cover the stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Scene Manager Component|Setup")
	FVector2D SceneTargetSize = FVector2D(1920.0f, 1080.0f);

	/** Binding tag that marks the camera track in a scene's level sequence; see the scene manager widget Base. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Scene Manager Component|Camera")
	FName CameraBindingTag = FName(TEXT("Camera"));
	/** Class of the actors that "layer" names. FindSceneAnchor matches an actor of this class whose tags contain the layer name. None matches any actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Scene Manager Component|Camera")
	TSubclassOf<AActor> AnchorClass;
	/** When set, Reset puts the scene camera back on the parent and relative transform it had before the first anchor attach. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Rpy Scene Manager Component|Camera")
	bool bRestoreCameraOnReset = true;

	UPROPERTY(BlueprintReadOnly, Category = "Kishi Rpy Scene Manager Component|State")
	FRpySceneManagerState SceneState;
	/** The backgrounds on the stage: the current one, and the previous one while the current one's transition plays. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kishi Rpy Scene Manager Component|State")
	UKishiShowableLayer *ShowableLayer = nullptr;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kishi Rpy Scene Manager Component|State")
	ULevelSequencePlayer *ActiveLevelSequencePlayer = nullptr;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kishi Rpy Scene Manager Component|State")
	ALevelSequenceActor *ActiveLevelSequenceActor = nullptr;
	/** The camera attached to a scene anchor, and where it was before. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Kishi Rpy Scene Manager Component|State")
	FRpyAnchoredCamera AnchoredCamera;

	/** Optional override. Returns the camera actor that scene anchors and level sequences move. The default returns the view target of the owning pawn's controller, else of the first player. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Kishi Rpy Scene Manager Component|Hooks")
	AActor *FindSceneCamera() const;
	/** Optional override. Returns the component a scene's "layer" attaches the camera to, or None to leave the camera where it is. The default is URpySceneManagerLibrary::FindSceneAnchor with AnchorClass. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Kishi Rpy Scene Manager Component|Hooks")
	USceneComponent *FindSceneAnchor(FName Layer) const;
	/** Optional override. Returns the world showable class for a background image. The default resolves its asset class in world space against ShowableClassOverrides, then the registry, then uses DefaultWorldShowableClass. */
	UFUNCTION(BlueprintNativeEvent, Category = "Kishi Rpy Scene Manager Component|Hooks")
	TSubclassOf<UObject> ResolveShowableClass(const FRpyImage &Image) const;

	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Rpy Scene Manager Component|Hooks", meta = (ToolTip = "Optional hook called after a scene is requested."))
	void OnSceneRequested(const FRpyImage &Image, const FRpySceneOptions &Options);

	/** Stops the active scene level sequence, then plays Sequence once with its camera binding retargeted at Camera. */
	UFUNCTION(BlueprintCallable, Category = "Kishi Rpy Scene Manager Component")
	bool PlaySceneSequence(ULevelSequence *Sequence, AActor *Camera);
	/** Stops and destroys the active scene level sequence. */
	UFUNCTION(BlueprintCallable, Category = "Kishi Rpy Scene Manager Component")
	void StopSceneSequence();

private:
	/** Applies the scene's layer anchor and level sequence transition to the scene camera. */
	void ApplySceneCameraTransition(const FRpySceneOptions &Options);
	/** The layer, created on first use and kept in step with the Setup properties. */
	UKishiShowableLayer *GetLayer();
};
