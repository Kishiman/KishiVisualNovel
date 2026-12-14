#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Components/SceneComponent.h"

#include "Interaction/InteractableComponent.h"
#include "InteractingComponent.generated.h"

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent), BlueprintType, Blueprintable)
class KISHIVISUALNOVEL_API UInteractingComponent : public USceneComponent
{
  GENERATED_BODY()

public:
  UInteractingComponent();

  UPROPERTY(BlueprintAssignable)
  FOnInteractionEnd OnInteractionEnd;

  UPROPERTY(BlueprintAssignable)
  FOnInteractionStart OnInteractionStart;

  UPROPERTY(BlueprintReadOnly, Category = "Interaction")
  UInteractableComponent *FocusedInteractable;

  UPROPERTY(BlueprintReadOnly, Category = "Interaction")
  TArray<UInteractableComponent *> NearbyInteractables;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
  bool bScanNearbyInteractables = true;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
  float FocusDistance = 200.f;

  /** Aim at the models' triangles rather than their simple collision, which small or flat models may lack. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
  bool bTraceComplex = false;

  /** While the player's mouse cursor shows, aim at what is under it rather than at the middle of the view: for a seat at a desk. */
  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
  bool bAimWithCursor = false;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
  float NearbyRadius = 150.f;

  UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
  TSet<FName> InteractionFlags = {FName("Default")};

  UPROPERTY(BlueprintReadOnly, Category = "Interaction")
  TMap<FName, UInteractableComponent *> interactablePerFlag;

  // Call manually if needed
  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void ScanInteractableActors();

  UFUNCTION(BlueprintCallable, Category = "Interaction")
  UInteractableComponent *CallInteractOnInteractable(FName ActionName);

  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void HandleInteractionEnded(UInteractingComponent *interactingComponent, UInteractableComponent *interactedComponent);

  UFUNCTION(BlueprintCallable, Category = "Interaction")
  void CallEndInteractionOnInteractable() const;

protected:
  // State
  UPROPERTY(BlueprintReadOnly)
  bool bIsInteracting = false;

  void SetFocusedInteractable(UInteractableComponent *NewFocusedInteractable);

  virtual void BeginPlay() override;

  // Ticks automatically
  virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction *ThisTickFunction) override;
};

UCLASS()
class KISHIVISUALNOVEL_API UInteractableActorLibrary : public UBlueprintFunctionLibrary
{
  GENERATED_BODY()
public:
protected:
private:
};