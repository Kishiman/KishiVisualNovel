#include "Showables/KishiLayeredSpriteWidgetBase.h"
#include "Showables/KishiSpriteWidget.h"

#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/PanelWidget.h"
#include "Animation/Transitions/RpyMoveTransition.h"
#include "Engine/World.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "PaperSprite.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

// Temporary transition and visibility tracing. Filter the Output Log on "[VNShow]".
#define VNSHOW_LOG(Format, ...) UE_LOG(LogTemp, Log, TEXT("[VNShow] %s: " Format), *GetName(), ##__VA_ARGS__)

TSharedRef<SWidget> UKishiLayeredSpriteWidgetBase::RebuildWidget()
{
	// A widget made with NewObject (Construct Object from Class) is not initialized yet, and without a
	// player context Initialize skips NativeOnInitialized, so set up the layers here as well.
	Initialize();
	if (!LayerWidgetClass)
	{
		LayerWidgetClass = UKishiSpriteWidget::StaticClass();
	}
	EnsureCanvas();
	if (Layers.Num() == 0 && IsValid(LayeredSprite))
	{
		LoadLayers();
	}
	return Super::RebuildWidget();
}

void UKishiLayeredSpriteWidgetBase::EnsureCanvas()
{
	// Built on demand, so layers loaded before the first layout pass are not lost.
	if (!Canvas && WidgetTree)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Canvas"));
		if (!WidgetTree->RootWidget)
		{
			WidgetTree->RootWidget = Canvas;
		}
	}
}

void UKishiLayeredSpriteWidgetBase::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!LayerWidgetClass)
	{
		LayerWidgetClass = UKishiSpriteWidget::StaticClass();
	}
	LoadLayers();
}

void UKishiLayeredSpriteWidgetBase::Show_Implementation(const FKishiShowableOptions &Options)
{
	VNSHOW_LOG("layered show attributes='%s' (active='%s') firstShow=%d shown=%d useFrom=%d type=%s", *Options.Attributes, *ActiveAttributes,
						 bHasShownAttributes ? 0 : 1, IShowable::Execute_IsShown(this) ? 1 : 0, Options.bUseFrom ? 1 : 0, *UEnum::GetValueAsString(Options.Type));
	if (!bHasShownAttributes)
	{
		if (!Options.Attributes.IsEmpty())
		{
			ApplyAttributeSelection(Options.Attributes, Options, false);
		}
		ActiveAttributes = Options.Attributes;
		bHasShownAttributes = true;
		UKishiShowableWidget::Show_Implementation(Options);
		return;
	}

	// A move animates the whole sprite, so its layers are swapped at once below and travel with it.
	if (Options.Attributes != ActiveAttributes && IsValid(LayeredSprite) && IShowable::Execute_IsShown(this) && !Options.bUseFrom)
	{
		TArray<FName> NamesToShow;
		TArray<FName> NamesToHide;
		TArray<FName> NamesToDisplay;
		TArray<FName> NamesToHideForAttribute;
		if (!Options.Attributes.IsEmpty())
		{
			LayeredSprite->FindNamesByAttribute(Options.Attributes, NamesToDisplay, NamesToHideForAttribute);
		}
		for (const FSpriteLayer &Layer : LayeredSprite->layers)
		{
			bool bShouldDisplay = Layer.displayed;
			if (!Options.Attributes.IsEmpty())
			{
				if (NamesToDisplay.Contains(Layer.name))
					bShouldDisplay = true;
				else if (NamesToHideForAttribute.Contains(Layer.name))
					bShouldDisplay = false;
			}
			const bool *bWasDisplayed = LayerDisplay.Find(Layer.name);
			if (bWasDisplayed && *bWasDisplayed != bShouldDisplay)
			{
				(bShouldDisplay ? NamesToShow : NamesToHide).Add(Layer.name);
			}
		}

		// A fade reads as one image replacement when both sides change.
		// Other effects can be applied to the individual layers in parallel.
		const bool bWholeImageTransition = NamesToShow.Num() > 0 && NamesToHide.Num() > 0 &&
																			 Options.Type == EKishiAnimationType::Fade;
		if (bWholeImageTransition)
		{
			// Finish any active outer animation before arming the swap callback.
			if (IAnimatable::Execute_IsAnimating(this))
			{
				IAnimatable::Execute_Skip(this);
			}
			VNSHOW_LOG("layered show: whole-image swap, hiding then showing '%s'", *Options.Attributes);
			PendingAttributeOptions = Options;
			PendingAttributeOptions.Duration = Options.Duration * 0.5f;
			bWaitingForAttributeSwap = true;
			FKishiShowableOptions HideOptions = PendingAttributeOptions;
			HideOptions.Attributes = ActiveAttributes;
			UKishiShowableWidget::Hide_Implementation(HideOptions);
			return;
		}

		VNSHOW_LOG("layered show: animating %d layers in and %d out", NamesToShow.Num(), NamesToHide.Num());
		ApplyAttributeSelection(Options.Attributes, Options, true);
		ActiveAttributes = Options.Attributes;
		return;
	}

	if (Options.Attributes != ActiveAttributes)
	{
		ApplyAttributeSelection(Options.Attributes, Options, false);
		ActiveAttributes = Options.Attributes;
	}
	UKishiShowableWidget::Show_Implementation(Options);
}

