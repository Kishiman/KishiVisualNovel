#include "Session/SimSession.h"

#include "Case/SimCaseAsset.h"
#include "KishiSimulation.h"

namespace
{
	/** Trait values are sums, so one that should be exactly at a limit can be slightly off. */
	constexpr float TraitTolerance = 0.001f;
}

FString FSimEvent::ToString() const
{
	FString Text = FString::Printf(TEXT("%02d:%02d:%02d %s"), Time / 3600, Time / 60 % 60, Time % 60, *StaticEnum<ESimEventType>()->GetNameStringByValue(static_cast<int64>(Type)));
	const auto Add = [&Text](const TCHAR *Label, const FString &FieldText) { Text += FString::Printf(TEXT(" %s=%s"), Label, *FieldText); };
	if (!Subject.IsNone())
	{
		Add(TEXT("subject"), Subject.ToString());
	}
	Add(TEXT("id"), Id.ToString());
	if (!From.IsNone())
	{
		Add(TEXT("from"), From.ToString());
	}
	if (!Value.IsEmpty())
	{
		Add(TEXT("value"), Value);
	}
	if (Seconds > 0)
	{
		Add(TEXT("seconds"), FString::FromInt(Seconds));
	}
	return Text;
}

void USimSession::Start(const USimCaseAsset *CaseAsset, const TArray<FName> &InEarlierFlags)
{
	if (!CaseAsset || CaseAsset->Data.Subjects.Num() == 0)
	{
		UE_LOG(LogKishiSimulation, Error, TEXT("Can't start the simulation: the case asset %s is missing or was never imported"), *GetNameSafe(CaseAsset));
		return;
	}
	StartCase(CaseAsset->Data, InEarlierFlags);
}

void USimSession::StartCase(const FSimCase &InCase, const TArray<FName> &InEarlierFlags)
{
	EarlierFlags = InEarlierFlags;
	Inputs.Reset();
	if (&InCase != &Case)
	{
		Case = InCase;
	}
	bStarted = true;
	++Run;
	Clock = 0;
	TimeLeftOver = 0.f;
	Ending = NAME_None;
	Focused = NAME_None;
	Environment = Case.Environment;
	Conversations.Reset();
	Injects.Reset();
	Flags.Reset();
	Log.Reset();

	Subjects.Reset();
	for (const FSimSubject &Subject : Case.Subjects)
	{
		FSubjectState &State = Subjects.AddDefaulted_GetRef();
		State.Location = Subject.StartLocation;
		State.Rules.SetNum(Subject.Interruptions.Num());
		for (const auto &Pair : Subject.Traits)
		{
			State.Traits.Add(Pair.Key, Case.GetStartingTrait(Subject.Id, Pair.Key, EarlierFlags));
		}
		AddEvent(ESimEventType::Placed, Subject.Id, Subject.StartLocation);
	}

	Objects.Reset();
	for (const FSimObject &Object : Case.Objects)
	{
		FObjectState &State = Objects.AddDefaulted_GetRef();
		State.HolderSubject = Object.HolderSubject;
		State.HolderLocation = Object.HolderLocation;
		AddEvent(ESimEventType::PossessionChanged, State.HolderSubject, Object.Id, State.HolderLocation);
	}
	Vehicles.Reset();
	for (const FSimVehicle &Vehicle : Case.Vehicles)
	{
		FVehicleState &State = Vehicles.AddDefaulted_GetRef();
		const FSimRoute *Route = FSimCase::Find(Case.Routes, Vehicle.Route);
		State.Route = Vehicle.Route;
		State.Start = Route && Route->Points.Num() > 0 ? Route->Points[0] : FVector2D::ZeroVector;
		AddEvent(ESimEventType::RouteStarted, NAME_None, Vehicle.Id, Vehicle.Route);
	}
	StartObjectives();
	OpenConversations();
	UpdateObjectStates();
	BroadcastFrom(0);
}

void USimSession::Advance(float DeltaSeconds)
{
	if (!CanStep())
	{
		return;
	}
	const float Scale = TimeScale;
	TimeLeftOver += DeltaSeconds * FMath::Max(Scale, 0.f);
	while (TimeLeftOver >= 1.f)
	{
		TimeLeftOver -= 1.f;
		// Time gathered at the old speed, or before the clock stopped, must not run on.
		if (!Step() || !CanStep() || TimeScale != Scale)
		{
			TimeLeftOver = 0.f;
		}
	}
}

bool USimSession::Step()
{
	if (!CanStep())
	{
		return false;
	}
	const int32 FirstEvent = Log.Num();
	++Clock;
	CountElapsed();
	UpdateConversations();
	ApplyInjects();
	MoveSubjects();
	EvaluateConditions();
	FireInterruptions();
	ResolveObjectives();
	StartObjectives();
	OpenConversations();
	UpdateObjectStates();
	CheckEndings();
	BroadcastFrom(FirstEvent);
	return true;
}

