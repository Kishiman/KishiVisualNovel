#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Animation/KishiAnimationComponent.h"
#include "Showables/LayeredSpriteHandler.h"
#include "Showables/Showable.h"

#include "KishiShowableCharacterComponent.generated.h"

class AAIController;
class APawn;

/**
 * Presents its owner, a pawn such as a Character, as a showable of a world-space show manager. The VN Show Manager Component spawns
 * the actor its Image Actor Classes map an image to, and adds this component when the actor has no showable of its own; add it to the
 * Blueprint yourself to change its settings or handle its hooks.
 *
 * The show manager stands the pawn at the script position (a stage position or a show anchor), facing the way the stage or anchor
 * faces. Shown again at another position, the pawn cuts there, or with transition="walk" walks there on the navigation mesh, through
 * its AI controller, then turns to the new facing; the script waits until it has arrived. "move" and "ease" glide it there instead.
 * A click ends the walk at once, at its destination.
 */
UCLASS(ClassGroup = (VisualNovel), Blueprintable, meta = (BlueprintSpawnableComponent, DisplayName = "VN Showable Character Component"))
class KISHIVISUALNOVEL_API UKishiShowableCharacterComponent : public UActorComponent, public IShowable, public ILayeredSpriteHandler
{
	GENERATED_BODY()

public:
	UKishiShowableCharacterComponent();

	/** How close to its destination, in centimeters, a walk ends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Showable Character Component", meta = (ClampMin = "1.0"))
	float AcceptanceRadius = 10.0f;
	/** How fast the pawn turns to the facing of its position after it arrives, in degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Showable Character Component", meta = (ClampMin = "1.0"))
	float TurnRate = 540.0f;
	/** A walk that has not arrived after this many seconds ends at its destination, so a blocked path never stalls the script. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kishi Showable Character Component", meta = (ClampMin = "0.1"))
	float WalkTimeout = 20.0f;

	/** Broadcast when a walk, a glide or the turn after it ends. */
	UPROPERTY(BlueprintAssignable, Category = "Kishi Showable Character Component")
	FKishiAnimationEnded OnAnimationEnded;

	/** The asset the script showed for this pawn (a layered sprite for a character with a 2D sprite too), or None. */
	UFUNCTION(BlueprintPure, Category = "Kishi Showable Character Component")
	UObject *GetShowableAsset() const { return ShowableAsset; }

	// IShowable
	/** Keeps the asset and calls OnCharacterAsset; a character does not need one, so this always succeeds. */
	virtual bool SetShowableAsset_Implementation(UObject *Asset, FVector2D TargetSize) override;
	/** Options.From and Options.To are offsets in world space from where the show manager stood the pawn. */
	virtual void Show_Implementation(const FKishiShowableOptions &Options) override;
	virtual void Hide_Implementation(const FKishiShowableOptions &Options) override;
	virtual bool IsShown_Implementation() const override;
	virtual bool IsLoading_Implementation() const override { return false; }

	// IAnimatable
	/** Walks (Type Walk) or glides (other types) the pawn from From to To, offsets from where it stands. Space is ignored. */
	virtual void Animate_Implementation(FVector From, FVector To, bool bUseFrom, EKishiAnimationType Type, float Delay, EKishiAnimationSpace AnimationSpace, float Duration) override;
	virtual void Skip_Implementation() override;
	virtual bool IsAnimating_Implementation() const override { return Motion != EMotion::None; }
	virtual void HandleAnimationEnded_Implementation() override { OnAnimationEnded.Broadcast(); }

	// ILayeredSpriteHandler: attributes and visemes reach the hooks below.
	virtual ULayeredSprite *GetSprite_Implementation() const override;
	virtual void SetSprite_Implementation(ULayeredSprite *Sprite) override { ShowableAsset = Sprite; }
	virtual bool GetLayerDisplay_Implementation(FName LayerName) const override { return false; }
	virtual void SetLayerDisplay_Implementation(FName LayerName, bool Value) override {}
	virtual void OnSpeakerViseme_Implementation(EMouthViseme Viseme, float TimeOffset) override { OnCharacterViseme(Viseme, TimeOffset); }

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction) override;

	/** Optional hook called when the script shows an asset for this pawn, such as to pick a mesh or outfit from it. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Showable Character Component|Hooks")
	void OnCharacterAsset(UObject *Asset);
	/** Optional hook called when a show has attributes, as in attributes="happy", such as to play an expression or a pose. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Showable Character Component|Hooks")
	void OnCharacterAttributes(const FString &Attributes);
	/** Optional hook called when this character speaks and its mouth viseme changes, for lip sync. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Showable Character Component|Hooks")
	void OnCharacterViseme(EMouthViseme Viseme, float TimeOffset);
	/** Optional hook called when the pawn is shown (bShown) or hidden, with the transition; the pawn is hidden in game when a hide starts. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Showable Character Component|Hooks")
	void OnCharacterShown(bool bShown, const FKishiShowableOptions &Options);
	/** Optional hook called when a walk starts, and when it ends (bArrived), before the pawn turns to its new facing. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kishi Showable Character Component|Hooks")
	void OnCharacterWalk(bool bArrived, FVector Destination);

private:
	enum class EMotion : uint8
	{
		None,
		Walk,
		Glide,
		Turn
	};

	APawn *GetPawn() const;
	AAIController *GetAIController(bool bSpawnIfMissing) const;
	void Teleport(const FVector &Location, const FRotator &Rotation) const;
	void BeginWalk();
	void BeginGlide(const FVector &From, const FVector &To, float Delay, float Duration, bool bEase);
	void BeginTurn();
	/** Ends the current motion: bAtTarget puts the pawn at its target and facing at once; otherwise it stays where it is. */
	void EndMotion(bool bAtTarget);

	UPROPERTY(Transient)
	UObject *ShowableAsset = nullptr;

	EMotion Motion = EMotion::None;
	/** Where the show manager stood the pawn, and its facing there. */
	FVector RestLocation = FVector::ZeroVector;
	FRotator RestRotation = FRotator::ZeroRotator;
	bool bHasRest = false;
	/** The location the current motion ends at. */
	FVector TargetLocation = FVector::ZeroVector;
	FVector GlideFrom = FVector::ZeroVector;
	float MotionElapsed = 0.0f;
	float MotionDelay = 0.0f;
	float MotionDuration = 0.0f;
	bool bEaseGlide = false;
	bool bHideAfterMotion = false;
	bool bHidden = false;
};
