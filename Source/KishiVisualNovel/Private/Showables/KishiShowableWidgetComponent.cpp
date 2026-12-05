#include "Showables/KishiShowableWidgetComponent.h"

#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "Settings/KishiVisualNovelSettings.h"

UKishiShowableWidgetComponent::UKishiShowableWidgetComponent(const FObjectInitializer &ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetWidgetSpace(EWidgetSpace::World);
	// The render target follows the widget, which sizes itself to the asset; the showable layer scales the component to the stage.
	SetDrawAtDesiredSize(true);
	SetBlendMode(EWidgetBlendMode::Transparent);
	SetTickWhenOffscreen(true);
	SetWindowFocusable(false);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
}

UUserWidget *UKishiShowableWidgetComponent::GetShowableWidget() const
{
	UUserWidget *Hosted = GetUserWidgetObject();
	return IsValid(Hosted) && Hosted->GetClass()->ImplementsInterface(UShowable::StaticClass()) ? Hosted : nullptr;
}

bool UKishiShowableWidgetComponent::SetShowableAsset_Implementation(UObject *Asset, FVector2D TargetSize)
{
	if (!IsValid(Asset))
	{
		UE_LOG(LogTemp, Error, TEXT("%s: SetShowableAsset needs an asset."), *GetName());
		return false;
	}
	TSubclassOf<UUserWidget> HostedClass = ShowableWidgetClass;
	if (!HostedClass)
	{
		const TSubclassOf<UObject> Resolved = UKishiVisualNovelSettings::ResolveShowableClass(Asset->GetClass(), EKishiShowableSpace::Widget);
		if (Resolved && Resolved->IsChildOf(UUserWidget::StaticClass()))
			HostedClass = Resolved.Get();
	}
	if (!HostedClass)
	{
		UE_LOG(LogTemp, Error, TEXT("%s: no widget showable for %s (%s). Set ShowableWidgetClass, or add a row for its asset class to Showables in Project Settings > Plugins > Kishi Visual Novel."),
			   *GetName(), *Asset->GetName(), *Asset->GetClass()->GetName());
		return false;
	}
	if (GetWidgetClass() != HostedClass || !GetUserWidgetObject())
	{
		SetWidgetClass(HostedClass);
		if (!GetUserWidgetObject())
			InitWidget();
		if (!GetUserWidgetObject() && GetWorld())
			SetWidget(CreateWidget<UUserWidget>(GetWorld(), HostedClass));
	}
	UUserWidget *Hosted = GetShowableWidget();
	if (!Hosted)
	{
		UE_LOG(LogTemp, Error, TEXT("%s: could not create widget showable %s."), *GetName(), *GetNameSafe(HostedClass.Get()));
		return false;
	}
	return IShowable::Execute_SetShowableAsset(Hosted, Asset, TargetSize);
}

FKishiShowableOptions UKishiShowableWidgetComponent::WithoutTravel(const FKishiShowableOptions &Options)
{
	FKishiShowableOptions Result = Options;
	Result.From = FVector::ZeroVector;
	Result.To = FVector::ZeroVector;
	Result.bUseFrom = false;
	Result.Space = EKishiAnimationSpace::ParentWidget;
	return Result;
}

void UKishiShowableWidgetComponent::Show_Implementation(const FKishiShowableOptions &Options)
{
	if (bTraveling)
		FinishTravel();
	bHideAfterTravel = false;
	SetVisibility(true, true);
	if (UUserWidget *Hosted = GetShowableWidget())
		IShowable::Execute_Show(Hosted, WithoutTravel(Options));
	if (Options.bUseFrom || !Options.To.IsNearlyZero())
		IAnimatable::Execute_Animate(this, Options.From, Options.To, Options.bUseFrom, Options.Type, Options.Delay, Options.Space, Options.Duration);
	else
		SetRelativeLocation(RestLocation);
}

void UKishiShowableWidgetComponent::Hide_Implementation(const FKishiShowableOptions &Options)
{
	if (bTraveling)
		FinishTravel();
	if (UUserWidget *Hosted = GetShowableWidget())
		IShowable::Execute_Hide(Hosted, WithoutTravel(Options));
	if (!Options.To.IsNearlyZero())
	{
		IAnimatable::Execute_Animate(this, Options.From, Options.To, Options.bUseFrom, Options.Type, Options.Delay, Options.Space, Options.Duration);
		bHideAfterTravel = true;
	}
	else if (!GetShowableWidget())
		SetVisibility(false, true);
}

bool UKishiShowableWidgetComponent::IsShown_Implementation() const
{
	const UUserWidget *Hosted = GetShowableWidget();
	return IsVisible() && (!Hosted || IShowable::Execute_IsShown(Hosted));
}

bool UKishiShowableWidgetComponent::IsLoading_Implementation() const
{
	const UUserWidget *Hosted = GetShowableWidget();
	return Hosted && IShowable::Execute_IsLoading(Hosted);
}

