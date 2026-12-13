#pragma once

#include "CoreMinimal.h"
#include "Formula/SimFormula.h"

#include "SimCaseTypes.generated.h"

// The case data as the simulation reads it. The format of the JSON files is documented in the project's Docs/SIMULATION_SCHEMA.md.
// Times are in simulated seconds; INDEX_NONE means the field is not set.

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimLink
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName To;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 Seconds = 0;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimLocation
{
	GENERATED_BODY()

	/** Also the name of the anchor in the map. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Parent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Groundedness;
	/** The scene that shows it. None: the same as the place that contains it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Scene;
	/** Both directions: the loader adds the way back. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimLink> Links;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimPossessionEffect
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Object;
	/** The new holder: either a subject or a location. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Subject;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Location;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimLocationEffect
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Subject;
	/** None removes the subject from the map. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Location;
};

/** Puts a vehicle on another route. It flies or drives there from where it is. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimRouteEffect
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Vehicle;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Route;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimBeliefEffect
{
	GENERATED_BODY()

	/** Who believes it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Subject;
	/** What the belief is about. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Entity;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TMap<FName, FString> Attributes;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimEffects
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TMap<FName, FString> Environment;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimPossessionEffect> Possessions;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimLocationEffect> Locations;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimBeliefEffect> Beliefs;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimRouteEffect> Routes;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FName> Flags;
};

/** How strong a trait is, and the range that runs can move it in. Min equals Max for a known trait, which never moves. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimTrait
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	float Value = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	float Min = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	float Max = 0.f;
};

UENUM(BlueprintType)
enum class ESimInterruptionSource : uint8
{
	Inject,
	Environment,
	Time
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimInterruption
{
	GENERATED_BODY()

	/** The objective the rule is written on. INDEX_NONE: the main objective, so it always applies. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 Owner = INDEX_NONE;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	ESimInterruptionSource Source = ESimInterruptionSource::Environment;
	/** Inject: the keyword tag that triggers it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName KeywordTag;
	/** Environment: fires when this becomes true. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimFormula Condition;
	/** Time: fires from this time on. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 Time = INDEX_NONE;
	/** Resisted when this trait is above ResistAbove. None: never resisted. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName GateTrait;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	float ResistAbove = 0.f;
	/** Index of the objective it starts. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 Target = INDEX_NONE;
	/** True abandons the plan; false returns to the interrupted objective. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	bool bCrisis = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimEffects OnReject;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimObjective
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	/** Why the subject does it, for the player to read. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Reason;
	/** A short line the subject thinks while they do it, for the player to hear. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Thought;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Location;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 After = INDEX_NONE;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 Before = INDEX_NONE;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 Duration = INDEX_NONE;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimFormula CompletionCondition;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName OpensConversation;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	bool bTerminal = false;
	/** Started by an interruption, so the normal order skips it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	bool bInterruptionOnly = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimEffects OnStart;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimEffects OnResolve;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimSubject
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName StartLocation;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Groundedness;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FName> Tags;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TMap<FName, FSimTrait> Traits;

	/** The main objective. Only its Id, Label and Location are used. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimObjective MainObjective;
	/** In order. Empty for a smartObject subject, which stays where it starts. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimObjective> Objectives;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimInterruption> Interruptions;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimObjectStateRule
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimFormula When;
	/** A short line about the object in this state, for the narrator. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Line;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimObject
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName HolderSubject;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName HolderLocation;
	/** The first state whose formula is true is the current one. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimObjectStateRule> States;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimOutcome
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimFormula When;
	/** None: fits any profile. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName RequiredTrait;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	float AtLeast = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	float AtMost = 1.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimEffects Effects;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimConversation
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FName> Participants;
	/** Others who speak in it but aren't there, such as someone on the radio. They don't need to be subjects. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FName> Voices;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Location;
	/** Other locations where it can be heard, over a radio or phone. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FName> HeardAt;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Decides;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 OpenSeconds = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FName> Keywords;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName DefaultOutcome;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimOutcome> Outcomes;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimKeyword
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FName> Tags;
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimProfileTrait
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Low;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString High;
};

/** What one flag says about a subject's trait. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimEvidence
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Flag;
	/** Whose trait it is. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Subject;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Trait;
	/** False: the real axis. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	bool bImaginary = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	float Weight = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Note;
};

UENUM(BlueprintType)
enum class ESimEndingType : uint8
{
	Historical,
	Imaginary,
	DeadEnd
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimEnding
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	ESimEndingType Type = ESimEndingType::DeadEnd;
	/** Unset for the ending that applies when time runs out. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimFormula When;
};

/** A line over the map, for vehicles. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimRoute
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	/** What the vehicle does on it, such as "circle over the bay". */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	/** Latitude and longitude, in degrees. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FVector2D> Points;
	/** How long it takes from the first point to the last, or once around. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 Seconds = 1;
	/** Goes around until the vehicle gets another route. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	bool bLoop = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Groundedness;

	/** Where a vehicle is that began at Start and went on this route for Time seconds, and its course: degrees clockwise from north. */
	FVector2D GetPosition(const FVector2D &Start, float Time, float &OutCourse) const;
};