void UKishiLayeredSpriteWidgetBase::HandleAnimationEnded_Implementation()
{
	if (bWaitingForAttributeSwap)
	{
		bWaitingForAttributeSwap = false;
		VNSHOW_LOG("layered show: swap midpoint, showing '%s'", *PendingAttributeOptions.Attributes);
		ApplyAttributeSelection(PendingAttributeOptions.Attributes, PendingAttributeOptions, false);
		ActiveAttributes = PendingAttributeOptions.Attributes;
		bAwaitingAttributeShowCompletion = true;

		FKishiShowableOptions ShowOptions = PendingAttributeOptions;
		ShowOptions.Delay = 0.0f;
		UKishiShowableWidget::Show_Implementation(ShowOptions);
		return;
	}
	if (bAwaitingAttributeShowCompletion)
	{
		bAwaitingAttributeShowCompletion = false;
	}
	UKishiShowableWidget::HandleAnimationEnded_Implementation();
}

void UKishiLayeredSpriteWidgetBase::ApplyAttributeSelection(const FString &Attributes, const FKishiShowableOptions &Options, bool bAnimate)
{
	if (!IsValid(LayeredSprite))
		return;

	TArray<FName> NamesToDisplay;
	TArray<FName> NamesToHide;
	if (!Attributes.IsEmpty())
	{
		LayeredSprite->FindNamesByAttribute(Attributes, NamesToDisplay, NamesToHide);
	}
	for (const FSpriteLayer &Layer : LayeredSprite->layers)
	{
		bool bShouldDisplay = Layer.displayed;
		if (!Attributes.IsEmpty())
		{
			if (NamesToDisplay.Contains(Layer.name))
				bShouldDisplay = true;
			else if (NamesToHide.Contains(Layer.name))
				bShouldDisplay = false;
		}
		const bool *bWasDisplayed = LayerDisplay.Find(Layer.name);
		if (!bWasDisplayed || *bWasDisplayed != bShouldDisplay)
		{
			SetLayerShown(Layer.name, bShouldDisplay, Options, bAnimate);
		}
	}
}

