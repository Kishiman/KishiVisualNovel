#pragma once

#include "CoreMinimal.h"
#include "Case/SimCaseTypes.h"
#include "UObject/Object.h"

#include "SimSession.generated.h"

class USimCaseAsset;

/** The comments say what Subject, Id, From, Value and Seconds mean for each type. */
UENUM(BlueprintType)
enum class ESimEventType : uint8
{
	/** Subject began the objective Id. */
	ObjectiveStarted,
	/** Subject finished the objective Id. */
	ObjectiveResolved,
	/** Subject dropped the objective From for Id. From is None if the subject was idle. */
	ObjectiveInterrupted,
	/** Subject went back to the objective Id. */
	ObjectiveResumed,
	/** Subject walks from the location From to Id, which are linked, and takes Seconds. */
	MoveStarted,
	/** Subject reached the location Id. */
	MoveEnded,
	/** Subject was put at the location Id without walking. None: removed from the map. */
	Placed,
	/** The object Id went to Subject, or to the location From if Subject is None. */
	PossessionChanged,
	/** The object Id is now in the state From. */
	ObjectStateChanged,
	/** The environment key Id is now Value. */
	EnvironmentChanged,
	/** Subject now believes that the attribute Id of From is Value. */
	BeliefChanged,
	/** Subject raised the profiling flag Id. Sent once per run for each flag. */
	FlagRaised,
	/** The keyword Id made Subject change what they do. */
	InjectAccepted,
	/** The keyword Id could have worked on Subject, but the trait From was too strong. */
	InjectResisted,
	/** The keyword Id means nothing to Subject right now. */
	InjectIgnored,
	/** The conversation Id opened and stays open for Seconds. Subject is who decides. */
	ConversationOpened,
	/** The conversation Id closed with the outcome From. Subject is who decided. */
	ConversationClosed,
	/** The vehicle Id took the route From. */
	RouteStarted,
	/** The run reached the ending Id. */
	CaseEnded
};

/** Something that happened in the simulation. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	int32 Time = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	ESimEventType Type = ESimEventType::ObjectiveStarted;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	FName Subject;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	FName From;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	FString Value;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	int32 Seconds = 0;

	FString ToString() const;
};

UENUM(BlueprintType)
enum class ESimInputType : uint8
{
	/** Inject the keyword Id into Subject. */
	Inject,
	/** Focus the conversation Id. */
	Focus,
	/** Finish the focused conversation with the outcome Id. */
	Finish,

	// The rest are for debugging: they change the run directly. See USimSession::Edit.
	/** Set Subject's trait Id to Value, a number from 0 to 1. */
	SetTrait,
	/** Set the environment key Id to Value. */
	SetEnvironment,
	/** Make Subject believe that the attribute Id of From is Value. */
	SetBelief,
	/** Raise the flag Id, or take it back if Value is empty. */
	SetFlag,
	/** Bring everyone to the conversation Id and open it, whatever they were doing. */
	OpenConversation,
	/** Finish the focused conversation with the outcome Id, even if it isn't available. */
	ForceFinish
};

/** Something the player did that changed the run, at the clock time it happened. Replaying them gives the same run. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimInput
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	int32 Time = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	ESimInputType Type = ESimInputType::Inject;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	FName Subject;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	FName Id;
	/** Only for debugging inputs. */
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	FName From;
	UPROPERTY(BlueprintReadOnly, Category = "Sim")
	FString Value;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSimEventSignature, const FSimEvent &, Event);

/**
 * Runs a case. It owns all state and decides where everyone is; the world only displays it, so a run needs no map.
 * Time moves in steps of one simulated second, and the same input at the same times always gives the same log.
 * Player input is applied at the start of the next step.
 */
UCLASS(BlueprintType)
class KISHISIMULATION_API USimSession : public UObject
{
	GENERATED_BODY()

public:
	/** Sent after each step, in order. */
	UPROPERTY(BlueprintAssignable, Category = "Sim Session")
	FSimEventSignature OnEvent;

	/** Simulated seconds per real second, used by Advance. 0 freezes the simulation. */
	UPROPERTY(BlueprintReadWrite, Category = "Sim Session")
	float TimeScale = 1.f;

	/** Start a run from the beginning. EarlierFlags are the flags raised in earlier runs, which move traits. Traits never change during a run, except by Edit. */
	UFUNCTION(BlueprintCallable, Category = "Sim Session", meta = (AutoCreateRefTerm = "EarlierFlags"))
	void Start(const USimCaseAsset *CaseAsset, const TArray<FName> &EarlierFlags);
	void StartCase(const FSimCase &InCase, const TArray<FName> &EarlierFlags = TArray<FName>());

