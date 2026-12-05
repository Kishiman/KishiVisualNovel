#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Engine/EngineTypes.h"
#include "Script/RpySceneTypes.h"
#include "Showables/Showable.h"

#include "KishiShowableLayer.generated.h"

class APawn;
class UCanvasPanel;
class URpyInstruction;
class USceneComponent;
class UUserWidget;

/** How a showable sits on its layer's canvas, or on its stage in the world. */
UENUM(BlueprintType)
enum class EKishiShowablePlacement : uint8
{
	BottomCenter UMETA(ToolTip = "The showable's bottom center sits at the script position, a fraction of the canvas (or stage) from its bottom center; it is scaled down, never up, to fit. Used for characters and props."),
	Fill UMETA(ToolTip = "The showable is centered and scaled, up or down, to cover the whole canvas (or stage); script positions are ignored. Used for backgrounds."),
};

/**
 * The showables one manager presents on one canvas, or on one stage in the world, tracked by tag: creating them from a showable
 * class, placing and fitting them, playing their show and hide transitions, and the waits the script makes on those transitions.
 * The show manager Base and component own one for characters, and the scene manager Base and component own one for backgrounds.
 * The owner keeps the script state, resolves the showable class, and calls its own hooks; the layer does the rest.
 *
 * On a canvas, widget showables are placed in canvas slots. On a stage (SetStage), actor and component showables are attached to
 * the stage component: the stage is StageSize centimeters wide and tall, its bottom center at the component, upright on the
 * component's Y and Z (up) axes and seen from its +X side, so the viewer's right is the component's -Y. Script positions are
 * fractions of the stage, as on a canvas. A position that names a show anchor (position="throne") attaches the showable to that
 * anchor instead (URpyShowAnchorLibrary::FindShowAnchor). A pawn showable, such as a Character, is not attached: it stands in the
 * level on its own, at the same place, so it can walk from one position to the next (transition="walk").
 */