void USimSession::CountElapsed()
{
	for (FSubjectState &State : Subjects)
	{
		if (State.Stack.Num() > 0 && State.Conversation.IsNone() && State.MovingTo.IsNone())
		{
			FActiveObjective &Current = State.Stack.Last();
			Current.Elapsed += Current.bBegun && State.Location == Current.Location ? 1 : 0;
		}
	}
}

void USimSession::UpdateConversations()
{
	TArray<FOpenConversation> Closing;
	for (int32 Index = 0; Index < Conversations.Num();)
	{
		FOpenConversation &Open = Conversations[Index];
		--Open.SecondsLeft;
		if (Open.bFinishedByPlayer || Open.SecondsLeft <= 0)
		{
			Closing.Add(Open);
			Conversations.RemoveAt(Index);
		}
		else
		{
			++Index;
		}
	}
	for (const FOpenConversation &Open : Closing)
	{
		CloseConversation(Open);
	}
}

void USimSession::CloseConversation(const FOpenConversation &Open)
{
	const FSimConversation &Conversation = *FSimCase::Find(Case.Conversations, Open.Id);
	const int32 Decider = FindSubject(Conversation.Decides);

	const FSimOutcome *Outcome = FSimCase::Find(Conversation.Outcomes, Open.ChosenOutcome);
	if (!Outcome)
	{
		const auto Fits = [&](const FSimOutcome &Candidate) { return SuitsSituation(Candidate, Decider) && SuitsTraits(Candidate, Decider); };
		const FSimOutcome *Default = FSimCase::Find(Conversation.Outcomes, Conversation.DefaultOutcome);
		const FSimOutcome *Fitting = Fits(*Default) ? Default : Conversation.Outcomes.FindByPredicate(Fits);
		Outcome = Fitting ? Fitting : Default;
	}

	for (const FName Participant : Conversation.Participants)
	{
		Subjects[FindSubject(Participant)].Conversation = NAME_None;
	}
	for (FActiveObjective &Objective : Subjects[Open.Opener].Stack)
	{
		if (Case.Subjects[Open.Opener].Objectives[Objective.Index].OpensConversation == Open.Id)
		{
			Objective.bConversationClosed = true;
		}
	}
	AddEvent(ESimEventType::ConversationClosed, Conversation.Decides, Conversation.Id, Outcome->Id);
	ApplyEffects(Outcome->Effects, Conversation.Decides);
}

void USimSession::ApplyInjects()
{
	const TArray<FPendingInject> Pending = Injects;
	Injects.Reset();
	for (const FPendingInject &Inject : Pending)
	{
		const FSubjectState &State = Subjects[Inject.Subject];
		if (!State.Conversation.IsNone())
		{
			Injects.Add(Inject);
			continue;
		}

		const FSimSubject &Subject = Case.Subjects[Inject.Subject];
		const FSimKeyword &Keyword = *FSimCase::Find(Case.Keywords, Inject.Keyword);
		const int32 Current = State.Stack.Num() > 0 ? State.Stack.Last().Index : INDEX_NONE;
		const int32 FirstEvent = Log.Num();
		ESimEventType Result = ESimEventType::InjectIgnored;
		FName Resisting;
		for (const int32 Owner : {Current, static_cast<int32>(INDEX_NONE)})
		{
			for (int32 RuleIndex = 0; RuleIndex < Subject.Interruptions.Num() && !State.bRemoved && Result == ESimEventType::InjectIgnored; ++RuleIndex)
			{
				const FSimInterruption &Rule = Subject.Interruptions[RuleIndex];
				if (Rule.Owner != Owner || Rule.Source != ESimInterruptionSource::Inject || !Keyword.Tags.Contains(Rule.KeywordTag))
				{
					continue;
				}
				const ERuleResult RuleResult = FireRule(Inject.Subject, RuleIndex);
				if (RuleResult == ERuleResult::Fired)
				{
					Result = ESimEventType::InjectAccepted;
				}
				else if (RuleResult == ERuleResult::Resisted)
				{
					Result = ESimEventType::InjectResisted;
					Resisting = Rule.GateTrait;
				}
			}
		}
		// The inject is the cause, so it goes before what it caused.
		AddEvent(Result, Subject.Id, Inject.Keyword, Resisting);
		const FSimEvent Event = Log.Pop(false);
		Log.Insert(Event, FirstEvent);
	}
}

void USimSession::MoveSubjects()
{
	for (int32 Index = 0; Index < Subjects.Num(); ++Index)
	{
		FSubjectState &State = Subjects[Index];
		if (!State.MovingTo.IsNone() && --State.MoveSecondsLeft <= 0)
		{
			State.Location = State.MovingTo;
			State.MovingTo = NAME_None;
			AddEvent(ESimEventType::MoveEnded, Case.Subjects[Index].Id, State.Location);
		}
	}
}

