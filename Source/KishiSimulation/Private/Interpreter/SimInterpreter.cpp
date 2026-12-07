#include "Interpreter/SimInterpreter.h"

void USimInterpreterLibrary::HandleSimEvent_Default(const TScriptInterface<ISimInterpreter> &Target, const FSimEvent &Event)
{
	UObject *Interpreter = Target.GetObject();
	if (!Interpreter)
	{
		return;
	}
	UObject *Subjects = ISimInterpreter::Execute_GetSubjectManager(Interpreter).GetObject();
	UObject *Objects = ISimInterpreter::Execute_GetObjectManager(Interpreter).GetObject();
	UObject *Conversations = ISimInterpreter::Execute_GetConversationManager(Interpreter).GetObject();
	if (!Subjects || !Objects || !Conversations)
	{
		UE_LOG(LogTemp, Error, TEXT("%s is missing a simulation manager"), *Interpreter->GetName());
		return;
	}

	switch (Event.Type)
	{
	case ESimEventType::Placed:
		ISimSubjectManager::Execute_HandleSubjectPlaced(Subjects, Event.Subject, Event.Id);
		break;
	case ESimEventType::MoveStarted:
		ISimSubjectManager::Execute_HandleSubjectMove(Subjects, Event.Subject, Event.From, Event.Id, Event.Seconds);
		break;
	case ESimEventType::ObjectiveStarted:
	case ESimEventType::ObjectiveResumed:
		ISimSubjectManager::Execute_HandleObjectiveChanged(Subjects, Event.Subject, Event.Id);
		break;
	case ESimEventType::InjectAccepted:
	case ESimEventType::InjectResisted:
	case ESimEventType::InjectIgnored:
		ISimSubjectManager::Execute_OnInjectResolved(Subjects, Event.Subject, Event.Id, Event.Type);
		break;
	case ESimEventType::PossessionChanged:
		ISimObjectManager::Execute_HandlePossessionChanged(Objects, Event.Id, Event.Subject, Event.From);
		break;
	case ESimEventType::ObjectStateChanged:
		ISimObjectManager::Execute_HandleObjectStateChanged(Objects, Event.Id, Event.From);
		break;
	case ESimEventType::ConversationOpened:
		ISimConversationManager::Execute_HandleConversationOpened(Conversations, Event.Id, Event.Seconds);
		break;
	case ESimEventType::ConversationClosed:
		ISimConversationManager::Execute_HandleConversationClosed(Conversations, Event.Id, Event.From);
		break;
	default:
		break;
	}

	ISimInterpreter::Execute_OnSimEvent(Interpreter, Event);
	if (Event.Type == ESimEventType::CaseEnded)
	{
		ISimInterpreter::Execute_OnCaseEnded(Interpreter, Event.Id);
	}
}