UCLASS(BlueprintType)
class KISHIVISUALNOVEL_API UKishiShowableLayer : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Owner implements IRpyScriptInterpreterBaseManager, which completions are reported through; a widget owner also creates the widget
	 * showables. Canvas holds the widget showables; it may be set later.
	 */
	void Initialize(UObject *InOwner, UCanvasPanel *InCanvas);
	void SetCanvas(UCanvasPanel *InCanvas) { Canvas = InCanvas; }
	UCanvasPanel *GetCanvas() const { return Canvas; }
	/** Present actor and component showables on Stage, StageSize centimeters wide and tall, instead of on a canvas. */
	void SetStage(USceneComponent *InStage, FVector2D InStageSize);
	USceneComponent *GetStage() const { return Stage; }
	virtual UWorld *GetWorld() const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Showable Layer")
	EKishiShowablePlacement Placement = EKishiShowablePlacement::BottomCenter;
	/** BottomCenter only: scale widget showables down, keeping their bottom center in place, so they never extend past the canvas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Showable Layer")
	bool bFitToCanvas = true;
	/** Size passed to IShowable::SetShowableAsset; sprite and video showables fit their image to it. On a stage, TargetSize pixels span the stage, so a 1920 wide image fills its width. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Showable Layer")
	FVector2D TargetSize = FVector2D(1920.0f, 1080.0f);
	/** Set while the owner replays saved state, which must not make the script wait. */
	bool bRestoringState = false;

	/**
	 * Shows the image under its tag with ShowableClass: reuses the showable when it can switch in place (the same layered sprite), else creates
	 * it and calls IShowable::SetShowableAsset, then plays the show transition. A hide of the tag that is still playing ends first. Returns Wait
	 * while a transition plays inside an instruction, Continue, or Failed after logging why.
	 */
	ERpyInstructionResult Show(const FRpyImage &Image, const FRpySceneOptions &Options, TSubclassOf<UObject> ShowableClass);
	/** Plays the hide transition on the showable under Tag and removes it when it ends. Returns Wait while it plays inside an instruction, else Continue. */
	ERpyInstructionResult Hide(FName Tag, const FRpySceneOptions &Options);
	/**
	 * Keeps the showable under Tag as it is and removes it after Delay, without a transition, as the old background under a new one.
	 * With ReplacementTag, the delay starts when that showable's show transition does, so a replacement still loading (a video before its first frame) never leaves a gap.
	 */
	void RetireShowable(FName Tag, float Delay, FName ReplacementTag = NAME_None);
	/**
	 * Shows Image as the background, under a new tag each time, so the previous background stays under it until its transition ends
	 * (RetireShowable). Returns Failed, after logging why and keeping the previous background, if it cannot be shown.
	 */
	ERpyInstructionResult ReplaceBackground(const FRpyImage &Image, const FRpySceneOptions &Options, TSubclassOf<UObject> ShowableClass);
	/** Hides the background with the transition in Options, as "scene _" does. */
	ERpyInstructionResult ClearBackground(const FRpySceneOptions &Options);
	/** The layer tag of the current background, or None. */
	FName GetBackgroundTag() const { return BackgroundTag; }
	/** Ends every running transition and pending removal at once, and reports the completions the script waits for. */
	void Skip();
	/** Removes every showable and drops the waits without reporting them. */
	void Reset();
	/** Call every frame: refits on a canvas resize, and starts show transitions that waited for the canvas to get a size or for their showable to load. */
	void Tick();

	/**
	 * Creates a showable of ShowableClass under Tag. An actor class that does not implement IShowable itself is presented by its first
	 * component that does; a pawn with none gets a VN Showable Character Component. On a stage, AnchorName (a show anchor) replaces WidgetPosition.
	 */
	UObject *CreateShowableFromClass(TSubclassOf<UObject> ShowableClass, FName Tag, FVector WorldLocation, FRotator WorldRotation, FVector2D WidgetPosition, int32 ZOrder, FName AnchorName = NAME_None);
	UObject *FindShowable(FName Tag) const;
	bool ShowTrackedShowable(FName Tag, const FKishiShowableOptions &Options);
	bool HideTrackedShowable(FName Tag, const FKishiShowableOptions &Options);
	bool RemoveShowable(FName Tag);
	int32 Num() const { return TrackedShowables.Num(); }

