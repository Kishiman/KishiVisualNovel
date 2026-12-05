#include "Showables/KishiShowableCharacterComponent.h"

#include "AIController.h"
#include "GameFramework/Pawn.h"
#include "Navigation/PathFollowingComponent.h"
#include "Showables/LayeredSprite.h"

UKishiShowableCharacterComponent::UKishiShowableCharacterComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

APawn *UKishiShowableCharacterComponent::GetPawn() const
{
	return Cast<APawn>(GetOwner());
}

AAIController *UKishiShowableCharacterComponent::GetAIController(bool bSpawnIfMissing) const
{
	APawn *Pawn = GetPawn();
	if (!Pawn)
		return nullptr;
	// A pawn spawned by a show manager has no controller unless its Auto Possess AI includes spawned pawns.
	if (!Pawn->GetController() && bSpawnIfMissing)
		Pawn->SpawnDefaultController();
	return Cast<AAIController>(Pawn->GetController());
}

void UKishiShowableCharacterComponent::Teleport(const FVector &Location, const FRotator &Rotation) const
{
	AActor *Owner = GetOwner();
	if (!Owner)
		return;
	Owner->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	if (APawn *Pawn = GetPawn())
		if (AController *Controller = Pawn->GetController())
			Controller->SetControlRotation(Rotation);
}

bool UKishiShowableCharacterComponent::SetShowableAsset_Implementation(UObject *Asset, FVector2D TargetSize)
{
	ShowableAsset = Asset;
	OnCharacterAsset(Asset);
	return true;
}

ULayeredSprite *UKishiShowableCharacterComponent::GetSprite_Implementation() const
{
	return Cast<ULayeredSprite>(ShowableAsset);
}

void UKishiShowableCharacterComponent::Show_Implementation(const FKishiShowableOptions &Options)
{
	AActor *Owner = GetOwner();
	if (!Owner)
		return;
	// The show manager has already stood the pawn at its new place. A motion still running ends where the pawn is.
	const FRotator PreviousRotation = bHasRest ? RestRotation : Owner->GetActorRotation();
	EndMotion(false);
	RestLocation = Owner->GetActorLocation();
	RestRotation = Owner->GetActorRotation();
	bHasRest = true;
	bHidden = false;
	Owner->SetActorHiddenInGame(false);
	if (!Options.Attributes.IsEmpty())
		OnCharacterAttributes(Options.Attributes);
	OnCharacterShown(true, Options);
	const bool bMoves = Options.Type == EKishiAnimationType::Walk || Options.Type == EKishiAnimationType::Move || Options.Type == EKishiAnimationType::Ease;
	if (bMoves && Options.bUseFrom && !Options.From.IsNearlyZero())
	{
		// Back to where it came from, facing as it did, then walk or glide to the new place.
		Teleport(RestLocation + Options.From, PreviousRotation);
		IAnimatable::Execute_Animate(this, Options.From, Options.To, true, Options.Type, Options.Delay, Options.Space, Options.Duration);
	}
}

void UKishiShowableCharacterComponent::Hide_Implementation(const FKishiShowableOptions &Options)
{
	AActor *Owner = GetOwner();
	if (!Owner)
		return;
	EndMotion(true);
	bHidden = true;
	OnCharacterShown(false, Options);
	const bool bMoves = Options.Type == EKishiAnimationType::Walk || Options.Type == EKishiAnimationType::Move || Options.Type == EKishiAnimationType::Ease;
	if (bMoves && !Options.To.IsNearlyZero())
	{
		IAnimatable::Execute_Animate(this, Options.From, Options.To, Options.bUseFrom, Options.Type, Options.Delay, Options.Space, Options.Duration);
		bHideAfterMotion = true;
	}
	else if (Options.Duration <= 0.0f)
	{
		Owner->SetActorHiddenInGame(true);
	}
	// Otherwise the pawn stays in view while its hide transition plays, for OnCharacterShown to animate, and the show manager removes it when it ends.
}

bool UKishiShowableCharacterComponent::IsShown_Implementation() const
{
	const AActor *Owner = GetOwner();
	return Owner && !bHidden && !Owner->IsHidden();
}

void UKishiShowableCharacterComponent::Animate_Implementation(FVector From, FVector To, bool bUseFrom, EKishiAnimationType Type, float Delay, EKishiAnimationSpace AnimationSpace, float Duration)
{
	AActor *Owner = GetOwner();
	if (!Owner)
		return;
	EndMotion(false);
	if (!bHasRest)
	{
		RestLocation = Owner->GetActorLocation();
		RestRotation = Owner->GetActorRotation();
		bHasRest = true;
	}
	const FVector Start = bUseFrom ? RestLocation + From : Owner->GetActorLocation();
	if (bUseFrom)
		Teleport(Start, Owner->GetActorRotation());
	TargetLocation = RestLocation + To;
	if (Type == EKishiAnimationType::Walk)
		BeginWalk();
	else
		BeginGlide(Start, TargetLocation, Delay, Duration, Type == EKishiAnimationType::Ease || Type == EKishiAnimationType::Move);
}