	/** Run the steps that fit in this much real time. Stops early if a listener focuses a conversation or changes TimeScale. */
	UFUNCTION(BlueprintCallable, Category = "Sim Session")
	void Advance(float DeltaSeconds);

	/** Run one simulated second. Returns false if the run is over, not started, or stopped by a focused conversation. */
	UFUNCTION(BlueprintCallable, Category = "Sim Session")
	bool Step();

	/** Put a keyword in a subject's mind. During a conversation it waits until the subject is free. Returns false if either is unknown or the run is over. */
	UFUNCTION(BlueprintCallable, Category = "Sim Session")
	bool Inject(FName Subject, FName Keyword);

	/** Stop the clock to play out an open conversation. */
	UFUNCTION(BlueprintCallable, Category = "Sim Session")
	bool FocusConversation(FName Conversation);

	/** End the focused conversation with one of its available outcomes, or None for what would have happened without the player. Returns false, and stays focused, if the outcome isn't available. */
	UFUNCTION(BlueprintCallable, Category = "Sim Session")
	bool FinishConversation(FName Outcome);

	/**
	 * For debugging: change the run directly, at once, with one of the debugging inputs. Its Time is ignored. It is kept with the
	 * player's inputs, so the run still replays. Returns false, and changes nothing, if it names something unknown or the run is over.
	 */
	bool Edit(const FSimInput &Input);
	/** Do what an input says now, whatever its Time is. Returns false if it doesn't fit. */
	bool Apply(const FSimInput &Input);

	/** What the player did in this run, in order. Save it with the run's EarlierFlags to load the run later. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	const TArray<FSimInput> &GetInputs() const { return Inputs; }
	/** The flags the run started with. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	const TArray<FName> &GetEarlierFlags() const { return EarlierFlags; }

	/**
	 * Load a run: play the inputs at their times on a run just started with the same EarlierFlags, then step on until the clock
	 * reaches Until. Events are sent as usual. Returns false if an input no longer fits, as when the case has changed since.
	 */
	UFUNCTION(BlueprintCallable, Category = "Sim Session")
	bool Replay(const TArray<FSimInput> &InInputs, int32 Until);

	/** The outcomes the player can choose now in an open conversation. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	TArray<FName> GetAvailableOutcomes(FName Conversation) const;
	/** The outcomes that suit the situation in an open conversation, but not the deciding subject's traits. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	TArray<FName> GetLockedOutcomes(FName Conversation) const;

	UFUNCTION(BlueprintPure, Category = "Sim Session")
	/** The conversations open now, without one the player has just finished, which closes at the next step. */
	TArray<FName> GetOpenConversations() const;
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	FName GetFocusedConversation() const { return Focused; }

	/** Simulated seconds since the start. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	int32 GetClock() const { return Clock; }
	/** The clock with the part of the next second that has already gone by, for smooth movement on screen. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	float GetSmoothClock() const { return Clock + TimeLeftOver; }
	/** The ending reached, or None while the run goes on. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	FName GetEnding() const { return Ending; }
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	const FSimCase &GetCase() const { return Case; }
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	const TArray<FSimEvent> &GetLog() const { return Log; }
	/** Whether a formula about the world state is true now. An unset one is. */
	bool IsWorld(const FSimFormula &When) const;
	/** The profiling flags raised in this run, in order. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	const TArray<FName> &GetFlags() const { return Flags; }

	/** The last place the subject reached. None: not on the map. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	FName GetSubjectLocation(FName Subject) const;
	/** Whether the subject is walking from their location to a linked one, and how far they are, from 0 to 1. Moves smoothly between steps. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	bool GetSubjectMove(FName Subject, FName &OutTo, float &OutProgress) const;
	/** Where a vehicle is, as latitude and longitude, and its course: degrees clockwise from north. Moves smoothly between steps. Returns false if there is no such vehicle. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	bool GetVehiclePosition(FName Vehicle, FVector2D &OutPosition, float &OutCourse) const;
	/** The subject's objectives, the current one last. The ones before it were interrupted. Empty when idle. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	TArray<FName> GetObjectiveStack(FName Subject) const;
	/** How far the subject is with an objective that takes a set time, from 0 to 1. Negative if the current one doesn't, or they aren't there yet. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	float GetObjectiveProgress(FName Subject) const;
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	bool GetTrait(FName Subject, FName Trait, FSimTrait &OutTrait) const;
	/** Whether the rule would work on the subject rather than be resisted. */
	bool PassesGate(FName Subject, const FSimInterruption &Rule) const;
	/** Returns false if the subject believes nothing about it. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	bool GetBelief(FName Subject, FName Entity, FName Attribute, FString &OutValue) const;
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	FString GetEnvironment(FName Key) const { return Environment.FindRef(Key); }
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	FName GetObjectState(FName Object) const;
	/** How a crowd is now, or null if there is no such crowd. */
	const FSimCrowdState *GetCrowdState(FName Crowd) const;
	/** The subject or location that has the object. */
	UFUNCTION(BlueprintPure, Category = "Sim Session")
	FName GetObjectHolder(FName Object) const;

private:
	struct FActiveObjective
	{
		int32 Index = INDEX_NONE;
		/** Where it happens, decided when it begins. */
		FName Location;
		int32 Elapsed = 0;
		bool bBegun = false;
		bool bConversationClosed = false;
	};

