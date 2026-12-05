#include "Managers/Show/KishiRpyShowManagerComponent.h"

#include "Managers/Show/KishiShowableLayer.h"
#include "Showables/KishiShowableWidgetComponent.h"

// Show manager tracing. Filter the Output Log on "[VNShow]".
#define VNSHOW_LOG(Format, ...) UE_LOG(LogTemp, Log, TEXT("[VNShow] %s: " Format), *GetName(), ##__VA_ARGS__)

UKishiRpyShowManagerComponent::UKishiRpyShowManagerComponent()
{
	DefaultWorldShowableClass = UKishiShowableWidgetComponent::StaticClass();
}

UKishiShowableLayer *UKishiRpyShowManagerComponent::GetLayer()
{
	if (!ShowableLayer)
	{
		ShowableLayer = NewObject<UKishiShowableLayer>(this, TEXT("ShowLayer"));
		ShowableLayer->Initialize(this, nullptr);
	}
	ShowableLayer->SetStage(this, StageSize);
	ShowableLayer->Placement = EKishiShowablePlacement::BottomCenter;
	ShowableLayer->bFitToCanvas = bFitShowablesToStage;
	ShowableLayer->TargetSize = ShowTargetSize;
	return ShowableLayer;
}

void UKishiRpyShowManagerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (ShowableLayer)
		GetLayer()->Tick();
}

void UKishiRpyShowManagerComponent::SetShowManagerState_Implementation(const FRpyShowManagerState &State)
{
	VNSHOW_LOG("SetShowManagerState with %d images.", State.imageStates.Num());
	const FRpyShowManagerState Saved = State;
	UKishiShowableLayer *ShowLayer = GetLayer();
	ShowLayer->Reset();
	ShowState.imageStates.Reset();
	TGuardValue<bool> Restoring(ShowLayer->bRestoringState, true);
	URpyShowManagerLibrary::SetShowManagerState_Default(this, Saved);
}

ERpyInstructionResult UKishiRpyShowManagerComponent::Show_Implementation(FRpyImage Image, FRpySceneOptions Options)
{
	VNSHOW_LOG("Show tag='%s' asset=%s on the stage", *Image.tag.ToString(), *Image.asset.ToString());
	URpyShowManagerLibrary::RecordShownImage(ShowState, Image, Options);
	const ERpyInstructionResult Result = GetLayer()->Show(Image, Options, ResolveShowableClass(Image));
	OnShowRequested(Image, Options);
	return Result;
}

ERpyInstructionResult UKishiRpyShowManagerComponent::Hide_Implementation(FName Tag, FRpySceneOptions Options)
{
	const FName StateTag = URpyShowManagerLibrary::RecordHiddenImage(ShowState, Tag);
	if (StateTag.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: hide '%s' ignored, no image with that tag is shown."), *GetName(), *Tag.ToString());
		return ERpyInstructionResult::Continue;
	}
	OnHideRequested(Tag, Options);
	return GetLayer()->Hide(StateTag, Options);
}

void UKishiRpyShowManagerComponent::OnSkipRequested_Implementation()
{
	if (ShowableLayer)
		ShowableLayer->Skip();
}

void UKishiRpyShowManagerComponent::Reset_Implementation()
{
	if (ShowableLayer)
		ShowableLayer->Reset();
	ShowState.imageStates.Reset();
	OnManagerReset();
}

void UKishiRpyShowManagerComponent::OnDialogueViseme_Implementation(FName Name, EMouthViseme Viseme, float TimeOffset)
{
	OnManagerViseme(Name, Viseme, TimeOffset);
	URpyShowManagerLibrary::ForwardSpeakerViseme(FindShowable(Name), Viseme, TimeOffset);
}

UObject *UKishiRpyShowManagerComponent::FindShowable(FName Tag) const
{
	return ShowableLayer ? ShowableLayer->FindShowable(Tag) : nullptr;
}

bool UKishiRpyShowManagerComponent::RemoveShowable(FName Tag)
{
	return GetLayer()->RemoveShowable(Tag);
}

TSubclassOf<UObject> UKishiRpyShowManagerComponent::ResolveShowableClass_Implementation(const FRpyImage &Image) const
{
	for (const FName Key : {Image.tag, Image.name})
		if (const TSubclassOf<AActor> *ActorClass = Key.IsNone() ? nullptr : ImageActorClasses.Find(Key))
			if (*ActorClass)
				return ActorClass->Get();
	const UObject *Asset = Image.LoadAsset();
	if (!Asset)
		return nullptr;
	if (TSubclassOf<UObject> WorldClass = URpyShowManagerLibrary::ResolveShowableClass(Asset, EKishiShowableSpace::World, ShowableClassOverrides))
		return WorldClass;
	return DefaultWorldShowableClass;
}

#undef VNSHOW_LOG
