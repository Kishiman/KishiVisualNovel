#include "World/RpyShowAnchor.h"

#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

namespace
{
	USceneComponent *GetAnchorComponent(UObject *Anchor)
	{
		if (USceneComponent *Component = IRpyShowAnchor::Execute_GetShowAnchorComponent(Anchor))
			return Component;
		if (USceneComponent *Self = Cast<USceneComponent>(Anchor))
			return Self;
		const AActor *Actor = Cast<AActor>(Anchor);
		return Actor ? Actor->GetRootComponent() : nullptr;
	}
}

USceneComponent *URpyShowAnchorLibrary::FindShowAnchor(const UObject *WorldContextObject, FName Name)
{
	UWorld *World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (!World || Name.IsNone())
		return nullptr;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor *Actor = *It;
		if (Actor->GetClass()->ImplementsInterface(URpyShowAnchor::StaticClass()) && IRpyShowAnchor::Execute_GetShowAnchorName(Actor) == Name)
			if (USceneComponent *Component = GetAnchorComponent(Actor))
				return Component;
		for (UActorComponent *Component : Actor->GetComponents())
			if (IsValid(Component) && Component->GetClass()->ImplementsInterface(URpyShowAnchor::StaticClass()) && IRpyShowAnchor::Execute_GetShowAnchorName(Component) == Name)
				if (USceneComponent *AnchorComponent = GetAnchorComponent(Component))
					return AnchorComponent;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
		if (It->ActorHasTag(Name) && It->GetRootComponent())
			return It->GetRootComponent();
	UE_LOG(LogTemp, Warning, TEXT("%s: no show anchor named '%s'. Add a VN Show Anchor Component with that Anchor Name to an actor in the level, or tag an actor '%s'."),
		   *GetNameSafe(WorldContextObject), *Name.ToString(), *Name.ToString());
	return nullptr;
}