private:
	UPROPERTY(Transient)
	UObject *Owner = nullptr;
	UPROPERTY(Transient)
	UCanvasPanel *Canvas = nullptr;
	UPROPERTY(Transient)
	USceneComponent *Stage = nullptr;
	FVector2D StageSize = FVector2D(320.0f, 180.0f);
	/** Creation order of stage showables, so later ones of the same z-order sort in front. */
	int32 NextSortIndex = 0;
	/** ReplaceBackground: the tag of the current background, and how many were shown, to make each tag new. */
	FName BackgroundTag;
	int32 BackgroundCount = 0;
	UPROPERTY(Transient)
	TMap<FName, UObject *> TrackedShowables;
	TMap<FName, FTimerHandle> HideTimers;
	/** Tags whose hide or retirement is still pending; the showable is removed when it ends. */
	TSet<FName> HidingTags;
	/** Tags whose walk the script waits for; Tick reports it when the showable stops animating. */
	TSet<FName> WalkingTags;
	/** Canvas (or stage) size the tracked showables were last fitted to, so they are refitted when it changes. */
	FVector2D FittedCanvasSize = FVector2D::ZeroVector;
	/** Tags waiting to be refitted once their showable stops animating, since an animation restores the scale it started with. */
	TSet<FName> PendingFits;
	/** The content size each showable was last fitted at, to refit when it changes (a video learns its size when it opens). */
	mutable TMap<TWeakObjectPtr<UObject>, FVector2D> FittedContentSizes;
	/** Show transitions waiting for the canvas to get a size, so widgets shown before its first layout pass start at the fitted scale, or for their showable to load (IShowable::IsLoading). */
	TMap<FName, FRpySceneOptions> PendingShowTransitions;
	/** When each pending show transition began waiting (real time), so a showable that never loads is shown after LoadTimeout. */
	TMap<FName, double> PendingShowStartTimes;
	/** Retirements (tag, delay) that start when the show transition of the replacement under the key starts. */
	TMap<FName, TArray<TPair<FName, float>>> RetiresAfterShow;
	static constexpr float LoadTimeout = 2.0f;

	/** A transition the script waits for: completion is reported for Instruction when it ends. */
	struct FShowableWait
	{
		FName Tag;
		TWeakObjectPtr<URpyInstruction> Instruction;
		FTimerHandle Timer;
	};
	TMap<int32, FShowableWait> Waits;
	int32 NextWaitId = 0;

	FString GetOwnerName() const;
	ERpyInstructionResult BeginWait(FName Tag, float Duration, bool bUseTimer = true);
	void FinishWait(int32 Id);
	void FinishWaitsForTag(FName Tag);
	void FinishHide(FName Tag);
	void ClearHideTimer(FName Tag);
	void ClearWaits();
	/** Starts the show transition that waited under Tag, and the retirements waiting for it. */
	void StartPendingShowTransition(FName Tag);
	/** The size the layer fits showables into: the canvas size, or StageSize on a stage. Zero while the canvas has no size. */
	FVector2D GetFitSize() const;
	/**
	 * Places Showable at Position (a fraction of the canvas or stage), or on a stage at the show anchor AnchorName, and returns the offset
	 * from its old place to the new one, which a move transition starts from: in the frame of its new parent, or in world space for a pawn.
	 */
	FVector PlaceShowable(UObject *Showable, FVector2D Position, int32 ZOrder, FName AnchorName = NAME_None);
	bool IsShowableAt(UObject *Showable, FVector2D Position, FName AnchorName = NAME_None) const;
	/** The offset that puts Showable just past the canvas (or stage) edge named by Direction. */
	FVector GetOffscreenOffset(UObject *Showable, ERPYTransitionDirection Direction) const;
	void FitShowable(UObject *Showable) const;
	/** Keeps a showable that waits for its transition out of sight. */
	void HideUntilTransition(UObject *Showable) const;
	void PlayShowableTransition(UObject *Showable, const FRpySceneOptions &Options, bool bShow, FVector MoveFrom = FVector::ZeroVector, bool bEnters = false);

	FVector2D PlaceWidgetShowable(UObject *Showable, FVector2D Position, int32 ZOrder) const;
	FVector2D GetWidgetOffscreenOffset(UObject *Showable, ERPYTransitionDirection Direction) const;
	void FitWidgetShowable(UObject *Showable) const;
	/** The stage-local location a showable at Position rests at. */
	FVector GetStageLocation(FVector2D Position) const;
	/** Where a stage showable at Position or AnchorName rests: the component it attaches to (the stage or the anchor) and its location there. */
	void GetStageTarget(FVector2D Position, FName AnchorName, USceneComponent *&OutParent, FVector &OutLocal) const;
	/** The world transform a pawn stands at for that target: its feet there, facing the parent's +X, upright. */
	static FTransform GetPawnTarget(const APawn *Pawn, const USceneComponent *Parent, const FVector &Local);
	/** The pawn a showable presents, itself or its owner, or None. A pawn is not attached to the stage. */
	static APawn *GetShowablePawn(UObject *Showable);
	/** The object that presents a spawned actor: the actor, its first IShowable component, or a VN Showable Character Component added to a pawn. */
	static UObject *ResolveActorShowable(AActor *Actor);
	/** The show anchor a position names, or None for a stage position. */
	static FName GetAnchorName(const FRpySceneOptions &Options);
	/** The scene component a stage showable is moved by: an actor's root, or the root of the actor a component showable was spawned on. */
	static USceneComponent *GetStageRoot(UObject *Showable);
	/** The scene component a stage showable is scaled by: the showable itself when it is a scene component, else its stage root. */
	static USceneComponent *GetStageScaled(UObject *Showable);
	/** The pixel size of a showable's widget content (a widget, or a widget component's widget), or zero when it has none. */
	static FVector2D GetContentSize(UObject *Showable, bool bPrepass);
};
