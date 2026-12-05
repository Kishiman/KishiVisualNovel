#include "Managers/Scene/KishiRpySceneManagerComponent.h"

#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Managers/Show/KishiShowableLayer.h"
#include "Managers/Show/RpyShowManager.h"
#include "Showables/KishiShowableWidgetComponent.h"

// Scene tracing. Filter the Output Log on "[VNScene]".
#define VNSCENE_LOG(Format, ...) UE_LOG(LogTemp, Log, TEXT("[VNScene] %s: " Format), *GetName(), ##__VA_ARGS__)

UKishiRpySceneManagerComponent::UKishiRpySceneManagerComponent()
{
	DefaultWorldShowableClass = UKishiShowableWidgetComponent::StaticClass();
}

UKishiShowableLayer *UKishiRpySceneManagerComponent::GetLayer()
{
	if (!ShowableLayer)
	{
		ShowableLayer = NewObject<UKishiShowableLayer>(this, TEXT("SceneLayer"));
		ShowableLayer->Initialize(this, nullptr);
	}
	ShowableLayer->SetStage(this, StageSize);
	ShowableLayer->Placement = EKishiShowablePlacement::Fill;
	ShowableLayer->TargetSize = SceneTargetSize;
	return ShowableLayer;
}

void UKishiRpySceneManagerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (ShowableLayer)
		GetLayer()->Tick();
}

void UKishiRpySceneManagerComponent::SetSceneManagerState_Implementation(const FRpySceneManagerState &State)
{
	UKishiShowableLayer *SceneLayer = GetLayer();
	SceneLayer->Reset();
	TGuardValue<bool> Restoring(SceneLayer->bRestoringState, true);
	URpySceneManagerLibrary::SetSceneManagerState_Default(this, State);
}

ERpyInstructionResult UKishiRpySceneManagerComponent::Scene_Implementation(FRpyImage Image, FRpySceneOptions Options)
{
	VNSCENE_LOG("scene tag='%s' asset=%s on the stage", *Image.tag.ToString(), *Image.asset.ToString());
	SceneState.rpyImage = Image;
	SceneState.options = Options;
	// Anchor and camera transition first: "scene _" with a transition still moves the camera.
	ApplySceneCameraTransition(Options);
	ERpyInstructionResult Result = ERpyInstructionResult::Continue;
	if (Image.asset.IsNull())
	{
		// "scene _" clears the background, with its transition.
		Result = GetLayer()->ClearBackground(Options);
	}
	else if (ULevelSequence *Sequence = Cast<ULevelSequence>(Image.LoadAsset()))
	{
		// A level sequence image replaces any transition sequence started above, and keeps the background.
		Result = PlaySceneSequence(Sequence, FindSceneCamera()) ? ERpyInstructionResult::Continue : ERpyInstructionResult::Failed;
	}
	else
	{
		Result = GetLayer()->ReplaceBackground(Image, Options, ResolveShowableClass(Image));
	}
	OnSceneRequested(Image, Options);
	return Result;
}

void UKishiRpySceneManagerComponent::OnSkipRequested_Implementation()
{
	if (ShowableLayer)
		ShowableLayer->Skip();
}

void UKishiRpySceneManagerComponent::Reset_Implementation()
{
	StopSceneSequence();
	if (bRestoreCameraOnReset)
		URpySceneManagerLibrary::RestoreAnchoredCamera(AnchoredCamera);
	else
		AnchoredCamera = FRpyAnchoredCamera();
	if (ShowableLayer)
		ShowableLayer->Reset();
	SceneState = FRpySceneManagerState();
	OnManagerReset();
}

AActor *UKishiRpySceneManagerComponent::FindSceneCamera_Implementation() const
{
	return FindViewTarget();
}

USceneComponent *UKishiRpySceneManagerComponent::FindSceneAnchor_Implementation(FName Layer) const
{
	return URpySceneManagerLibrary::FindSceneAnchor(this, Layer, AnchorClass);
}

TSubclassOf<UObject> UKishiRpySceneManagerComponent::ResolveShowableClass_Implementation(const FRpyImage &Image) const
{
	const UObject *Asset = Image.LoadAsset();
	if (!Asset)
		return nullptr;
	if (TSubclassOf<UObject> WorldClass = URpyShowManagerLibrary::ResolveShowableClass(Asset, EKishiShowableSpace::World, ShowableClassOverrides))
		return WorldClass;
	return DefaultWorldShowableClass;
}

bool UKishiRpySceneManagerComponent::PlaySceneSequence(ULevelSequence *Sequence, AActor *Camera)
{
	StopSceneSequence();
	return URpySceneManagerLibrary::PlayCameraSequence(this, Sequence, Camera, CameraBindingTag, ActiveLevelSequencePlayer, ActiveLevelSequenceActor);
}

void UKishiRpySceneManagerComponent::StopSceneSequence()
{
	URpySceneManagerLibrary::StopCameraSequence(ActiveLevelSequencePlayer, ActiveLevelSequenceActor);
	ActiveLevelSequencePlayer = nullptr;
	ActiveLevelSequenceActor = nullptr;
}

void UKishiRpySceneManagerComponent::ApplySceneCameraTransition(const FRpySceneOptions &Options)
{
	ULevelSequence *Sequence = URpySceneManagerLibrary::GetTransitionSequence(Options);
	USceneComponent *Anchor = FindSceneAnchor(Options.layer);
	if (!Anchor && !Sequence)
		return;
	// Stop the previous sequence before reading the view target, so its camera cuts do not decide which camera moves.
	if (Sequence)
		StopSceneSequence();
	AActor *Camera = FindSceneCamera();
	if (!IsValid(Camera))
		UE_LOG(LogTemp, Error, TEXT("%s: no active camera for scene layer '%s' / transition '%s'."), *GetName(), *Options.layer.ToString(), *Options.transition.name.ToString());
	if (Anchor)
		URpySceneManagerLibrary::AttachAnchoredCamera(AnchoredCamera, Camera, Anchor);
	if (Sequence)
		PlaySceneSequence(Sequence, Camera);
}

#undef VNSCENE_LOG