void USimSession::EvaluateConditions()
{
	for (int32 Index = 0; Index < Subjects.Num(); ++Index)
	{
		const FSimSubject &Subject = Case.Subjects[Index];
		FSubjectState &State = Subjects[Index];

		for (int32 RuleIndex = 0; RuleIndex < State.Rules.Num(); ++RuleIndex)
		{
			const FSimInterruption &Rule = Subject.Interruptions[RuleIndex];
			FRuleState &RuleState = State.Rules[RuleIndex];
			RuleState.bTrue = Rule.Source == ESimInterruptionSource::Time ? Clock >= Rule.Time : EvaluateForSubject(Rule.Condition, Index);
			RuleState.bHandled = RuleState.bHandled && RuleState.bTrue;
		}

		State.bResolves = false;
		if (State.bRemoved || !State.Conversation.IsNone() || State.Stack.Num() == 0 || !State.Stack.Last().bBegun)
		{
			continue;
		}
		const FActiveObjective &Current = State.Stack.Last();
		const FSimObjective &Objective = Subject.Objectives[Current.Index];
		if (State.MovingTo.IsNone() && State.Location == Current.Location)
		{
			State.bResolves = Current.bConversationClosed
				|| (Objective.Duration != INDEX_NONE && Current.Elapsed >= Objective.Duration)
				|| EvaluateForSubject(Objective.CompletionCondition, Index);
		}
		if (Objective.Before != INDEX_NONE && Clock >= Objective.Before)
		{
			State.bResolves = true;
		}
	}
}

void USimSession::FireInterruptions()
{
	for (int32 Index = 0; Index < Subjects.Num(); ++Index)
	{
		FSubjectState &State = Subjects[Index];
		if (State.bRemoved || !State.Conversation.IsNone())
		{
			continue;
		}
		const int32 Current = State.Stack.Num() > 0 ? State.Stack.Last().Index : INDEX_NONE;
		bool bFired = false;
		for (const int32 Owner : {Current, static_cast<int32>(INDEX_NONE)})
		{
			for (int32 RuleIndex = 0; RuleIndex < State.Rules.Num() && !bFired; ++RuleIndex)
			{
				FRuleState &RuleState = State.Rules[RuleIndex];
				if (Case.Subjects[Index].Interruptions[RuleIndex].Owner == Owner && RuleState.bTrue && !RuleState.bHandled)
				{
					RuleState.bHandled = true;
					bFired = FireRule(Index, RuleIndex) == ERuleResult::Fired;
				}
			}
		}
	}
}

USimSession::ERuleResult USimSession::FireRule(int32 SubjectIndex, int32 RuleIndex)
{
	const FSimSubject &Subject = Case.Subjects[SubjectIndex];
	const FSimInterruption &Rule = Subject.Interruptions[RuleIndex];
	FSubjectState &State = Subjects[SubjectIndex];

	if (State.Stack.ContainsByPredicate([&](const FActiveObjective &Objective) { return Objective.Index == Rule.Target; }))
	{
		return ERuleResult::NotApplicable;
	}
	if (!PassesGate(Subject.Id, Rule))
	{
		ApplyEffects(Rule.OnReject, Subject.Id);
		return ERuleResult::Resisted;
	}

	const FName Interrupted = State.Stack.Num() > 0 ? Subject.Objectives[State.Stack.Last().Index].Id : NAME_None;
	if (Rule.bCrisis)
	{
		State.Stack.Reset();
		State.bPlanAbandoned = true;
	}
	State.Stack.AddDefaulted_GetRef().Index = Rule.Target;
	State.bResolves = false;
	AddEvent(ESimEventType::ObjectiveInterrupted, Subject.Id, Subject.Objectives[Rule.Target].Id, Interrupted);
	return ERuleResult::Fired;
}

void USimSession::ResolveObjectives()
{
	for (int32 Index = 0; Index < Subjects.Num(); ++Index)
	{
		FSubjectState &State = Subjects[Index];
		// An earlier subject's effects may have removed this one.
		if (!State.bResolves || State.bRemoved)
		{
			continue;
		}
		const FSimSubject &Subject = Case.Subjects[Index];
		const FSimObjective &Objective = Subject.Objectives[State.Stack.Pop().Index];
		AddEvent(ESimEventType::ObjectiveResolved, Subject.Id, Objective.Id);
		ApplyEffects(Objective.OnResolve, Subject.Id);
		if (!State.bRemoved && State.Stack.Num() > 0 && State.Stack.Last().bBegun)
		{
			AddEvent(ESimEventType::ObjectiveResumed, Subject.Id, Subject.Objectives[State.Stack.Last().Index].Id);
		}
	}
}

