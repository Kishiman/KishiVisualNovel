#include "Player/KishiRpyManagerComponentBase.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Managers/Scene/RpySceneManager.h"

UKishiRpyManagerComponentBase::UKishiRpyManagerComponentBase()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UKishiRpyManagerComponentBase::BeginPlay()
{
	Super::BeginPlay();
	const FVector Scale = GetComponentScale();
	if (FMath::Abs(Scale.X) < KINDA_SMALL_NUMBER || FMath::Abs(Scale.Y) < KINDA_SMALL_NUMBER || FMath::Abs(Scale.Z) < KINDA_SMALL_NUMBER)
	{
		UE_LOG(LogTemp, Error, TEXT("%s on %s: the stage's world scale is %s, so everything shown on it is flattened and invisible. Set the component's Scale to 1, 1, 1 and size the stage with Stage Size."),
			   *GetName(), *GetNameSafe(GetOwner()), *Scale.ToCompactString());
	}
	else if (!Scale.Equals(FVector::OneVector, 0.01f))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s on %s: the stage's world scale is %s; showables are placed for a scale of 1. Size the stage with Stage Size instead."),
			   *GetName(), *GetNameSafe(GetOwner()), *Scale.ToCompactString());
	}
}

void UKishiRpyManagerComponentBase::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
#if ENABLE_DRAW_DEBUG
	if (bDrawStage && GetWorld())
	{
		const FTransform Transform = GetComponentTransform();
		const float HalfWidth = StageSize.X * 0.5f;
		const FVector Corners[4] = {
			Transform.TransformPosition(FVector(0.0f, -HalfWidth, 0.0f)),
			Transform.TransformPosition(FVector(0.0f, HalfWidth, 0.0f)),
			Transform.TransformPosition(FVector(0.0f, HalfWidth, StageSize.Y)),
			Transform.TransformPosition(FVector(0.0f, -HalfWidth, StageSize.Y))};
		for (int32 Index = 0; Index < 4; ++Index)
			DrawDebugLine(GetWorld(), Corners[Index], Corners[(Index + 1) % 4], FColor::Cyan, false, -1.0f, 0, 1.0f);
		// The side the stage is seen from.
		DrawDebugDirectionalArrow(GetWorld(), GetComponentLocation(), Transform.TransformPosition(FVector(50.0f, 0.0f, 0.0f)), 20.0f, FColor::Cyan, false, -1.0f, 0, 1.0f);
	}
#endif
}

AActor *UKishiRpyManagerComponentBase::FindViewTarget() const
{
	APlayerController *PlayerController = nullptr;
	if (const APawn *Pawn = Cast<APawn>(GetOwner()))
		PlayerController = Cast<APlayerController>(Pawn->GetController());
	return URpySceneManagerLibrary::FindSceneCamera(this, PlayerController);
}