void UKishiShowableWidgetComponent::Animate_Implementation(FVector From, FVector To, bool bUseFrom, EKishiAnimationType Type, float Delay, EKishiAnimationSpace AnimationSpace, float Duration)
{
	if (bTraveling)
		FinishTravel();
	TravelFrom = bUseFrom ? RestLocation + From : GetRelativeLocation();
	TravelTo = RestLocation + To;
	TravelElapsed = 0.0f;
	TravelDelay = FMath::Max(Delay, 0.0f);
	TravelDuration = FMath::Max(Duration, 0.0f);
	bEaseTravel = Type == EKishiAnimationType::Ease || Type == EKishiAnimationType::Move;
	bTraveling = true;
	SetRelativeLocation(TravelFrom);
	if (TravelDelay <= 0.0f && TravelDuration <= 0.0f)
	{
		FinishTravel();
		return;
	}
	SetComponentTickEnabled(true);
}

void UKishiShowableWidgetComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction)
{
	if (bTraveling)
	{
		float Step = FMath::Max(DeltaTime, 0.0f);
		if (TravelDelay > 0.0f)
		{
			const float Used = FMath::Min(TravelDelay, Step);
			TravelDelay -= Used;
			Step -= Used;
		}
		if (TravelDelay <= 0.0f)
		{
			TravelElapsed = FMath::Min(TravelElapsed + Step, TravelDuration);
			const float Linear = TravelDuration > 0.0f ? TravelElapsed / TravelDuration : 1.0f;
			const float Progress = bEaseTravel ? FMath::InterpEaseInOut(0.0f, 1.0f, Linear, 2.0f) : Linear;
			SetRelativeLocation(FMath::Lerp(TravelFrom, TravelTo, Progress));
			if (Linear >= 1.0f)
				FinishTravel();
		}
	}
	// The widget component stops ticking while its widget is hidden; keep ticking while travelling.
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bTraveling)
		SetComponentTickEnabled(true);
}

void UKishiShowableWidgetComponent::FinishTravel()
{
	if (!bTraveling)
		return;
	bTraveling = false;
	SetRelativeLocation(TravelTo);
	if (bHideAfterTravel)
	{
		bHideAfterTravel = false;
		SetVisibility(false, true);
	}
	IAnimatable::Execute_HandleAnimationEnded(this);
}

void UKishiShowableWidgetComponent::Skip_Implementation()
{
	if (UUserWidget *Hosted = GetShowableWidget())
		if (IAnimatable::Execute_IsAnimating(Hosted))
			IAnimatable::Execute_Skip(Hosted);
	FinishTravel();
}

bool UKishiShowableWidgetComponent::IsAnimating_Implementation() const
{
	const UUserWidget *Hosted = GetShowableWidget();
	return bTraveling || (Hosted && IAnimatable::Execute_IsAnimating(Hosted));
}

void UKishiShowableWidgetComponent::HandleAnimationEnded_Implementation()
{
	OnAnimationEnded.Broadcast();
}

ULayeredSprite *UKishiShowableWidgetComponent::GetSprite_Implementation() const
{
	UUserWidget *Hosted = GetUserWidgetObject();
	return IsValid(Hosted) && Hosted->GetClass()->ImplementsInterface(ULayeredSpriteHandler::StaticClass()) ? ILayeredSpriteHandler::Execute_GetSprite(Hosted) : nullptr;
}

void UKishiShowableWidgetComponent::SetSprite_Implementation(ULayeredSprite *Sprite)
{
	UUserWidget *Hosted = GetUserWidgetObject();
	if (IsValid(Hosted) && Hosted->GetClass()->ImplementsInterface(ULayeredSpriteHandler::StaticClass()))
		ILayeredSpriteHandler::Execute_SetSprite(Hosted, Sprite);
	else
		UE_LOG(LogTemp, Error, TEXT("%s: SetSprite needs a widget showable that implements ILayeredSpriteHandler; %s does not."), *GetName(), *GetNameSafe(Hosted));
}

bool UKishiShowableWidgetComponent::GetLayerDisplay_Implementation(FName LayerName) const
{
	UUserWidget *Hosted = GetUserWidgetObject();
	return IsValid(Hosted) && Hosted->GetClass()->ImplementsInterface(ULayeredSpriteHandler::StaticClass()) && ILayeredSpriteHandler::Execute_GetLayerDisplay(Hosted, LayerName);
}

void UKishiShowableWidgetComponent::SetLayerDisplay_Implementation(FName LayerName, bool Value)
{
	UUserWidget *Hosted = GetUserWidgetObject();
	if (IsValid(Hosted) && Hosted->GetClass()->ImplementsInterface(ULayeredSpriteHandler::StaticClass()))
		ILayeredSpriteHandler::Execute_SetLayerDisplay(Hosted, LayerName, Value);
	else
		UE_LOG(LogTemp, Error, TEXT("%s: SetLayerDisplay needs a widget showable that implements ILayeredSpriteHandler; %s does not."), *GetName(), *GetNameSafe(Hosted));
}

void UKishiShowableWidgetComponent::OnSpeakerViseme_Implementation(EMouthViseme Viseme, float TimeOffset)
{
	UUserWidget *Hosted = GetUserWidgetObject();
	if (IsValid(Hosted) && Hosted->GetClass()->ImplementsInterface(ULayeredSpriteHandler::StaticClass()))
		ILayeredSpriteHandler::Execute_OnSpeakerViseme(Hosted, Viseme, TimeOffset);
}