void USimSession::StartObjectives()
{
	for (int32 Index = 0; Index < Subjects.Num(); ++Index)
	{
		const FSimSubject &Subject = Case.Subjects[Index];
		FSubjectState &State = Subjects[Index];
		if (State.bRemoved || !State.Conversation.IsNone())
		{
			continue;
		}
		while (State.Stack.Num() == 0 && !State.bPlanAbandoned && State.NextObjective < Subject.Objectives.Num())
		{
			if (!Subject.Objectives[State.NextObjective].bInterruptionOnly)
			{
				State.Stack.AddDefaulted_GetRef().Index = State.NextObjective;
			}
			++State.NextObjective;
		}
		if (State.Stack.Num() == 0)
		{
			continue;
		}

		FActiveObjective &Current = State.Stack.Last();
		const FSimObjective &Objective = Subject.Objectives[Current.Index];
		if (!Current.bBegun)
		{
			if (Clock < Objective.After)
			{
				continue;
			}
			Current.bBegun = true;
			Current.Location = !Objective.Location.IsNone() ? Objective.Location : Subject.MainObjective.Location;
			if (Current.Location.IsNone())
			{
				Current.Location = State.MovingTo.IsNone() ? State.Location : State.MovingTo;
			}
			AddEvent(ESimEventType::ObjectiveStarted, Subject.Id, Objective.Id);
			ApplyEffects(Objective.OnStart, Subject.Id);
		}

		// One link at a time, so an interrupted walk turns around at the next place instead of halfway along a link.
		if (!State.bRemoved && State.MovingTo.IsNone() && State.Location != Current.Location)
		{
			FSimLink Link;
			if (Case.FindNextLink(State.Location, Current.Location, Link))
			{
				State.MovingTo = Link.To;
				State.MoveSeconds = Link.Seconds;
				State.MoveSecondsLeft = Link.Seconds;
				AddEvent(ESimEventType::MoveStarted, Subject.Id, Link.To, State.Location).Seconds = Link.Seconds;
			}
			else
			{
				UE_LOG(LogKishiSimulation, Warning, TEXT("%s has no route from %s to %s and is placed there"), *Subject.Id.ToString(), *State.Location.ToString(), *Current.Location.ToString());
				State.Location = Current.Location;
				AddEvent(ESimEventType::Placed, Subject.Id, State.Location);
			}
		}
	}
}

void USimSession::OpenConversations()
{
	// After everyone has set off, so someone just passing through doesn't count as there.
	for (int32 Index = 0; Index < Subjects.Num(); ++Index)
	{
		const FSubjectState &State = Subjects[Index];
		if (State.bRemoved || !State.Conversation.IsNone() || State.Stack.Num() == 0 || !State.MovingTo.IsNone())
		{
			continue;
		}
		const FActiveObjective &Current = State.Stack.Last();
		const FName ConversationId = Case.Subjects[Index].Objectives[Current.Index].OpensConversation;
		if (ConversationId.IsNone() || !Current.bBegun || Current.bConversationClosed || State.Location != Current.Location || GetOpenConversations().Contains(ConversationId))
		{
			continue;
		}
		const FSimConversation &Conversation = *FSimCase::Find(Case.Conversations, ConversationId);
		const bool bSomeoneMissing = Conversation.Participants.ContainsByPredicate([&](FName Participant) {
			const FSubjectState &Other = Subjects[FindSubject(Participant)];
			return Other.bRemoved || !Other.Conversation.IsNone() || !Other.MovingTo.IsNone() || !Case.IsInside(Other.Location, Conversation.Location);
		});
		if (bSomeoneMissing)
		{
			continue;
		}
		AddConversation(Conversation, Index);
	}
}

void USimSession::AddConversation(const FSimConversation &Conversation, int32 Opener)
{
	for (const FName Participant : Conversation.Participants)
	{
		Subjects[FindSubject(Participant)].Conversation = Conversation.Id;
	}
	FOpenConversation &Open = Conversations.AddDefaulted_GetRef();
	Open.Id = Conversation.Id;
	Open.Opener = Opener;
	Open.SecondsLeft = Conversation.OpenSeconds;
	AddEvent(ESimEventType::ConversationOpened, Conversation.Decides, Conversation.Id).Seconds = Conversation.OpenSeconds;
}

void USimSession::UpdateObjectStates()
{
	for (int32 Index = 0; Index < Objects.Num(); ++Index)
	{
		FObjectState &State = Objects[Index];
		const auto Lookup = [&](const FSimComparison &Comparison, TArray<FString> &OutValues) {
			if (Comparison.Operand == ESimOperand::Environment)
			{
				OutValues.Add(Environment.FindRef(Comparison.Attribute));
				return true;
			}
			if (State.HolderSubject.IsNone())
			{
				return false;
			}
			if (Comparison.Operand == ESimOperand::HolderId)
			{
				OutValues.Add(State.HolderSubject.ToString());
			}
			else if (const FSimSubject *Holder = FSimCase::Find(Case.Subjects, State.HolderSubject))
			{
				for (const FName Tag : Holder->Tags)
				{
					OutValues.Add(Tag.ToString());
				}
			}
			return true;
		};
		const FSimObjectStateRule *Rule = Case.Objects[Index].States.FindByPredicate([&](const FSimObjectStateRule &Candidate) { return Candidate.When.Evaluate(Lookup); });
		const FName NewState = Rule ? Rule->Id : NAME_None;
		if (NewState != State.State)
		{
			State.State = NewState;
			AddEvent(ESimEventType::ObjectStateChanged, NAME_None, Case.Objects[Index].Id, NewState);
		}
	}
}