/** Something that moves over the map, such as the plane that a scene takes place in. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimVehicle
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	/** Where it starts. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Route;
};

/** A point in a cutscene where the scene stops for a moment so the player can plant an idea in someone. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimPrompt
{
	GENERATED_BODY()

	/** Who the idea goes to. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Subject;
	/** It opens while the subject does this objective. None if After is set. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName During;
	/** It opens when this conversation closes. None if During is set. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName After;
	/** What happens on screen then, such as "As he straps on the parachute". */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
};

/** Introduces someone or something, for when the player looks closely at it for the first time. After that, what they think or its state says something: FSimObjective::Thought, FSimObjectStateRule::Line and FSimCrowdState::Line. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimLook
{
	GENERATED_BODY()

	/** A subject, an object or a crowd. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Of;
	/** Who says it: a subject, or None for the narrator. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName By;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Text;
	/** Where the line comes from, or "assumed" if no source says it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Source;
};

/** How a crowd is while the world is like this. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimCrowdState
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	/** Such as "getting restless". */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	/** Unset: always. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimFormula When;
	/** A short line about them, for the narrator. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Line;
};

/** People who are not subjects, such as the passengers, that the player can look at as one. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimCrowd
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	/** The first that fits counts. The last always fits. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimCrowdState> States;
};

/** Conversations that play as one cutscene, each as it opens. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimCutscene
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	/** In the order they usually open. Some may never open, such as one that only follows a planted idea. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FName> Conversations;
	/** Each opens at most once each time the cutscene plays. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimPrompt> Prompts;
};

/** A moment of the story: the clock stops there so the player can look around, until they move on. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimBeat
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	/** When the clock stops, in seconds after the start. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 Time = 0;
	/** Only a moment of the run while the world is like this. Unset: always. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimFormula When;
	/** What the narrator says on the way into it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Transition;
	/** Plays when the player moves on. Its Id is None if the moment has none. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FSimCutscene Required;
	/** The player may watch these before moving on. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimCutscene> Optional;
};

/** Everything a run needs, validated. Subjects, objects, locations and conversations are sorted by Id. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimCase
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Id;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Label;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Suspect;
	/** The real date and local time of second 0. Zero ticks: not set. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FDateTime StartsAt = FDateTime(0);
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	int32 EndTime = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TMap<FName, FString> Environment;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimEnding> Endings;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimSubject> Subjects;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimObject> Objects;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimLocation> Locations;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimRoute> Routes;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimVehicle> Vehicles;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimConversation> Conversations;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimKeyword> Keywords;
	/** The profile that every subject has. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimProfileTrait> ProfileTraits;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimEvidence> Evidence;
	/** The moments of the story, in time order. Empty: the case runs without stopping. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimBeat> Beats;
	/** Introduces each thing the player can look at. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimLook> Looks;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimCrowd> Crowds;

	/** The introduction of a subject, an object or a crowd, or null. */
	const FSimLook *FindLook(FName Of) const
	{
		return Looks.FindByPredicate([Of](const FSimLook &Look) { return Look.Of == Of; });
	}

	/** Finds an item by Id in one of the arrays above, or null. */
	template <typename T>
	static const T *Find(const TArray<T> &Items, FName ItemId)
	{
		return Items.FindByPredicate([ItemId](const T &Item) { return Item.Id == ItemId; });
	}

	/** A subject's trait at the start of a run, after earlier runs raised these flags. */
	FSimTrait GetStartingTrait(FName Subject, FName Trait, const TArray<FName> &EarlierFlags) const;

	/** The time of day, such as 2:54:30 PM, or the time since the start if the case has no date. */
	FString GetTimeText(int32 Time) const;
	/** The date, such as November 24, 1971. Empty if the case has none. */
	FString GetDateText(int32 Time) const;

	/** The first link on the quickest route. Returns false if there is no route, or From is already To. */
	bool FindNextLink(FName From, FName To, FSimLink &OutLink) const;
	/** Whether Location is Area or somewhere inside it. */
	bool IsInside(FName Location, FName Area) const;
	/** The scene that shows a location, or None. */
	FName GetScene(FName Location) const;
};