void UKishiShowableCharacterComponent::BeginWalk()
{
	APawn *Pawn = GetPawn();
	AAIController *Controller = GetAIController(true);
	if (!Pawn || !Controller)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s on %s: walking needs a pawn with an AI controller (set its AI Controller Class, and do not possess it with a player); it cuts to its place instead."),
			   *GetName(), *GetNameSafe(GetOwner()));
		Teleport(TargetLocation, GetOwner() ? GetOwner()->GetActorRotation() : RestRotation);
		BeginTurn();
		return;
	}
	const EPathFollowingRequestResult::Type Result = Controller->MoveToLocation(TargetLocation, AcceptanceRadius, false, true, true, false);
	if (Result == EPathFollowingRequestResult::Failed)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s on %s: no path on the navigation mesh from %s to %s; it cuts to its place instead. Cover both with a Nav Mesh Bounds Volume."),
			   *GetName(), *Pawn->GetName(), *Pawn->GetActorLocation().ToCompactString(), *TargetLocation.ToCompactString());
		Teleport(TargetLocation, Pawn->GetActorRotation());
		BeginTurn();
		return;
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		BeginTurn();
		return;
	}
	Motion = EMotion::Walk;
	MotionElapsed = 0.0f;
	SetComponentTickEnabled(true);
	OnCharacterWalk(false, TargetLocation);
}

void UKishiShowableCharacterComponent::BeginGlide(const FVector &From, const FVector &To, float Delay, float Duration, bool bEase)
{
	GlideFrom = From;
	TargetLocation = To;
	MotionElapsed = 0.0f;
	MotionDelay = FMath::Max(Delay, 0.0f);
	MotionDuration = FMath::Max(Duration, 0.0f);
	bEaseGlide = bEase;
	Motion = EMotion::Glide;
	SetComponentTickEnabled(true);
}

void UKishiShowableCharacterComponent::BeginTurn()
{
	Motion = EMotion::Turn;
	SetComponentTickEnabled(true);
}

void UKishiShowableCharacterComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor *Owner = GetOwner();
	if (!Owner || Motion == EMotion::None)
	{
		SetComponentTickEnabled(false);
		return;
	}
	switch (Motion)
	{
	case EMotion::Walk:
	{
		MotionElapsed += DeltaTime;
		AAIController *Controller = GetAIController(false);
		if (!Controller || Controller->GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			OnCharacterWalk(true, TargetLocation);
			BeginTurn();
		}
		else if (MotionElapsed >= WalkTimeout)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s on %s: still walking after %.0f seconds; it cuts to its place instead."), *GetName(), *Owner->GetName(), WalkTimeout);
			Controller->StopMovement();
			Teleport(TargetLocation, Owner->GetActorRotation());
			OnCharacterWalk(true, TargetLocation);
			BeginTurn();
		}
		break;
	}
	case EMotion::Glide:
	{
		float Step = DeltaTime;
		if (MotionDelay > 0.0f)
		{
			const float Used = FMath::Min(MotionDelay, Step);
			MotionDelay -= Used;
			Step -= Used;
			if (MotionDelay > 0.0f)
				break;
		}
		MotionElapsed = FMath::Min(MotionElapsed + Step, MotionDuration);
		const float Linear = MotionDuration > 0.0f ? MotionElapsed / MotionDuration : 1.0f;
		const float Progress = bEaseGlide ? FMath::InterpEaseInOut(0.0f, 1.0f, Linear, 2.0f) : Linear;
		Owner->SetActorLocation(FMath::Lerp(GlideFrom, TargetLocation, Progress), false, nullptr, ETeleportType::TeleportPhysics);
		if (Linear >= 1.0f)
		{
			if (bHideAfterMotion)
				EndMotion(true);
			else
				BeginTurn();
		}
		break;
	}
	case EMotion::Turn:
	{
		const FRotator Current = Owner->GetActorRotation();
		const FRotator Next = FMath::RInterpConstantTo(Current, RestRotation, DeltaTime, TurnRate);
		Owner->SetActorRotation(Next);
		if (APawn *Pawn = GetPawn())
			if (AController *Controller = Pawn->GetController())
				Controller->SetControlRotation(Next);
		if (Next.Equals(RestRotation, 0.5f))
			EndMotion(true);
		break;
	}
	default:
		break;
	}
}

void UKishiShowableCharacterComponent::EndMotion(bool bAtTarget)
{
	const EMotion Was = Motion;
	if (Was == EMotion::None)
		return;
	Motion = EMotion::None;
	SetComponentTickEnabled(false);
	if (Was == EMotion::Walk)
		if (AAIController *Controller = GetAIController(false))
			Controller->StopMovement();
	if (bAtTarget)
	{
		if (Was == EMotion::Walk || Was == EMotion::Glide)
			Teleport(TargetLocation, bHideAfterMotion ? GetOwner()->GetActorRotation() : RestRotation);
		else
			Teleport(GetOwner()->GetActorLocation(), RestRotation);
		if (bHideAfterMotion)
			GetOwner()->SetActorHiddenInGame(true);
	}
	bHideAfterMotion = false;
	IAnimatable::Execute_HandleAnimationEnded(this);
}

void UKishiShowableCharacterComponent::Skip_Implementation()
{
	EndMotion(true);
}
