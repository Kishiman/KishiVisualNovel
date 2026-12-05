#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "Animation/KishiAnimationComponent.h"
#include "Showables/LayeredSpriteHandler.h"
#include "Showables/Showable.h"

#include "KishiShowableWidgetComponent.generated.h"

/**
 * Presents a widget showable in the world: the world showable that VN Show and Scene Manager Components use for an asset class
 * whose registry row has no world showable class. It hosts the widget showable for the asset (ShowableWidgetClass, else the
 * registry's widget showable class), passes the asset and the show and hide options to it, and draws it at its desired size.
 * The widget plays fades, zooms and the other in-place transitions; this component plays the ones that travel (move, ease) in
 * the world. Layered sprite calls are passed to the widget, so attribute changes and dialogue visemes work as on screen.
 */
UCLASS(ClassGroup = (VisualNovel), Blueprintable, meta = (BlueprintSpawnableComponent, DisplayName = "VN Showable Widget Component"))
class KISHIVISUALNOVEL_API UKishiShowableWidgetComponent : public UWidgetComponent, public IShowable, public ILayeredSpriteHandler
{
	GENERATED_BODY()

public:
	UKishiShowableWidgetComponent(const FObjectInitializer &ObjectInitializer);

	/** The widget showable that presents the asset. None uses the widget showable class the registry in Project Settings maps the asset's class to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VN Showable Widget Component", meta = (MustImplement = "Showable"))
	TSubclassOf<UUserWidget> ShowableWidgetClass;

	/** Broadcast when an animation of this component or of its widget ends. */
	UPROPERTY(BlueprintAssignable, Category = "VN Showable Widget Component")
	FKishiAnimationEnded OnAnimationEnded;

	// IShowable
	virtual bool SetShowableAsset_Implementation(UObject *Asset, FVector2D TargetSize) override;
	/** Options.From and Options.To are offsets from where this component rests, in its parent's frame (centimeters), as a showable layer's stage passes them. */
	virtual void Show_Implementation(const FKishiShowableOptions &Options) override;
	virtual void Hide_Implementation(const FKishiShowableOptions &Options) override;
	virtual bool IsShown_Implementation() const override;
	virtual bool IsLoading_Implementation() const override;

	// IAnimatable
	/** Moves this component from From to To, offsets from where it rests, in its parent's frame. Space is ignored. */
	virtual void Animate_Implementation(FVector From, FVector To, bool bUseFrom, EKishiAnimationType Type, float Delay, EKishiAnimationSpace AnimationSpace, float Duration) override;
	virtual void Skip_Implementation() override;
	virtual bool IsAnimating_Implementation() const override;
	virtual void HandleAnimationEnded_Implementation() override;

	// ILayeredSpriteHandler, passed to the widget
	virtual ULayeredSprite *GetSprite_Implementation() const override;
	virtual void SetSprite_Implementation(ULayeredSprite *Sprite) override;
	virtual bool GetLayerDisplay_Implementation(FName LayerName) const override;
	virtual void SetLayerDisplay_Implementation(FName LayerName, bool Value) override;
	virtual void OnSpeakerViseme_Implementation(EMouthViseme Viseme, float TimeOffset) override;

	/** The hosted widget showable, or None before SetShowableAsset. */
	UFUNCTION(BlueprintPure, Category = "VN Showable Widget Component")
	UUserWidget *GetShowableWidget() const;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction) override;

private:
	/** Options for the widget: the same transition, without the travel this component plays. */
	static FKishiShowableOptions WithoutTravel(const FKishiShowableOptions &Options);
	void FinishTravel();

	FVector RestLocation = FVector::ZeroVector;
	FVector TravelFrom = FVector::ZeroVector;
	FVector TravelTo = FVector::ZeroVector;
	float TravelElapsed = 0.0f;
	float TravelDelay = 0.0f;
	float TravelDuration = 0.0f;
	bool bTraveling = false;
	bool bEaseTravel = false;
	bool bHideAfterTravel = false;
};