void UKishiLayeredSpriteWidgetBase::SetLayerShown(FName LayerName, bool bShown, const FKishiShowableOptions &Options, bool bAnimate)
{
	LayerDisplay.Add(LayerName, bShown);
	UUserWidget **LayerWidget = Layers.Find(LayerName);
	VNSHOW_LOG("layer '%s' %s %s (widget=%s)", *LayerName.ToString(), bShown ? TEXT("shown") : TEXT("hidden"),
						 bAnimate ? TEXT("animated") : TEXT("instantly"), LayerWidget ? *GetNameSafe(*LayerWidget) : TEXT("None"));
	if (!LayerWidget || !IsValid(*LayerWidget))
		return;
	if (!bAnimate || !(*LayerWidget)->GetClass()->ImplementsInterface(UShowable::StaticClass()))
	{
		(*LayerWidget)->SetRenderOpacity(bShown ? 1.0f : 0.0f);
		(*LayerWidget)->SetVisibility(bShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		return;
	}
	if (bShown)
	{
		(*LayerWidget)->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		IShowable::Execute_Show(*LayerWidget, Options);
	}
	else
	{
		IShowable::Execute_Hide(*LayerWidget, Options);
	}
}

void UKishiLayeredSpriteWidgetBase::NativeTick(const FGeometry &MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	SuperTick(InDeltaTime);
}

bool UKishiLayeredSpriteWidgetBase::SetShowableAsset_Implementation(UObject *Asset, FVector2D TargetSize)
{
	ULayeredSprite *NewSprite = Cast<ULayeredSprite>(Asset);
	if (!NewSprite)
	{
		UE_LOG(LogTemp, Error, TEXT("%s: cannot display %s; a layered sprite widget shows layered sprites."), *GetName(), *GetNameSafe(Asset));
		return false;
	}
	ILayeredSpriteHandler::Execute_SetSprite(this, NewSprite);
	return true;
}

ULayeredSprite *UKishiLayeredSpriteWidgetBase::GetSprite_Implementation() const
{
	return LayeredSprite;
}

void UKishiLayeredSpriteWidgetBase::SetSprite_Implementation(ULayeredSprite *Sprite)
{
	SetLayeredSprite(Sprite);
}

bool UKishiLayeredSpriteWidgetBase::GetLayerDisplay_Implementation(FName LayerName) const
{
	const bool *bDisplayed = LayerDisplay.Find(LayerName);
	return bDisplayed ? *bDisplayed : false;
}

void UKishiLayeredSpriteWidgetBase::SetLayerDisplay_Implementation(FName LayerName, bool bValue)
{
	SetLayerDisplayInternal(LayerName, bValue, FRpySceneOptions(), 0.0f, false);
}

void UKishiLayeredSpriteWidgetBase::SetLayeredSprite(ULayeredSprite *Sprite)
{
	if (LayeredSprite == Sprite)
	{
		return;
	}

	LayeredSprite = Sprite;
	ActiveAttributes.Reset();
	bHasShownAttributes = false;
	LayerDisplay.Reset();
	if (LayeredSprite)
	{
		for (const FSpriteLayer &Layer : LayeredSprite->layers)
		{
			LayerDisplay.Add(Layer.name, Layer.displayed);
		}
	}
	LoadLayers();
}

void UKishiLayeredSpriteWidgetBase::LoadLayers()
{
	ClearLayers();
	if (!WidgetTree)
	{
		// Not initialized yet; RebuildWidget loads the layers.
		return;
	}
	EnsureCanvas();
	if (!IsValid(LayeredSprite) || !IsValid(Canvas))
	{
		if (IsValid(LayeredSprite))
			UE_LOG(LogTemp, Error, TEXT("%s: cannot load the layers of %s, there is no Canvas."), *GetName(), *LayeredSprite->GetName());
		return;
	}

	for (int32 Index = 0; Index < LayeredSprite->layers.Num(); ++Index)
	{
		const FSpriteLayer &Layer = LayeredSprite->layers[Index];
		const bool *bExistingDisplay = LayerDisplay.Find(Layer.name);
		if (!bExistingDisplay)
		{
			LayerDisplay.Add(Layer.name, Layer.displayed);
		}

		UUserWidget *LayerWidget = AddLayer(Layer.name, Layer.sprite, Index, Layer.offset);
		if (LayerWidget)
		{
			const bool *bDisplayed = LayerDisplay.Find(Layer.name);
			const bool bShouldDisplay = bDisplayed ? *bDisplayed : Layer.displayed;
			LayerWidget->SetRenderOpacity(bShouldDisplay ? 1.0f : 0.0f);
			LayerWidget->SetVisibility(bShouldDisplay ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
		// Temporary show lifecycle tracing. Filter the Output Log on "[VNShow]".
		UE_LOG(LogTemp, Log, TEXT("[VNShow] %s: layer '%s' sprite=%s offset=%s displayed=%d widget=%s"), *GetName(), *Layer.name.ToString(),
					 *GetNameSafe(Layer.sprite), *Layer.offset.ToString(), LayerDisplay.FindRef(Layer.name) ? 1 : 0, *GetNameSafe(LayerWidget));
	}
}

void UKishiLayeredSpriteWidgetBase::ClearLayers()
{
	for (TPair<FName, UUserWidget *> &Layer : Layers)
	{
		if (IsValid(Layer.Value))
		{
			Layer.Value->RemoveFromParent();
		}
	}
	Layers.Reset();
}

UUserWidget *UKishiLayeredSpriteWidgetBase::AddLayer(FName Name, UPaperSprite *Sprite, int32 ZOrder, FVector2D Position)
{
	if (UUserWidget **Existing = Layers.Find(Name))
	{
		return *Existing;
	}
	if (!IsValid(Canvas) || !LayerWidgetClass)
	{
		return nullptr;
	}

	UUserWidget *LayerWidget = CreateWidget<UUserWidget>(this, LayerWidgetClass);
	if (!LayerWidget)
	{
		return nullptr;
	}

	InitializeLayerWidget(LayerWidget, Name, Sprite, MatchSize);
	UCanvasPanelSlot *CanvasSlot = Cast<UCanvasPanelSlot>(Canvas->AddChild(LayerWidget));
	if (!CanvasSlot)
	{
		LayerWidget->RemoveFromParent();
		return nullptr;
	}

	// Size each layer to its image at its offset, so the canvas, and the whole sprite, take the size of its layers.
	CanvasSlot->SetAnchors(FAnchors(0.0f, 0.0f));
	CanvasSlot->SetAutoSize(true);
	CanvasSlot->SetPosition(Position);
	CanvasSlot->SetZOrder(ZOrder);
	LayerWidget->SetRenderOpacity(0.0f);
	LayerWidget->SetVisibility(ESlateVisibility::Collapsed);
	Layers.Add(Name, LayerWidget);
	return LayerWidget;
}

void UKishiLayeredSpriteWidgetBase::ShowLayer(FName LayerName, const FRpySceneOptions &SceneOptions, float Delay)
{
	SetLayerDisplayInternal(LayerName, true, SceneOptions, Delay, true);
}

void UKishiLayeredSpriteWidgetBase::HideLayer(FName LayerName, const FRpySceneOptions &SceneOptions, float Delay)
{
	SetLayerDisplayInternal(LayerName, false, SceneOptions, Delay, true);
}

void UKishiLayeredSpriteWidgetBase::SetLayerDisplayInternal(FName LayerName, bool bValue, const FRpySceneOptions &SceneOptions, float Delay, bool bPlayTransition)
{
	LayerDisplay.Add(LayerName, bValue);
	UUserWidget **LayerWidget = Layers.Find(LayerName);
	if (LayerWidget && IsValid(*LayerWidget))
	{
		(*LayerWidget)->SetVisibility(bValue || bPlayTransition ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		const bool bTransitionStarted = bPlayTransition && PlayKishiWidgetTransition(*LayerWidget, bValue, SceneOptions, Delay);
		if (!bTransitionStarted)
		{
			(*LayerWidget)->SetRenderOpacity(bValue ? 1.0f : 0.0f);
		}
		OnLayerDisplayChanged(*LayerWidget, bValue, SceneOptions, Delay);
	}
}

bool UKishiLayeredSpriteWidgetBase::PlayKishiWidgetTransition(UUserWidget *LayerWidget, bool bShow, const FRpySceneOptions &SceneOptions, float Delay) const
{
	if (!IsValid(LayerWidget))
	{
		return false;
	}

	UFunction *PlayTransitionFunction = LayerWidget->FindFunction(FName(TEXT("PlayTransition")));
	if (!PlayTransitionFunction)
	{
		return false;
	}

	FStructOnScope Parameters(PlayTransitionFunction);
	if (FStructProperty *SceneOptionsProperty = FindFProperty<FStructProperty>(PlayTransitionFunction, TEXT("sceneOptions")))
	{
		if (SceneOptionsProperty->Struct == FRpySceneOptions::StaticStruct())
		{
			SceneOptionsProperty->CopyCompleteValue(SceneOptionsProperty->ContainerPtrToValuePtr<void>(Parameters.GetStructMemory()), &SceneOptions);
		}
	}
	if (FProperty *PlayModeProperty = FindFProperty<FProperty>(PlayTransitionFunction, TEXT("PlayMode")))
	{
		if (FEnumProperty *EnumProperty = CastField<FEnumProperty>(PlayModeProperty))
		{
			EnumProperty->GetUnderlyingProperty()->SetIntPropertyValue(EnumProperty->ContainerPtrToValuePtr<void>(Parameters.GetStructMemory()), static_cast<int64>(bShow ? 0 : 1));
		}
		else if (FNumericProperty *NumericProperty = CastField<FNumericProperty>(PlayModeProperty))
		{
			NumericProperty->SetIntPropertyValue(NumericProperty->ContainerPtrToValuePtr<void>(Parameters.GetStructMemory()), static_cast<int64>(bShow ? 0 : 1));
		}
	}
	if (FFloatProperty *DelayProperty = FindFProperty<FFloatProperty>(PlayTransitionFunction, TEXT("Delay")))
	{
		DelayProperty->SetPropertyValue_InContainer(Parameters.GetStructMemory(), Delay);
	}
	LayerWidget->ProcessEvent(PlayTransitionFunction, Parameters.GetStructMemory());
	return true;
}

void UKishiLayeredSpriteWidgetBase::DisplayLayersByAttribute(const FString &Attribute, TArray<FName> &NamesToShow, TArray<FName> &NamesToHide)
{
	NamesToShow.Reset();
	NamesToHide.Reset();
	if (!IsValid(LayeredSprite))
	{
		return;
	}

	TArray<FName> MatchingNames;
	TArray<FName> InvertedNames;
	LayeredSprite->FindNamesByAttribute(Attribute, MatchingNames, InvertedNames);
	for (const FSpriteLayer &Layer : LayeredSprite->layers)
	{
		const bool bDisplayed = ILayeredSpriteHandler::Execute_GetLayerDisplay(this, Layer.name);
		if (MatchingNames.Contains(Layer.name) && !bDisplayed)
		{
			NamesToShow.Add(Layer.name);
		}
		else if (InvertedNames.Contains(Layer.name) && bDisplayed)
		{
			NamesToHide.Add(Layer.name);
		}
	}
}

void UKishiLayeredSpriteWidgetBase::UpdateVisemeLayer(EMouthViseme Viseme, float TimeOffset)
{
	if (!IsValid(LayeredSprite))
	{
		return;
	}

	TArray<FSpriteLayer> VisemeLayers;
	LayeredSprite->FindLayersByGroup(LayeredSprite->visemeGroupName, VisemeLayers);
	if (VisemeLayers.Num() == 0)
	{
		return;
	}

	for (const FSpriteLayer &Layer : VisemeLayers)
	{
		if (ILayeredSpriteHandler::Execute_GetLayerDisplay(this, Layer.name))
		{
			NeutralVisemeLayer = Layer.name;
			break;
		}
	}

	if (Viseme == EMouthViseme::Neutral)
	{
		// A short pause keeps the current mouth shape; only a long enough silence closes it.
		if (TimeOffset >= VisemeNeutralOffset)
		{
			ResetNeutralVisemeLayer();
		}
		return;
	}

	UPaperSprite *const *VisemeSprite = LayeredSprite->visemeMap.Find(Viseme);
	UUserWidget **LayerWidget = Layers.Find(NeutralVisemeLayer);
	if (VisemeSprite && IsValid(*VisemeSprite) && LayerWidget && IsValid(*LayerWidget))
	{
		SetLayerWidgetSprite(*LayerWidget, *VisemeSprite);
	}
}

void UKishiLayeredSpriteWidgetBase::ResetNeutralVisemeLayer()
{
	if (!IsValid(LayeredSprite))
	{
		return;
	}

	TArray<FSpriteLayer> VisemeLayers;
	LayeredSprite->FindLayersByGroup(LayeredSprite->visemeGroupName, VisemeLayers);
	for (const FSpriteLayer &Layer : VisemeLayers)
	{
		UUserWidget **LayerWidget = Layers.Find(Layer.name);
		if (LayerWidget && IsValid(*LayerWidget))
		{
			SetLayerWidgetSprite(*LayerWidget, Layer.sprite);
		}
	}
}

void UKishiLayeredSpriteWidgetBase::TransitionLayers(const FRpySceneOptions &SceneOptions)
{
	TArray<FName> NamesToShow;
	TArray<FName> NamesToHide;
	DisplayLayersByAttribute(SceneOptions.attribute, NamesToShow, NamesToHide);
	if (SceneOptions.with == ERPYTransitionType::NONE)
	{
		HideShowTransition(SceneOptions, NamesToShow, NamesToHide);
	}
	else
	{
		SyncTransition(SceneOptions, NamesToShow, NamesToHide);
	}
}

void UKishiLayeredSpriteWidgetBase::HideShowTransition(const FRpySceneOptions &SceneOptions, const TArray<FName> &NamesToShow, const TArray<FName> &NamesToHide)
{
	for (const FName &Name : NamesToHide)
	{
		HideLayer(Name, SceneOptions);
	}
	for (const FName &Name : NamesToShow)
	{
		ShowLayer(Name, SceneOptions);
	}
}

void UKishiLayeredSpriteWidgetBase::SyncTransition(const FRpySceneOptions &SceneOptions, const TArray<FName> &NamesToShow, const TArray<FName> &NamesToHide)
{
	FRpySceneOptions LayerOptions = SceneOptions;
	if (SceneOptions.with == ERPYTransitionType::MOVE || SceneOptions.with == ERPYTransitionType::EASE || SceneOptions.with == ERPYTransitionType::WALK)
	{
		LayerOptions = PlayMove(SceneOptions);
	}
	HideShowTransition(LayerOptions, NamesToShow, NamesToHide);
}

void UKishiLayeredSpriteWidgetBase::StartMove(FVector2D MoveTo, float Speed, EInterpolationMethod Method)
{
	const FVector2D Start = RenderTransform.Translation;
	const float Duration = Speed == 0.0f ? 100.0f : 1.0f / Speed;
	UClass *TransitionClass = nullptr;
	switch (Method)
	{
	case EInterpolationMethod::Constant:
		TransitionClass = URpyMoveTransition::StaticClass();
		break;
	case EInterpolationMethod::Ease:
		TransitionClass = URpyMoveEaseTransition::StaticClass();
		break;
	default:
		ActiveTranslateTransition = nullptr;
		break;
	}

	if (TransitionClass)
	{
		ActiveTranslateTransition = NewObject<URpyTransitionBase>(this, TransitionClass);
		ActiveTranslateTransition->Start2D(this, Start, MoveTo, Duration);
	}
}

void UKishiLayeredSpriteWidgetBase::SuperTick(float DeltaSeconds)
{
	if (IsValid(ActiveTranslateTransition) && ActiveTranslateTransition->TickTransition(DeltaSeconds))
	{
		ActiveTranslateTransition = nullptr;
	}
}

FRpySceneOptions UKishiLayeredSpriteWidgetBase::PlayMove(const FRpySceneOptions &SceneOptions)
{
	FRpySceneOptions Result = SceneOptions;
	EInterpolationMethod Method = EInterpolationMethod::None;
	switch (SceneOptions.with)
	{
	case ERPYTransitionType::EASE:
		Method = EInterpolationMethod::Ease;
		Result.with = ERPYTransitionType::NONE;
		break;
	case ERPYTransitionType::BLUR:
	case ERPYTransitionType::FADE:
	case ERPYTransitionType::MOVE:
	case ERPYTransitionType::WALK:
	case ERPYTransitionType::SHAKE:
	case ERPYTransitionType::WIPE:
	case ERPYTransitionType::ZOOM:
		Method = EInterpolationMethod::Constant;
		if (SceneOptions.with == ERPYTransitionType::MOVE || SceneOptions.with == ERPYTransitionType::WALK)
		{
			Result.with = ERPYTransitionType::NONE;
		}
		break;
	case ERPYTransitionType::NONE:
	case ERPYTransitionType::LEVEL_SEQUENCE:
	default:
		break;
	}

	const FVector2D LocalPosition(SceneOptions.position.X, SceneOptions.position.Y);
	const FVector2D ViewportSize = UWidgetLayoutLibrary::GetViewportSize(this);
	StartMove(LocalPosition * ViewportSize, SceneOptions.transitionTime == 0.0f ? 100.0f : 1.0f / SceneOptions.transitionTime, Method);
	Result.position = FVector::ZeroVector;
	return Result;
}

UPanelWidget *UKishiLayeredSpriteWidgetBase::GetPanelWidget() const
{
	return Cast<UPanelWidget>(GetParent());
}

void UKishiLayeredSpriteWidgetBase::InitializeLayerWidget_Implementation(UUserWidget *LayerWidget, FName LayerName, UPaperSprite *Sprite, FVector2D TargetSize)
{
	if (!IsValid(LayerWidget))
	{
		return;
	}
	if (FNameProperty *NameProperty = FindFProperty<FNameProperty>(LayerWidget->GetClass(), TEXT("Name")))
	{
		NameProperty->SetPropertyValue_InContainer(LayerWidget, LayerName);
	}
	SetLayerWidgetSprite(LayerWidget, Sprite);
	if (FStructProperty *SizeProperty = FindFProperty<FStructProperty>(LayerWidget->GetClass(), TEXT("MaxSize")))
	{
		if (SizeProperty->Struct == TBaseStructure<FVector2D>::Get())
		{
			SizeProperty->CopyCompleteValue(SizeProperty->ContainerPtrToValuePtr<void>(LayerWidget), &TargetSize);
		}
	}
}

void UKishiLayeredSpriteWidgetBase::SetLayerWidgetSprite(UUserWidget *LayerWidget, UPaperSprite *Sprite) const
{
	if (!IsValid(LayerWidget))
	{
		return;
	}
	UFunction *SetSpriteFunction = LayerWidget->FindFunction(FName(TEXT("SetSprite")));
	if (!SetSpriteFunction)
	{
		SetSpriteFunction = LayerWidget->FindFunction(FName(TEXT("Set Sprite")));
	}
	if (!SetSpriteFunction)
	{
		return;
	}

	FStructOnScope Parameters(SetSpriteFunction);
	// WGT_Sprite names the parameter Sprite; UKishiSpriteWidget names it InSprite.
	FObjectPropertyBase *SpriteProperty = FindFProperty<FObjectPropertyBase>(SetSpriteFunction, TEXT("Sprite"));
	if (!SpriteProperty)
	{
		SpriteProperty = FindFProperty<FObjectPropertyBase>(SetSpriteFunction, TEXT("InSprite"));
	}
	if (SpriteProperty)
	{
		SpriteProperty->SetObjectPropertyValue_InContainer(Parameters.GetStructMemory(), Sprite);
	}
	// Reflection zero-fills parameters and ignores C++ default arguments, so pass every sizing parameter explicitly.
	const FVector2D TargetSize = MatchSize;
	if (FStructProperty *SizeProperty = FindFProperty<FStructProperty>(SetSpriteFunction, TEXT("TargetSize")))
	{
		if (SizeProperty->Struct == TBaseStructure<FVector2D>::Get())
		{
			SizeProperty->CopyCompleteValue(SizeProperty->ContainerPtrToValuePtr<void>(Parameters.GetStructMemory()), &TargetSize);
		}
	}
	if (FEnumProperty *MethodProperty = FindFProperty<FEnumProperty>(SetSpriteFunction, TEXT("ScalingMethod")))
	{
		MethodProperty->GetUnderlyingProperty()->SetIntPropertyValue(MethodProperty->ContainerPtrToValuePtr<void>(Parameters.GetStructMemory()), static_cast<int64>(EScalingMethod::Fit));
	}
	LayerWidget->ProcessEvent(SetSpriteFunction, Parameters.GetStructMemory());
}