bool USimSession::IsWorld(const FSimFormula &When) const
{
	return !When.IsSet() || When.Evaluate([this](const FSimComparison &Comparison, TArray<FString> &OutValues) {
		OutValues.Add(Environment.FindRef(Comparison.Attribute));
		return true;
	});
}

void USimSession::CheckEndings()
{
	for (const FSimEnding &Candidate : Case.Endings)
	{
		if (Candidate.When.IsSet() ? IsWorld(Candidate.When) : Clock >= Case.EndTime)
		{
			Ending = Candidate.Id;
			AddEvent(ESimEventType::CaseEnded, NAME_None, Ending);
			return;
		}
	}
}

void USimSession::ApplyEffects(const FSimEffects &Effects, FName Source)
{
	for (const auto &Pair : Effects.Environment)
	{
		FString &Value = Environment.FindOrAdd(Pair.Key);
		if (Value != Pair.Value)
		{
			Value = Pair.Value;
			AddEvent(ESimEventType::EnvironmentChanged, NAME_None, Pair.Key).Value = Value;
		}
	}
	for (const FSimPossessionEffect &Effect : Effects.Possessions)
	{
		const int32 Index = Case.Objects.IndexOfByPredicate([&](const FSimObject &Object) { return Object.Id == Effect.Object; });
		if (Index != INDEX_NONE && (Objects[Index].HolderSubject != Effect.Subject || Objects[Index].HolderLocation != Effect.Location))
		{
			Objects[Index].HolderSubject = Effect.Subject;
			Objects[Index].HolderLocation = Effect.Location;
			AddEvent(ESimEventType::PossessionChanged, Effect.Subject, Effect.Object, Effect.Location);
		}
	}
	for (const FSimLocationEffect &Effect : Effects.Locations)
	{
		const int32 Index = FindSubject(Effect.Subject);
		if (Index != INDEX_NONE)
		{
			FSubjectState &State = Subjects[Index];
			State.Location = Effect.Location;
			State.MovingTo = NAME_None;
			State.bRemoved = Effect.Location.IsNone();
			AddEvent(ESimEventType::Placed, Effect.Subject, Effect.Location);
		}
	}
	for (const FSimRouteEffect &Effect : Effects.Routes)
	{
		const int32 Index = Case.Vehicles.IndexOfByPredicate([&](const FSimVehicle &Vehicle) { return Vehicle.Id == Effect.Vehicle; });
		if (Index != INDEX_NONE && Vehicles[Index].Route != Effect.Route)
		{
			FVehicleState &State = Vehicles[Index];
			float Course;
			State.Start = GetVehiclePositionAt(State, Clock, Course);
			State.StartTime = Clock;
			State.Route = Effect.Route;
			AddEvent(ESimEventType::RouteStarted, NAME_None, Effect.Vehicle, Effect.Route);
		}
	}
	for (const FSimBeliefEffect &Effect : Effects.Beliefs)
	{
		const int32 Index = FindSubject(Effect.Subject);
		if (Index == INDEX_NONE)
		{
			continue;
		}
		TMap<FName, FString> &Beliefs = Subjects[Index].Beliefs.FindOrAdd(Effect.Entity);
		for (const auto &Pair : Effect.Attributes)
		{
			const FString *Old = Beliefs.Find(Pair.Key);
			if (!Old || *Old != Pair.Value)
			{
				Beliefs.Add(Pair.Key, Pair.Value);
				AddEvent(ESimEventType::BeliefChanged, Effect.Subject, Pair.Key, Effect.Entity).Value = Pair.Value;
			}
		}
	}
	for (const FName Flag : Effects.Flags)
	{
		if (!Flags.Contains(Flag))
		{
			Flags.Add(Flag);
			AddEvent(ESimEventType::FlagRaised, Source, Flag);
		}
	}
}

bool USimSession::EvaluateForSubject(const FSimFormula &Formula, int32 SubjectIndex) const
{
	return Formula.Evaluate([&](const FSimComparison &Comparison, TArray<FString> &OutValues) {
		if (Comparison.Operand == ESimOperand::Environment)
		{
			OutValues.Add(Environment.FindRef(Comparison.Attribute));
			return true;
		}
		const TMap<FName, FString> *Beliefs = Subjects[SubjectIndex].Beliefs.Find(Comparison.Entity);
		const FString *Value = Beliefs ? Beliefs->Find(Comparison.Attribute) : nullptr;
		if (Value)
		{
			OutValues.Add(*Value);
		}
		return Value != nullptr;
	});
}