	struct FRuleState
	{
		bool bTrue = false;
		/** Already dealt with. Cleared when the condition becomes false. */
		bool bHandled = false;
	};

	/** Same index as the subject in Case.Subjects. */
	struct FSubjectState
	{
		FName Location;
		/** Set while walking along a link. */
		FName MovingTo;
		int32 MoveSeconds = 0;
		int32 MoveSecondsLeft = 0;
		TMap<FName, FSimTrait> Traits;
		TMap<FName, TMap<FName, FString>> Beliefs;
		/** The current objective is the last one. */
		TArray<FActiveObjective> Stack;
		int32 NextObjective = 0;
		bool bPlanAbandoned = false;
		bool bRemoved = false;
		/** The open conversation the subject is in. */
		FName Conversation;
		/** The current objective is finished, as of this step's checks. */
		bool bResolves = false;
		/** Same index as in FSimSubject::Interruptions. */
		TArray<FRuleState> Rules;
	};

	/** Same index as the object in Case.Objects. */
	struct FObjectState
	{
		FName HolderSubject;
		FName HolderLocation;
		FName State;
	};

	/** Same index as the vehicle in Case.Vehicles. */
	struct FVehicleState
	{
		FName Route;
		/** Where and when it took the route. */
		FVector2D Start = FVector2D::ZeroVector;
		int32 StartTime = 0;
	};

	struct FOpenConversation
	{
		FName Id;
		/** The subject whose objective opened it. */
		int32 Opener = INDEX_NONE;
		int32 SecondsLeft = 0;
		bool bFinishedByPlayer = false;
		FName ChosenOutcome;
	};

	struct FPendingInject
	{
		int32 Subject = INDEX_NONE;
		FName Keyword;
	};

	enum class ERuleResult : uint8
	{
		NotApplicable,
		Fired,
		Resisted
	};

	bool CanStep() const { return bStarted && Ending.IsNone() && Focused.IsNone(); }

	// One step, in this order.
	/** Counts the second that just passed for everyone who spent it on their objective. */
	void CountElapsed();
	void UpdateConversations();
	void ApplyInjects();
	void MoveSubjects();
	/** Evaluates every condition before anything changes, so the order of subjects can't change the result. */
	void EvaluateConditions();
	void FireInterruptions();
	void ResolveObjectives();
	void StartObjectives();
	void OpenConversations();
	void UpdateObjectStates();
	void CheckEndings();

	void CloseConversation(const FOpenConversation &Open);
	/** Puts the participants of a conversation in it, and opens it. */
	void AddConversation(const FSimConversation &Conversation, int32 Opener);
	bool ForceConversation(FName Conversation);
	ERuleResult FireRule(int32 SubjectIndex, int32 RuleIndex);
	void ApplyEffects(const FSimEffects &Effects, FName Source);
	bool EvaluateForSubject(const FSimFormula &Formula, int32 SubjectIndex) const;
	bool SuitsSituation(const FSimOutcome &Outcome, int32 SubjectIndex) const { return !Outcome.When.IsSet() || EvaluateForSubject(Outcome.When, SubjectIndex); }
	bool SuitsTraits(const FSimOutcome &Outcome, int32 SubjectIndex) const;

	int32 FindSubject(FName Subject) const;
	FVector2D GetVehiclePositionAt(const FVehicleState &State, float Time, float &OutCourse) const;
	FSimEvent &AddEvent(ESimEventType Type, FName Subject, FName Id, FName From = NAME_None);
	void BroadcastFrom(int32 FirstEvent);

	/** A copy, so reimporting the asset can't disturb a run. */
	UPROPERTY()
	FSimCase Case;

	bool bStarted = false;
	/** Counts the runs, to notice a listener starting a new one. */
	int32 Run = 0;
	int32 Clock = 0;
	float TimeLeftOver = 0.f;
	FName Ending;
	FName Focused;
	TMap<FName, FString> Environment;
	TArray<FSubjectState> Subjects;
	TArray<FObjectState> Objects;
	TArray<FVehicleState> Vehicles;
	TArray<FOpenConversation> Conversations;
	TArray<FPendingInject> Injects;
	TArray<FSimInput> Inputs;
	TArray<FName> EarlierFlags;
	TArray<FName> Flags;
	TArray<FSimEvent> Log;
};
