#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Session/SimSession.h"
#include "UObject/Interface.h"

#include "SimInterpreter.generated.h"

class AActor;

// How a simulation reaches the world. The session decides what happens and sends events; the interpreter passes them to the managers,
// which only display them. Nothing here can hold up the simulation.

UINTERFACE(BlueprintType)
class KISHISIMULATION_API USimSubjectManager : public UInterface
{
	GENERATED_BODY()
};

/** Shows the subjects. */
class KISHISIMULATION_API ISimSubjectManager
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimSubjectManager|Required", meta = (ToolTip = "Required: put a subject at a location at once. None removes them from the map. Sent for every subject when a run starts."))
	void HandleSubjectPlaced(FName Subject, FName Location);
	virtual void HandleSubjectPlaced_Implementation(FName Subject, FName Location) { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimSubjectManager::HandleSubjectPlaced")); }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimSubjectManager|Required", meta = (ToolTip = "Required: walk a subject between two linked locations in this many simulated seconds. Follow USimSession::GetSubjectMove, so the walk keeps up at any speed."))
	void HandleSubjectMove(FName Subject, FName From, FName To, int32 Seconds);
	virtual void HandleSubjectMove_Implementation(FName Subject, FName From, FName To, int32 Seconds) { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimSubjectManager::HandleSubjectMove")); }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimSubjectManager|Required", meta = (ToolTip = "Required: show what a subject is doing now."))
	void HandleObjectiveChanged(FName Subject, FName Objective);
	virtual void HandleObjectiveChanged_Implementation(FName Subject, FName Objective) { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimSubjectManager::HandleObjectiveChanged")); }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimSubjectManager|Required", meta = (ToolTip = "Required: return the actor that shows a subject, or none."))
	AActor *GetSubjectActor(FName Subject) const;
	virtual AActor *GetSubjectActor_Implementation(FName Subject) const { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimSubjectManager::GetSubjectActor")); return nullptr; }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimSubjectManager|Hooks", meta = (ToolTip = "Optional: respond when a keyword was accepted, resisted or ignored. The default does nothing."))
	void OnInjectResolved(FName Subject, FName Keyword, ESimEventType Result);
	virtual void OnInjectResolved_Implementation(FName Subject, FName Keyword, ESimEventType Result) {}
};

UINTERFACE(BlueprintType)
class KISHISIMULATION_API USimObjectManager : public UInterface
{
	GENERATED_BODY()
};

/** Shows the objects. */
class KISHISIMULATION_API ISimObjectManager
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimObjectManager|Required", meta = (ToolTip = "Required: give an object to a subject, or put it at a location if the subject is None. Sent for every object when a run starts."))
	void HandlePossessionChanged(FName Object, FName Subject, FName Location);
	virtual void HandlePossessionChanged_Implementation(FName Object, FName Subject, FName Location) { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimObjectManager::HandlePossessionChanged")); }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimObjectManager|Required", meta = (ToolTip = "Required: show the new state of an object."))
	void HandleObjectStateChanged(FName Object, FName State);
	virtual void HandleObjectStateChanged_Implementation(FName Object, FName State) { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimObjectManager::HandleObjectStateChanged")); }
};

UINTERFACE(BlueprintType)
class KISHISIMULATION_API USimConversationManager : public UInterface
{
	GENERATED_BODY()
};

/** Shows the conversations. */
class KISHISIMULATION_API ISimConversationManager
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimConversationManager|Required", meta = (ToolTip = "Required: show that a conversation is open. It closes by itself after this many simulated seconds."))
	void HandleConversationOpened(FName Conversation, int32 Seconds);
	virtual void HandleConversationOpened_Implementation(FName Conversation, int32 Seconds) { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimConversationManager::HandleConversationOpened")); }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimConversationManager|Required", meta = (ToolTip = "Required: stop showing a conversation."))
	void HandleConversationClosed(FName Conversation, FName Outcome);
	virtual void HandleConversationClosed_Implementation(FName Conversation, FName Outcome) { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimConversationManager::HandleConversationClosed")); }
};

UINTERFACE(BlueprintType)
class KISHISIMULATION_API USimInterpreter : public UInterface
{
	GENERATED_BODY()
};

/** Connects a session to the managers that show it. */
class KISHISIMULATION_API ISimInterpreter
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimInterpreter|Required", meta = (ToolTip = "Required: store the session, and pass its OnEvent to the managers, as USimInterpreterLibrary::HandleSimEvent_Default does."))
	void SetSession(USimSession *InSession);
	virtual void SetSession_Implementation(USimSession *InSession) { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimInterpreter::SetSession")); }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimInterpreter|Required", meta = (ToolTip = "Required: return the current session."))
	USimSession *GetSession() const;
	virtual USimSession *GetSession_Implementation() const { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimInterpreter::GetSession")); return nullptr; }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimInterpreter|Required", meta = (ToolTip = "Required: return the subject manager."))
	TScriptInterface<ISimSubjectManager> GetSubjectManager() const;
	virtual TScriptInterface<ISimSubjectManager> GetSubjectManager_Implementation() const { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimInterpreter::GetSubjectManager")); return {}; }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimInterpreter|Required", meta = (ToolTip = "Required: return the object manager."))
	TScriptInterface<ISimObjectManager> GetObjectManager() const;
	virtual TScriptInterface<ISimObjectManager> GetObjectManager_Implementation() const { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimInterpreter::GetObjectManager")); return {}; }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimInterpreter|Required", meta = (ToolTip = "Required: return the conversation manager."))
	TScriptInterface<ISimConversationManager> GetConversationManager() const;
	virtual TScriptInterface<ISimConversationManager> GetConversationManager_Implementation() const { UE_LOG(LogTemp, Error, TEXT("Required Blueprint implementation missing: ISimInterpreter::GetConversationManager")); return {}; }

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimInterpreter|Hooks", meta = (ToolTip = "Optional: respond to any event, after the managers. The default does nothing."))
	void OnSimEvent(const FSimEvent &Event);
	virtual void OnSimEvent_Implementation(const FSimEvent &Event) {}

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "ISimInterpreter|Hooks", meta = (ToolTip = "Optional: respond when the run reaches an ending. The default does nothing."))
	void OnCaseEnded(FName Ending);
	virtual void OnCaseEnded_Implementation(FName Ending) {}
};

UCLASS()
class KISHISIMULATION_API USimInterpreterLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Sim Interpreter Library", meta = (DefaultToSelf = "Target", ToolTip = "Pass a session event to the manager that shows it, then to the interpreter's hooks."))
	static void HandleSimEvent_Default(const TScriptInterface<ISimInterpreter> &Target, const FSimEvent &Event);
};