bool USimSession::SuitsTraits(const FSimOutcome &Outcome, int32 SubjectIndex) const
{
	const FSimTrait *Trait = Subjects[SubjectIndex].Traits.Find(Outcome.RequiredTrait);
	return !Trait || (Trait->Value >= Outcome.AtLeast - TraitTolerance && Trait->Value <= Outcome.AtMost + TraitTolerance);
}

bool USimSession::Inject(FName Subject, FName Keyword)
{
	const int32 Index = FindSubject(Subject);
	if (!bStarted || !Ending.IsNone() || Index == INDEX_NONE || !FSimCase::Find(Case.Keywords, Keyword))
	{
		return false;
	}
	FPendingInject &Pending = Injects.AddDefaulted_GetRef();
	Pending.Subject = Index;
	Pending.Keyword = Keyword;
	Inputs.Add({Clock, ESimInputType::Inject, Subject, Keyword});
	return true;
}

bool USimSession::FocusConversation(FName Conversation)
{
	const FOpenConversation *Open = Conversations.FindByPredicate([Conversation](const FOpenConversation &Candidate) { return Candidate.Id == Conversation; });
	if (!CanStep() || !Open || Open->bFinishedByPlayer)
	{
		return false;
	}
	Focused = Conversation;
	Inputs.Add({Clock, ESimInputType::Focus, NAME_None, Conversation});
	return true;
}

bool USimSession::FinishConversation(FName Outcome)
{
	FOpenConversation *Open = Conversations.FindByPredicate([this](const FOpenConversation &Candidate) { return Candidate.Id == Focused; });
	if (!Open || (!Outcome.IsNone() && !GetAvailableOutcomes(Focused).Contains(Outcome)))
	{
		return false;
	}
	Open->bFinishedByPlayer = true;
	Open->ChosenOutcome = Outcome;
	Focused = NAME_None;
	Inputs.Add({Clock, ESimInputType::Finish, NAME_None, Outcome});
	return true;
}

bool USimSession::ForceConversation(FName ConversationId)
{
	const FSimConversation *Conversation = FSimCase::Find(Case.Conversations, ConversationId);
	if (!Conversation || !Focused.IsNone() || GetOpenConversations().Contains(ConversationId))
	{
		return false;
	}
	for (const FName Participant : Conversation->Participants)
	{
		FSubjectState &State = Subjects[FindSubject(Participant)];
		const FName Other = State.Conversation;
		if (!Other.IsNone())
		{
			// It is dropped without an outcome, and may open again later.
			Conversations.RemoveAll([Other](const FOpenConversation &Open) { return Open.Id == Other; });
			for (FSubjectState &Each : Subjects)
			{
				Each.Conversation = Each.Conversation == Other ? NAME_None : Each.Conversation;
			}
		}
		State.bRemoved = false;
		State.MovingTo = NAME_None;
		if (!Case.IsInside(State.Location, Conversation->Location))
		{
			State.Location = Conversation->Location;
			AddEvent(ESimEventType::Placed, Participant, State.Location);
		}
	}
	const int32 Opener = Case.Subjects.IndexOfByPredicate([ConversationId](const FSimSubject &Subject) {
		return Subject.Objectives.ContainsByPredicate([ConversationId](const FSimObjective &Objective) { return Objective.OpensConversation == ConversationId; });
	});
	AddConversation(*Conversation, Opener != INDEX_NONE ? Opener : FindSubject(Conversation->Decides));
	return true;
}

