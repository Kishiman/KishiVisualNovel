#include "World/SimAnchorActor.h"

USimAnchorComponent::USimAnchorComponent(const FObjectInitializer &ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	ArrowColor = FColor(255, 160, 0);
	ArrowLength = 60.f;
	SetHiddenInGame(true);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
}

ASimAnchorActor::ASimAnchorActor()
{
	Anchor = CreateDefaultSubobject<USimAnchorComponent>(TEXT("Anchor"));
	RootComponent = Anchor;
}
