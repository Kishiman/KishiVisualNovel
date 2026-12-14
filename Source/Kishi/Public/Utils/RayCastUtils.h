#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RaycastUtils.generated.h"

/**
 * Utility library for line and sphere traces to detect interactable actors.
 * Works with any actor implementing a custom interface (e.g., IInterfaceClass).
 */
UCLASS()
class KISHI_API URaycastUtils : public UBlueprintFunctionLibrary
{
  GENERATED_BODY()

public:
  /** Simple line trace from the camera or any start location, returning first interactable actor hit. */
  UFUNCTION(BlueprintCallable, Category = "Raycast|Interaction")
  static AActor *RaycastForInterface(
      UObject *WorldContextObject,
      FVector Start,
      FVector End,
      TSubclassOf<UInterface> InterfaceClass,
      FHitResult &OutHit,
      ECollisionChannel TraceChannel = ECC_Visibility,
      bool bDrawDebug = false,
      float DebugDuration = 2.0f);

  /**
   * Simple line trace from the camera or any start location, returning first actor hit with a component. bTraceComplex hits the models'
   * triangles rather than their simple collision, which small or flat models may lack.
   */
  UFUNCTION(BlueprintCallable, Category = "Raycast|Interaction")
  static UActorComponent *RaycastForComponent(
      UObject *WorldContextObject,
      FVector Start,
      FVector End,
      TSubclassOf<UActorComponent> ComponentClass,
      FHitResult &OutHit,
      ECollisionChannel TraceChannel = ECC_Visibility,
      bool bDrawDebug = false,
      float DebugDuration = 2.0f,
      bool bTraceComplex = false);

  /** Sphere trace for interactable actors within a radius (useful for area-based interaction). */
  UFUNCTION(BlueprintCallable, Category = "Raycast|Interaction")
  static TArray<AActor *> SphereTraceForInterfaces(
      UObject *WorldContextObject,
      FVector Start,
      FVector End,
      float Radius,
      TSubclassOf<UInterface> InterfaceClass,
      TArray<FHitResult> &OutHits,
      ECollisionChannel TraceChannel = ECC_Visibility,
      bool bDrawDebug = false,
      float DebugDuration = 2.0f);

  UFUNCTION(BlueprintCallable, Category = "Raycast|Interaction")
  static TArray<UActorComponent *> SphereTraceForComponents(
      UObject *WorldContextObject,
      FVector Start,
      FVector End,
      float Radius,
      TSubclassOf<UActorComponent> ComponentClass,
      TArray<FHitResult> &OutHits,
      ECollisionChannel TraceChannel = ECC_Visibility,
      bool bDrawDebug = false,
      float DebugDuration = 2.0f);

  /** Utility: get the trace start and end based on a player's camera direction. */
  UFUNCTION(BlueprintPure, Category = "Raycast|Helpers")
  static void GetPlayerViewTrace(UObject *WorldContextObject, float TraceDistance, FVector &OutStart, FVector &OutEnd);

  /** Utility: the trace start and end under the first player's mouse cursor. False when the cursor isn't shown or isn't over the viewport. */
  UFUNCTION(BlueprintPure, Category = "Raycast|Helpers")
  static bool GetPlayerCursorTrace(UObject *WorldContextObject, float TraceDistance, FVector &OutStart, FVector &OutEnd);

  UFUNCTION(BlueprintPure, Category = "Raycast|Helpers")
  static AActor *RaycastForInterfaceFromPlayer(UObject *WorldContextObject,
                                               float TraceDistance,
                                               TSubclassOf<UInterface> InterfaceClass,
                                               FHitResult &OutHit,
                                               ECollisionChannel TraceChannel = ECC_Visibility,
                                               bool bDrawDebug = false,
                                               float DebugDuration = 2.0f);

  UFUNCTION(BlueprintPure, Category = "Raycast|Helpers")
  static UActorComponent *RaycastForComponentFromPlayer(UObject *WorldContextObject,
                                                        float TraceDistance,
                                                        TSubclassOf<UActorComponent> ComponentClass,
                                                        FHitResult &OutHit,
                                                        ECollisionChannel TraceChannel = ECC_Visibility,
                                                        bool bDrawDebug = false,
                                                        float DebugDuration = 2.0f,
                                                        bool bTraceComplex = false);

  UFUNCTION(BlueprintPure, Category = "Raycast|Helpers")
  static TArray<AActor *> SphereTraceForInterfacesFromPlayer(UObject *WorldContextObject,
                                                             float Radius,
                                                             TSubclassOf<UInterface> InterfaceClass,
                                                             TArray<FHitResult> &OutHits,
                                                             ECollisionChannel TraceChannel = ECC_Visibility,
                                                             bool bDrawDebug = false,
                                                             float DebugDuration = 2.0f);

  UFUNCTION(BlueprintPure, Category = "Raycast|Helpers")
  static TArray<UActorComponent *> SphereTraceForComponentsFromPlayer(UObject *WorldContextObject,
                                                                      float Radius,
                                                                      TSubclassOf<UActorComponent> ComponentClass,
                                                                      TArray<FHitResult> &OutHits,
                                                                      ECollisionChannel TraceChannel = ECC_Visibility,
                                                                      bool bDrawDebug = false,
                                                                      float DebugDuration = 2.0f);
};