bool USimSession::Edit(const FSimInput &Input)
{
	const int32 Subject = FindSubject(Input.Subject);
	if (!bStarted || !Ending.IsNone())
	{
		return false;
	}
	const int32 FirstEvent = Log.Num();
	FSimEffects Effects;
	switch (Input.Type)
	{
	case ESimInputType::SetTrait:
	{
		FSimTrait *Trait = Subject != INDEX_NONE ? Subjects[Subject].Traits.Find(Input.Id) : nullptr;
		if (!Trait || !Input.Value.IsNumeric())
		{
			return false;
		}
		Trait->Value = FMath::Clamp(FCString::Atof(*Input.Value), 0.f, 1.f);
		break;
	}
	case ESimInputType::SetEnvironment:
		if (Input.Id.IsNone())
		{
			return false;
		}
		Effects.Environment.Add(Input.Id, Input.Value);
		break;
	case ESimInputType::SetBelief:
	{
		if (Subject == INDEX_NONE || Input.Id.IsNone() || Input.From.IsNone())
		{
			return false;
		}
		FSimBeliefEffect &Belief = Effects.Beliefs.AddDefaulted_GetRef();
		Belief.Subject = Input.Subject;
		Belief.Entity = Input.From;
		Belief.Attributes.Add(Input.Id, Input.Value);
		break;
	}
	case ESimInputType::SetFlag:
		if (Input.Id.IsNone())
		{
			return false;
		}
		if (Input.Value.IsEmpty())
		{
			Flags.Remove(Input.Id);
		}
		else
		{
			Effects.Flags.Add(Input.Id);
		}
		break;
	case ESimInputType::OpenConversation:
		if (!ForceConversation(Input.Id))
		{
			return false;
		}
		break;
	case ESimInputType::ForceFinish:
	{
		FOpenConversation *Open = Conversations.FindByPredicate([this](const FOpenConversation &Candidate) { return Candidate.Id == Focused; });
		const FSimConversation *Conversation = FSimCase::Find(Case.Conversations, Focused);
		if (!Open || !Conversation || !FSimCase::Find(Conversation->Outcomes, Input.Id))
		{
			return false;
		}
		Open->bFinishedByPlayer = true;
		Open->ChosenOutcome = Input.Id;
		Focused = NAME_None;
		break;
	}
	default:
		return false;
	}
	ApplyEffects(Effects, Input.Subject.IsNone() ? Case.Suspect : Input.Subject);
	UpdateObjectStates();
	FSimInput Done = Input;
	Done.Time = Clock;
	Inputs.Add(Done);
	BroadcastFrom(FirstEvent);
	return true;
}

bool USimSession::Apply(const FSimInput &Input)
{
	switch (Input.Type)
	{
	case ESimInputType::Inject:
		return Inject(Input.Subject, Input.Id);
	case ESimInputType::Focus:
		return FocusConversation(Input.Id);
	case ESimInputType::Finish:
		return FinishConversation(Input.Id);
	default:
		return Edit(Input);
	}
}

bool USimSession::Replay(const TArray<FSimInput> &InInputs, int32 Until)
{
	const TArray<FSimInput> Copy = InInputs; // Applying them adds to Inputs, which may be the same array.
	for (const FSimInput &Input : Copy)
	{
		while (Clock < Input.Time && Step())
		{
		}
		if (Clock != Input.Time || !Apply(Input))
		{
			return false;
		}
	}
	while (Clock < Until && Step())
	{
	}
	return Clock == Until;
}

TArray<FName> USimSession::GetAvailableOutcomes(FName Conversation) const
{
	TArray<FName> Result;
	if (GetOpenConversations().Contains(Conversation))
	{
		const FSimConversation &Definition = *FSimCase::Find(Case.Conversations, Conversation);
		for (const FSimOutcome &Outcome : Definition.Outcomes)
		{
			const int32 Decider = FindSubject(Definition.Decides);
			if (SuitsSituation(Outcome, Decider) && SuitsTraits(Outcome, Decider))
			{
				Result.Add(Outcome.Id);
			}
		}
	}
	return Result;
}

TArray<FName> USimSession::GetLockedOutcomes(FName Conversation) const
{
	TArray<FName> Result;
	if (GetOpenConversations().Contains(Conversation))
	{
		const FSimConversation &Definition = *FSimCase::Find(Case.Conversations, Conversation);
		for (const FSimOutcome &Outcome : Definition.Outcomes)
		{
			const int32 Decider = FindSubject(Definition.Decides);
			if (SuitsSituation(Outcome, Decider) && !SuitsTraits(Outcome, Decider))
			{
				Result.Add(Outcome.Id);
			}
		}
	}
	return Result;
}

TArray<FName> USimSession::GetOpenConversations() const
{
	TArray<FName> Result;
	for (const FOpenConversation &Open : Conversations)
	{
		if (!Open.bFinishedByPlayer) // It closes at the next step.
		{
			Result.Add(Open.Id);
		}
	}
	return Result;
}

FName USimSession::GetSubjectLocation(FName Subject) const
{
	const int32 Index = FindSubject(Subject);
	return Index == INDEX_NONE ? NAME_None : Subjects[Index].Location;
}

bool USimSession::GetSubjectMove(FName Subject, FName &OutTo, float &OutProgress) const
{
	const int32 Index = FindSubject(Subject);
	const bool bMoving = Index != INDEX_NONE && !Subjects[Index].MovingTo.IsNone();
	OutTo = bMoving ? Subjects[Index].MovingTo : NAME_None;
	OutProgress = bMoving ? FMath::Clamp(1.f - (Subjects[Index].MoveSecondsLeft - TimeLeftOver) / Subjects[Index].MoveSeconds, 0.f, 1.f) : 0.f;
	return bMoving;
}

FVector2D USimSession::GetVehiclePositionAt(const FVehicleState &State, float Time, float &OutCourse) const
{
	const FSimRoute *Route = FSimCase::Find(Case.Routes, State.Route);
	OutCourse = 0.f;
	return Route ? Route->GetPosition(State.Start, Time - State.StartTime, OutCourse) : State.Start;
}

