#include "World/RpyShowAnchorComponent.h"

URpyShowAnchorComponent::URpyShowAnchorComponent(const FObjectInitializer &ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	ArrowColor = FColor(0, 200, 255);
	ArrowLength = 60.0f;
	SetHiddenInGame(true);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
}