bool USimSession::GetVehiclePosition(FName Vehicle, FVector2D &OutPosition, float &OutCourse) const
{
	const int32 Index = Case.Vehicles.IndexOfByPredicate([Vehicle](const FSimVehicle &Candidate) { return Candidate.Id == Vehicle; });
	if (!Vehicles.IsValidIndex(Index))
	{
		return false;
	}
	OutPosition = GetVehiclePositionAt(Vehicles[Index], GetSmoothClock(), OutCourse);
	return true;
}

TArray<FName> USimSession::GetObjectiveStack(FName Subject) const
{
	TArray<FName> Result;
	const int32 Index = FindSubject(Subject);
	if (Index != INDEX_NONE && !Subjects[Index].bRemoved)
	{
		for (const FActiveObjective &Objective : Subjects[Index].Stack)
		{
			Result.Add(Case.Subjects[Index].Objectives[Objective.Index].Id);
		}
	}
	return Result;
}

float USimSession::GetObjectiveProgress(FName Subject) const
{
	const int32 Index = FindSubject(Subject);
	if (Index == INDEX_NONE || Subjects[Index].bRemoved || Subjects[Index].Stack.Num() == 0)
	{
		return -1.f;
	}
	const FSubjectState &State = Subjects[Index];
	const FActiveObjective &Current = State.Stack.Last();
	const int32 Duration = Case.Subjects[Index].Objectives[Current.Index].Duration;
	if (Duration <= 0 || !Current.bBegun || !State.MovingTo.IsNone() || State.Location != Current.Location)
	{
		return -1.f;
	}
	return FMath::Min(static_cast<float>(Current.Elapsed) / Duration, 1.f);
}

bool USimSession::GetTrait(FName Subject, FName Trait, FSimTrait &OutTrait) const
{
	const int32 Index = FindSubject(Subject);
	const FSimTrait *Found = Index == INDEX_NONE ? nullptr : Subjects[Index].Traits.Find(Trait);
	OutTrait = Found ? *Found : FSimTrait();
	return Found != nullptr;
}

bool USimSession::PassesGate(FName Subject, const FSimInterruption &Rule) const
{
	FSimTrait Trait;
	return !GetTrait(Subject, Rule.GateTrait, Trait) || Trait.Value <= Rule.ResistAbove + TraitTolerance;
}

bool USimSession::GetBelief(FName Subject, FName Entity, FName Attribute, FString &OutValue) const
{
	const int32 Index = FindSubject(Subject);
	const TMap<FName, FString> *Beliefs = Index == INDEX_NONE ? nullptr : Subjects[Index].Beliefs.Find(Entity);
	const FString *Found = Beliefs ? Beliefs->Find(Attribute) : nullptr;
	OutValue = Found ? *Found : FString();
	return Found != nullptr;
}

FName USimSession::GetObjectState(FName Object) const
{
	const int32 Index = Case.Objects.IndexOfByPredicate([Object](const FSimObject &Candidate) { return Candidate.Id == Object; });
	return Index == INDEX_NONE ? NAME_None : Objects[Index].State;
}

const FSimCrowdState *USimSession::GetCrowdState(FName Crowd) const
{
	const FSimCrowd *Found = FSimCase::Find(Case.Crowds, Crowd);
	return Found ? Found->States.FindByPredicate([this](const FSimCrowdState &State) { return IsWorld(State.When); }) : nullptr;
}

FName USimSession::GetObjectHolder(FName Object) const
{
	const int32 Index = Case.Objects.IndexOfByPredicate([Object](const FSimObject &Candidate) { return Candidate.Id == Object; });
	if (Index == INDEX_NONE)
	{
		return NAME_None;
	}
	return Objects[Index].HolderSubject.IsNone() ? Objects[Index].HolderLocation : Objects[Index].HolderSubject;
}

int32 USimSession::FindSubject(FName Subject) const
{
	return Case.Subjects.IndexOfByPredicate([Subject](const FSimSubject &Candidate) { return Candidate.Id == Subject; });
}

FSimEvent &USimSession::AddEvent(ESimEventType Type, FName Subject, FName Id, FName From)
{
	FSimEvent &Event = Log.AddDefaulted_GetRef();
	Event.Time = Clock;
	Event.Type = Type;
	Event.Subject = Subject;
	Event.Id = Id;
	Event.From = From;
	return Event;
}

void USimSession::BroadcastFrom(int32 FirstEvent)
{
	// A copy, because a listener may start a new run, which clears the log.
	const TArray<FSimEvent> NewEvents(Log.GetData() + FirstEvent, Log.Num() - FirstEvent);
	const int32 ThisRun = Run;
	for (const FSimEvent &Event : NewEvents)
	{
		OnEvent.Broadcast(Event);
		if (Run != ThisRun)
		{
			return;
		}
	}
}
