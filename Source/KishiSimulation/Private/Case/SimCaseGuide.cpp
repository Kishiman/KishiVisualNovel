#include "Case/SimCaseGuide.h"

#include "Session/SimSession.h"

namespace
{
	/** Alternatives, each a list of things that must all be true. Empty: never. One empty alternative: always. */
	struct FCondition
	{
		TArray<TArray<FString>> Alternatives;

		static FCondition Never() { return FCondition(); }
		static FCondition Always() { return All({}); }
		static FCondition All(const TArray<FString> &Parts)
		{
			FCondition Result;
			Result.Alternatives.Add(Parts);
			return Result;
		}

		bool IsAlways() const { return Alternatives.ContainsByPredicate([](const TArray<FString> &Parts) { return Parts.Num() == 0; }); }

		FCondition And(const FCondition &Other) const
		{
			FCondition Result;
			for (const TArray<FString> &Left : Alternatives)
			{
				for (const TArray<FString> &Right : Other.Alternatives)
				{
					TArray<FString> Parts = Left;
					for (const FString &Part : Right)
					{
						Parts.AddUnique(Part);
					}
					Result.AddAlternative(Parts);
				}
			}
			return Result;
		}

		FCondition Or(const FCondition &Other) const
		{
			FCondition Result = *this;
			for (const TArray<FString> &Parts : Other.Alternatives)
			{
				Result.AddAlternative(Parts);
			}
			return Result;
		}

	private:
		/** Leaves out alternatives that ask for more than another one does. */
		void AddAlternative(const TArray<FString> &Parts)
		{
			const auto Includes = [](const TArray<FString> &More, const TArray<FString> &Less) {
				return !Less.ContainsByPredicate([&More](const FString &Part) { return !More.Contains(Part); });
			};
			if (!Alternatives.ContainsByPredicate([&](const TArray<FString> &Old) { return Includes(Parts, Old); }))
			{
				Alternatives.RemoveAll([&](const TArray<FString> &Old) { return Includes(Old, Parts); });
				Alternatives.Add(Parts);
			}
		}
	};

	FString ClockText(int32 Time)
	{
		return FString::Printf(TEXT("%02d:%02d:%02d"), Time / 3600, Time / 60 % 60, Time % 60);
	}

	FString Percent(float Value)
	{
		return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value * 100.f));
	}

	class FGuideWriter
	{
	public:
		explicit FGuideWriter(const FSimCase &InCase) : Case(InCase) {}

		FString Write();

	private:
		void WriteProfiles();
		void WriteEndings();
		void WriteFlags();
		void WriteInterruptions();
		void WriteConversations();
		void WritePlans();
		void WriteScenes();
		void WriteMoments();

		// Why something happens, traced back to what the player does. Things that happen by themselves are left out.
		FCondition WhyStarted(const FSimSubject &Subject, int32 Objective);
		FCondition WhyResolved(const FSimSubject &Subject, int32 Objective);
		FCondition WhyTriggered(const FSimSubject &Subject, const FSimInterruption &Rule);
		FCondition WhyChosen(const FSimConversation &Conversation, const FSimOutcome &Outcome);
		FCondition WhyTrue(const FSimFormula &Formula, FName Believer);
		/** Every way that effects matching the test come about. */
		FCondition WhyEffect(TFunctionRef<bool(const FSimEffects &Effects)> Matches);
		FCondition Gate(const FSimSubject &Subject, const FSimInterruption &Rule, bool bResisted) const;

		/** Whether the objective can begin before the run ends. */
		bool IsReached(const FSimSubject &Subject, int32 Objective) const;
		/** A moment in the run, in real time and as it is written in the JSON. */
		FString Moment(int32 Time) const { return Case.StartsAt.GetTicks() == 0 ? ClockText(Time) : FString::Printf(TEXT("%s (%s)"), *Case.GetTimeText(Time), *ClockText(Time)); }
		FString Describe(const FSimComparison &Comparison, FName Believer) const;
		FString Describe(const FSimFormula &Formula, FName Believer) const;
		TArray<FString> Describe(const FSimEffects &Effects) const;
		FString DescribeTrigger(const FSimSubject &Subject, const FSimInterruption &Rule, const FSimKeyword *Keyword) const;
		FString DescribeRequirement(const FSimOutcome &Outcome) const;
		FString DescribeTrait(const FSimSubject &Subject, FName Trait) const;

		void Add(const FString &Line) { Text += Line + TEXT("\n"); }
		void AddCondition(const FCondition &Condition);
		void BeginSection(const TCHAR *Title, const TCHAR *Intro);
		void EndSection() { Text = Text.TrimEnd() + TEXT("\n```\n\n"); }

		const FSimCase &Case;
		FString Text;
		/** What happens if nobody interferes. */
		TArray<FName> UntouchedFlags;
		FName UntouchedEnding;
		/** When each conversation first opens if nobody interferes. */
		TMap<FName, int32> UntouchedOpens;
		/** The objectives being traced, so that circular causes end. */
		TArray<const FSimObjective *> Tracing;
	};

	FString FGuideWriter::Write()
	{
		USimSession &Session = *NewObject<USimSession>();
		Session.StartCase(Case);
		while (Session.Step())
		{
		}
		UntouchedFlags = Session.GetFlags();
		UntouchedEnding = Session.GetEnding();
		for (const FSimEvent &Event : Session.GetLog())
		{
			if (Event.Type == ESimEventType::ConversationOpened && !UntouchedOpens.Contains(Event.Id))
			{
				UntouchedOpens.Add(Event.Id, Event.Time);
			}
		}

		Add(FString::Printf(TEXT("# %s: guide to the rules\n"), *Case.Label));
		Add(TEXT("Generated from the JSON files in this folder by `Tools\\Guide.ps1`. Don't edit it: change the JSON and run that again.\n"));
		Add(TEXT("- `IF x THEN y ELSE z`: x makes y happen. Otherwise z does."));
		Add(TEXT("- `y ONLY IF a AND b OR c`: y needs both a and b, or just c. AND goes before OR."));
		Add(TEXT("- `ALWAYS` and `NEVER`: it happens by itself unless the run ends first, or nothing can cause it."));
		Add(TEXT("- `HISTORY`: it also happens when the player does nothing."));
		Add(TEXT("- \"You give\" is the player planting an idea. \"Chooses\" is an outcome picked by the player, or by the person's traits if nobody listens in."));
		Add(TEXT("- Steps of a plan that happen by themselves are left out of the conditions.\n"));
		if (!Case.GetDateText(0).IsEmpty())
		{
			Add(FString::Printf(TEXT("The run starts on %s at %s. Times in brackets are counted from there, as in the JSON.\n"), *Case.GetDateText(0), *Case.GetTimeText(0)));
		}
		WriteProfiles();
		WriteEndings();
		WriteFlags();
		WriteInterruptions();
		WriteConversations();
		WritePlans();
		WriteScenes();
		WriteMoments();
		return Text.TrimEnd() + TEXT("\n");
	}

	void FGuideWriter::WriteScenes()
	{
		TMap<FName, TArray<FString>> Scenes;
		for (const FSimLocation &Location : Case.Locations)
		{
			const FName Scene = Case.GetScene(Location.Id);
			if (!Scene.IsNone())
			{
				Scenes.FindOrAdd(Scene).Add(Location.Id.ToString());
			}
		}
		if (Scenes.Num() == 0)
		{
			return;
		}
		BeginSection(TEXT("Scenes"), TEXT("The player sees one scene at a time, and the others go on without them. Real evidence only counts if they were in its scene, following someone close by, or listened to the conversation."));
		for (const auto &Pair : Scenes)
		{
			Add(FString::Printf(TEXT("SCENE %s: %s"), *Pair.Key.ToString(), *FString::Join(Pair.Value, TEXT(", "))));
		}
		for (const FSimVehicle &Vehicle : Case.Vehicles)
		{
			Add(FString::Printf(TEXT("VEHICLE %s: \"%s\", starts on the route %s"), *Vehicle.Id.ToString(), *Vehicle.Label, *Vehicle.Route.ToString()));
		}
		for (const FSimRoute &Route : Case.Routes)
		{
			Add(FString::Printf(TEXT("ROUTE %s: \"%s\", %d s%s"), *Route.Id.ToString(), *Route.Label, Route.Seconds, Route.bLoop ? TEXT(" for each round") : TEXT("")));
		}
		EndSection();
	}

	void FGuideWriter::WriteMoments()
	{
		if (Case.Beats.Num() == 0)
		{
			return;
		}
		BeginSection(TEXT("Moments"), TEXT("The clock stops at each moment, and the player looks around until they move on. Each cutscene plays its conversations as they open. The time after a conversation is when it opens if nobody interferes. A prompt stops the cutscene so the player can plant an idea in someone. A LOOK is what the player hears on looking closely at someone or something for the first time. After that they hear what a subject thinks, in Plans, or the line of an object's or a crowd's state."));
		for (const FSimLook &Look : Case.Looks)
		{
			Add(FString::Printf(TEXT("LOOK AT %s, %s (%s): \"%s\""), *Look.Of.ToString(), Look.By.IsNone() ? TEXT("narrator") : *Look.By.ToString(), *Look.Source, *Look.Text));
		}
		for (const FSimObject &Object : Case.Objects)
		{
			if (Object.States.ContainsByPredicate([](const FSimObjectStateRule &State) { return !State.Line.IsEmpty(); }))
			{
				Add(TEXT("OBJECT ") + Object.Id.ToString());
				for (const FSimObjectStateRule &State : Object.States)
				{
					Add(FString::Printf(TEXT("  %s: \"%s\""), *State.Id.ToString(), *State.Line));
				}
			}
		}
		for (const FSimCrowd &Crowd : Case.Crowds)
		{
			Add(FString::Printf(TEXT("CROWD %s, the first that fits"), *Crowd.Id.ToString()));
			for (const FSimCrowdState &State : Crowd.States)
			{
				Add(FString::Printf(TEXT("  %s, %s: \"%s\""), *State.Id.ToString(), *State.Label, *State.Line));
				if (State.When.IsSet())
				{
					AddCondition(WhyTrue(State.When, NAME_None));
				}
			}
		}
		const auto AddCutscene = [&](const TCHAR *Kind, const FSimCutscene &Cutscene) {
			Add(FString::Printf(TEXT("  %s %s: \"%s\""), Kind, *Cutscene.Id.ToString(), *Cutscene.Label));
			for (const FName Conversation : Cutscene.Conversations)
			{
				const int32 *Opens = UntouchedOpens.Find(Conversation);
				Add(FString::Printf(TEXT("    %s, %s"), *Conversation.ToString(), Opens ? *Moment(*Opens) : TEXT("only if something makes it open")));
			}
			for (const FSimPrompt &Prompt : Cutscene.Prompts)
			{
				const FString When = Prompt.During.IsNone() ? TEXT("after ") + Prompt.After.ToString() : TEXT("during ") + Prompt.During.ToString();
				Add(FString::Printf(TEXT("    PROMPT \"%s\": an idea for %s, %s"), *Prompt.Label, *Prompt.Subject.ToString(), *When));
			}
		};
		for (const FSimBeat &Beat : Case.Beats)
		{
			Add(FString::Printf(TEXT("MOMENT %s at %s: \"%s\""), *Beat.Id.ToString(), *Moment(Beat.Time), *Beat.Label));
			if (Beat.When.IsSet())
			{
				AddCondition(WhyTrue(Beat.When, NAME_None));
			}
			for (const FSimCutscene &Cutscene : Beat.Optional)
			{
				AddCutscene(TEXT("OPTIONAL"), Cutscene);
			}
			if (!Beat.Required.Id.IsNone())
			{
				AddCutscene(TEXT("THEN"), Beat.Required);
			}
		}
		EndSection();
	}

	void FGuideWriter::BeginSection(const TCHAR *Title, const TCHAR *Intro)
	{
		Add(FString::Printf(TEXT("## %s\n\n%s\n\n```text"), Title, Intro));
	}

	void FGuideWriter::AddCondition(const FCondition &Condition)
	{
		if (Condition.Alternatives.Num() == 0)
		{
			Add(TEXT("  NEVER"));
			return;
		}
		if (Condition.IsAlways())
		{
			Add(TEXT("  ALWAYS"));
			return;
		}
		for (int32 Index = 0; Index < Condition.Alternatives.Num(); ++Index)
		{
			const TArray<FString> &Parts = Condition.Alternatives[Index];
			for (int32 Part = 0; Part < Parts.Num(); ++Part)
			{
				Add((Part > 0 ? TEXT("      AND ") : Index > 0 ? TEXT("  OR      ") : TEXT("  ONLY IF ")) + Parts[Part]);
			}
		}
	}

	void FGuideWriter::WriteProfiles()
	{
		BeginSection(TEXT("Profiles"), TEXT("Everyone has the same traits, from 0% to 100%. The JSON has them from 0 to 1. One with a range can start higher or lower in the next runs, depending on what happened in the earlier ones. Nothing changes a trait during a run."));
		for (const FSimProfileTrait &Trait : Case.ProfileTraits)
		{
			Add(FString::Printf(TEXT("TRAIT %s: from \"%s\" to \"%s\""), *Trait.Id.ToString(), *Trait.Low, *Trait.High));
			for (const FSimSubject &Subject : Case.Subjects)
			{
				const FSimTrait Value = Subject.Traits.FindRef(Trait.Id);
				Add(FString::Printf(TEXT("  %s %s%s"), *Subject.Id.ToString(), *Percent(Value.Value), Value.Max > Value.Min ? *FString::Printf(TEXT(", can be %s to %s"), *Percent(Value.Min), *Percent(Value.Max)) : TEXT("")));
			}
			Add(TEXT(""));
		}
		EndSection();
	}

	void FGuideWriter::WriteEndings()
	{
		BeginSection(TEXT("Endings"), TEXT("Checked from top to bottom."));
		const TCHAR *const Types[] = {TEXT("historical"), TEXT("imaginary"), TEXT("dead end")};
		for (const FSimEnding &Ending : Case.Endings)
		{
			Add(FString::Printf(TEXT("ENDING %s (%s): \"%s\"%s"), *Ending.Id.ToString(), Types[static_cast<int32>(Ending.Type)], *Ending.Label, Ending.Id == UntouchedEnding ? TEXT("  HISTORY") : TEXT("")));
			AddCondition(Ending.When.IsSet() ? WhyTrue(Ending.When, NAME_None) : FCondition::All({FString::Printf(TEXT("no other ending is reached by %s"), *Moment(Case.EndTime))}));
			Add(TEXT(""));
		}
		EndSection();
	}

	void FGuideWriter::WriteFlags()
	{
		BeginSection(TEXT("Flags"), TEXT("What counts as evidence, and how to get it. Real evidence also has to be seen by the player. Imaginary evidence moves the trait by as much as it shows, from the next run on. Each flag counts once."));
		TArray<FName> Flags;
		for (const FSimEvidence &Evidence : Case.Evidence)
		{
			Flags.AddUnique(Evidence.Flag);
		}
		WhyEffect([&Flags](const FSimEffects &Effects) {
			for (const FName Flag : Effects.Flags)
			{
				Flags.AddUnique(Flag);
			}
			return false;
		});
		for (const FName Flag : Flags)
		{
			Add(FString::Printf(TEXT("FLAG %s%s"), *Flag.ToString(), UntouchedFlags.Contains(Flag) ? TEXT("  HISTORY") : TEXT("")));
			AddCondition(WhyEffect([Flag](const FSimEffects &Effects) { return Effects.Flags.Contains(Flag); }));
			for (const FSimEvidence &Evidence : Case.Evidence)
			{
				if (Evidence.Flag == Flag)
				{
					const auto Signed = [](float Value) { return (Value > 0.f ? TEXT("+") : TEXT("")) + Percent(Value); };
					const FString Axis = Evidence.bImaginary ? TEXT("imaginary") : TEXT("real");
					Add(FString::Printf(TEXT("  SHOWS %s's %s %s (%s): %s"), *Evidence.Subject.ToString(), *Evidence.Trait.ToString(), *Signed(Evidence.Weight), *Axis, *Evidence.Note));
				}
			}
			Add(TEXT(""));
		}
		EndSection();
	}

	void FGuideWriter::WriteInterruptions()
	{
		BeginSection(TEXT("Ideas and interruptions"), TEXT("What can change someone's plan."));
		TArray<FName> Used;
		for (const FSimSubject &Subject : Case.Subjects)
		{
			for (const FSimInterruption &Rule : Subject.Interruptions)
			{
				if (!IsReached(Subject, Rule.Owner))
				{
					continue;
				}
				TArray<const FSimKeyword *> Keywords;
				for (const FSimKeyword &Keyword : Case.Keywords)
				{
					if (Rule.Source == ESimInterruptionSource::Inject && Keyword.Tags.Contains(Rule.KeywordTag))
					{
						Keywords.Add(&Keyword);
						Used.AddUnique(Keyword.Id);
					}
				}
				if (Rule.Source != ESimInterruptionSource::Inject)
				{
					Keywords.Add(nullptr);
				}
				for (const FSimKeyword *Keyword : Keywords)
				{
					Add(TEXT("IF ") + DescribeTrigger(Subject, Rule, Keyword));
					if (!Rule.GateTrait.IsNone())
					{
						Add(FString::Printf(TEXT("  AND %s's %s is at most %s  (%s)"), *Subject.Id.ToString(), *Rule.GateTrait.ToString(), *Percent(Rule.ResistAbove), *DescribeTrait(Subject, Rule.GateTrait)));
					}
					const FSimObjective &Target = Subject.Objectives[Rule.Target];
					Add(FString::Printf(TEXT("THEN %s starts %s: \"%s\""), *Subject.Id.ToString(), *Target.Id.ToString(), *Target.Label));
					Add(Rule.bCrisis ? TEXT("  AND drops the old plan for good") : TEXT("  AND goes back to the old plan afterwards"));
					const TArray<FString> Rejected = Describe(Rule.OnReject);
					if (Rejected.Num() > 0)
					{
						Add(TEXT("ELSE ") + FString::Join(Rejected, TEXT("\n  AND ")));
					}
					Add(TEXT(""));
				}
			}
		}
		for (const FSimKeyword &Keyword : Case.Keywords)
		{
			TArray<FString> Sources;
			for (const FSimConversation &Conversation : Case.Conversations)
			{
				if (Conversation.Keywords.Contains(Keyword.Id))
				{
					Sources.Add(Conversation.Id.ToString());
				}
			}
			Add(FString::Printf(TEXT("IDEA %s (\"%s\") HEARD IN %s%s"), *Keyword.Id.ToString(), *Keyword.Label, Sources.Num() > 0 ? *FString::Join(Sources, TEXT(" OR ")) : TEXT("nothing"),
				Used.Contains(Keyword.Id) ? TEXT("") : TEXT(", but it works on nobody")));
		}
		EndSection();
	}

	void FGuideWriter::WriteConversations()
	{
		BeginSection(TEXT("Conversations"), TEXT("A choice that needs a trait is locked while the trait is too low or too high. The choice itself never changes that trait, so other actions in earlier runs have to unlock it."));
		for (const FSimConversation &Conversation : Case.Conversations)
		{
			TArray<FString> Participants;
			for (const FName Participant : Conversation.Participants)
			{
				Participants.Add(Participant.ToString());
			}
			FString Voices;
			for (const FName Voice : Conversation.Voices)
			{
				Voices += FString::Printf(TEXT(". %s is only heard"), *Voice.ToString());
			}
			for (const FName Place : Conversation.HeardAt)
			{
				Voices += FString::Printf(TEXT(". Also heard in %s"), *Place.ToString());
			}
			Add(FString::Printf(TEXT("CONVERSATION %s: \"%s\", open for %d seconds"), *Conversation.Id.ToString(), *Conversation.Label, Conversation.OpenSeconds));
			FCondition Opens;
			for (const FSimSubject &Subject : Case.Subjects)
			{
				for (int32 Index = 0; Index < Subject.Objectives.Num(); ++Index)
				{
					if (Subject.Objectives[Index].OpensConversation == Conversation.Id)
					{
						Opens = Opens.Or(WhyStarted(Subject, Index));
					}
				}
			}
			AddCondition(Opens);
			Add(FString::Printf(TEXT("  NEEDS %s in %s. %s decides%s"), *FString::Join(Participants, TEXT(" AND ")), *Conversation.Location.ToString(), *Conversation.Decides.ToString(), *Voices));
			for (const FSimOutcome &Outcome : Conversation.Outcomes)
			{
				Add(FString::Printf(TEXT("  CHOICE %s: \"%s\"%s"), *Outcome.Id.ToString(), *Outcome.Label, Outcome.Id == Conversation.DefaultOutcome ? TEXT("  (default)") : TEXT("")));
				if (Outcome.When.IsSet())
				{
					Add(TEXT("    ONLY IF ") + Describe(Outcome.When, Conversation.Decides));
				}
				const FSimSubject *Decides = FSimCase::Find(Case.Subjects, Conversation.Decides);
				if (!Outcome.RequiredTrait.IsNone() && Decides)
				{
					Add(FString::Printf(TEXT("    %s %s  (%s)"), Outcome.When.IsSet() ? TEXT("    AND") : TEXT("ONLY IF"), *DescribeRequirement(Outcome), *DescribeTrait(*Decides, Outcome.RequiredTrait)));
				}
				const TArray<FString> Effects = Describe(Outcome.Effects);
				Add(TEXT("    THEN ") + (Effects.Num() > 0 ? FString::Join(Effects, TEXT("\n     AND ")) : TEXT("nothing changes")));
			}
			Add(TEXT(""));
		}
		EndSection();
	}

	void FGuideWriter::WritePlans()
	{
		BeginSection(TEXT("Plans"), TEXT("What everyone does, in order. Steps marked with * only start through an interruption."));
		for (const FSimSubject &Subject : Case.Subjects)
		{
			Add(FString::Printf(TEXT("PLAN OF %s%s"), *Subject.Id.ToString(), Subject.Objectives.Num() > 0 ? *FString::Printf(TEXT(": \"%s\""), *Subject.MainObjective.Label) : TEXT(": stays where they are")));
			TArray<FString> Later;
			int32 Step = 0;
			for (int32 Index = 0; Index < Subject.Objectives.Num(); ++Index)
			{
				const FSimObjective &Objective = Subject.Objectives[Index];
				if (!IsReached(Subject, Index))
				{
					Later.Add(Objective.Id.ToString());
					continue;
				}
				FString Line = FString::Printf(TEXT("  %s %s: \"%s\""), Objective.bInterruptionOnly ? TEXT(" *") : *FString::Printf(TEXT("%d."), ++Step), *Objective.Id.ToString(), *Objective.Label);
				if (!Objective.Location.IsNone())
				{
					Line += TEXT(" AT ") + Objective.Location.ToString();
				}
				Add(Line);
				if (!Objective.Thought.IsEmpty())
				{
					Add(FString::Printf(TEXT("       THINKS \"%s\""), *Objective.Thought));
				}
				TArray<FString> Ends;
				if (Objective.Duration != INDEX_NONE)
				{
					Ends.Add(FString::Printf(TEXT("%s have passed there"), *ClockText(Objective.Duration)));
				}
				if (Objective.Before != INDEX_NONE)
				{
					Ends.Add(TEXT("it is ") + Moment(Objective.Before));
				}
				if (Objective.CompletionCondition.IsSet())
				{
					Ends.Add(Describe(Objective.CompletionCondition, Subject.Id));
				}
				if (!Objective.OpensConversation.IsNone())
				{
					Ends.Add(FString::Printf(TEXT("the conversation %s is over"), *Objective.OpensConversation.ToString()));
				}
				if (Objective.After != INDEX_NONE)
				{
					Add(TEXT("       NOT BEFORE ") + Moment(Objective.After));
				}
				const TArray<FString> Starts = Describe(Objective.OnStart);
				if (Starts.Num() > 0)
				{
					Add(TEXT("       AT THE START ") + FString::Join(Starts, TEXT("\n         AND ")));
				}
				Add(TEXT("       UNTIL ") + (Ends.Num() > 0 ? FString::Join(Ends, TEXT(" OR ")) : TEXT("the run ends")));
				const TArray<FString> Resolves = Describe(Objective.OnResolve);
				if (Resolves.Num() > 0)
				{
					Add(TEXT("       THEN ") + FString::Join(Resolves, TEXT("\n         AND ")));
				}
			}
			if (Later.Num() > 0)
			{
				Add(FString::Printf(TEXT("  After the run ends at %s: %s"), *Moment(Case.EndTime), *FString::Join(Later, TEXT(", "))));
			}
			Add(TEXT(""));
		}
		EndSection();
	}

	FCondition FGuideWriter::WhyStarted(const FSimSubject &Subject, int32 Index)
	{
		const FSimObjective &Objective = Subject.Objectives[Index];
		if (!IsReached(Subject, Index))
		{
			return FCondition::Never();
		}
		FCondition Result = FCondition::Always();
		if (Objective.bInterruptionOnly)
		{
			if (Tracing.Contains(&Objective))
			{
				return FCondition::Never(); // It can't be its own cause.
			}
			Tracing.Add(&Objective);
			Result = FCondition::Never();
			for (const FSimInterruption &Rule : Subject.Interruptions)
			{
				if (Rule.Target == Index)
				{
					Result = Result.Or(WhyTriggered(Subject, Rule).And(Gate(Subject, Rule, false)));
				}
			}
			Tracing.Pop();
			return Result;
		}
		// Steps after one that was dropped for good never start.
		for (const FSimInterruption &Rule : Subject.Interruptions)
		{
			if (Rule.bCrisis && Rule.Owner != INDEX_NONE && Rule.Owner < Index)
			{
				Result = Result.And(FCondition::All({FString::Printf(TEXT("%s never starts %s"), *Subject.Id.ToString(), *Subject.Objectives[Rule.Target].Id.ToString())}));
			}
		}
		return Result;
	}

	FCondition FGuideWriter::WhyResolved(const FSimSubject &Subject, int32 Index)
	{
		FCondition Result = WhyStarted(Subject, Index);
		for (const FSimInterruption &Rule : Subject.Interruptions)
		{
			if (Rule.bCrisis && Rule.Owner == Index)
			{
				Result = Result.And(FCondition::All({FString::Printf(TEXT("%s never starts %s"), *Subject.Id.ToString(), *Subject.Objectives[Rule.Target].Id.ToString())}));
			}
		}
		return Result;
	}

	FCondition FGuideWriter::WhyTriggered(const FSimSubject &Subject, const FSimInterruption &Rule)
	{
		FCondition Result = FCondition::Never();
		if (Rule.Source == ESimInterruptionSource::Inject)
		{
			for (const FSimKeyword &Keyword : Case.Keywords)
			{
				if (Keyword.Tags.Contains(Rule.KeywordTag))
				{
					Result = Result.Or(FCondition::All({DescribeTrigger(Subject, Rule, &Keyword)}));
				}
			}
		}
		else if (Rule.Source == ESimInterruptionSource::Environment)
		{
			Result = WhyTrue(Rule.Condition, Subject.Id);
		}
		else if (Rule.Time < Case.EndTime)
		{
			Result = FCondition::Always();
		}
		return Rule.Owner == INDEX_NONE ? Result : Result.And(WhyStarted(Subject, Rule.Owner));
	}

	FCondition FGuideWriter::Gate(const FSimSubject &Subject, const FSimInterruption &Rule, bool bResisted) const
	{
		const FSimTrait *Trait = Subject.Traits.Find(Rule.GateTrait);
		if (!Trait)
		{
			return bResisted ? FCondition::Never() : FCondition::Always();
		}
		if (Trait->Max <= Rule.ResistAbove || Trait->Min > Rule.ResistAbove)
		{
			return (Trait->Min > Rule.ResistAbove) == bResisted ? FCondition::Always() : FCondition::Never();
		}
		return FCondition::All({FString::Printf(TEXT("%s's %s is %s %s"), *Subject.Id.ToString(), *Rule.GateTrait.ToString(), bResisted ? TEXT("above") : TEXT("at most"), *Percent(Rule.ResistAbove))});
	}

	FCondition FGuideWriter::WhyChosen(const FSimConversation &Conversation, const FSimOutcome &Outcome)
	{
		FCondition Result = FCondition::Never();
		for (const FSimSubject &Subject : Case.Subjects)
		{
			for (int32 Index = 0; Index < Subject.Objectives.Num(); ++Index)
			{
				if (Subject.Objectives[Index].OpensConversation == Conversation.Id)
				{
					Result = Result.Or(WhyStarted(Subject, Index));
				}
			}
		}
		if (Outcome.When.IsSet())
		{
			Result = Result.And(WhyTrue(Outcome.When, Conversation.Decides));
		}
		if (Conversation.Outcomes.Num() > 1)
		{
			const FString Needs = Outcome.RequiredTrait.IsNone() ? FString() : FString::Printf(TEXT(" (needs %s)"), *DescribeRequirement(Outcome));
			Result = Result.And(FCondition::All({FString::Printf(TEXT("%s chooses \"%s\" in %s%s"), *Conversation.Decides.ToString(), *Outcome.Label, *Conversation.Id.ToString(), *Needs)}));
		}
		return Result;
	}

	FCondition FGuideWriter::WhyTrue(const FSimFormula &Formula, FName Believer)
	{
		FCondition Result = FCondition::Never();
		FCondition Alternative = FCondition::Never();
		for (const FSimComparison &Comparison : Formula.Comparisons)
		{
			if (Comparison.bStartsAlternative)
			{
				Result = Result.Or(Alternative);
				Alternative = FCondition::Always();
			}
			const bool bEnvironment = Comparison.Operand == ESimOperand::Environment;
			const FString *Start = bEnvironment ? Case.Environment.Find(Comparison.Attribute) : nullptr;
			if (Comparison.bNotEqual || (Start && Start->Equals(Comparison.Value, ESearchCase::IgnoreCase)))
			{
				// It starts out true or depends on what doesn't happen, so there is no single cause to trace.
				Alternative = Alternative.And(FCondition::All({Describe(Comparison, Believer)}));
				continue;
			}
			Alternative = Alternative.And(WhyEffect([&](const FSimEffects &Effects) {
				if (bEnvironment)
				{
					const FString *Value = Effects.Environment.Find(Comparison.Attribute);
					return Value && Value->Equals(Comparison.Value, ESearchCase::IgnoreCase);
				}
				return Effects.Beliefs.ContainsByPredicate([&](const FSimBeliefEffect &Belief) {
					const FString *Value = Belief.Attributes.Find(Comparison.Attribute);
					return Belief.Subject == Believer && Belief.Entity == Comparison.Entity && Value && Value->Equals(Comparison.Value, ESearchCase::IgnoreCase);
				});
			}));
		}
		return Result.Or(Alternative);
	}

	FCondition FGuideWriter::WhyEffect(TFunctionRef<bool(const FSimEffects &Effects)> Matches)
	{
		FCondition Result = FCondition::Never();
		for (const FSimSubject &Subject : Case.Subjects)
		{
			for (int32 Index = 0; Index < Subject.Objectives.Num(); ++Index)
			{
				if (!IsReached(Subject, Index))
				{
					continue;
				}
				if (Matches(Subject.Objectives[Index].OnStart))
				{
					Result = Result.Or(WhyStarted(Subject, Index));
				}
				if (Matches(Subject.Objectives[Index].OnResolve))
				{
					Result = Result.Or(WhyResolved(Subject, Index));
				}
			}
			for (const FSimInterruption &Rule : Subject.Interruptions)
			{
				if (IsReached(Subject, Rule.Owner) && Matches(Rule.OnReject))
				{
					Result = Result.Or(WhyTriggered(Subject, Rule).And(Gate(Subject, Rule, true)));
				}
			}
		}
		for (const FSimConversation &Conversation : Case.Conversations)
		{
			for (const FSimOutcome &Outcome : Conversation.Outcomes)
			{
				if (Matches(Outcome.Effects))
				{
					Result = Result.Or(WhyChosen(Conversation, Outcome));
				}
			}
		}
		return Result;
	}

	bool FGuideWriter::IsReached(const FSimSubject &Subject, int32 Objective) const
	{
		if (Objective == INDEX_NONE || Subject.Objectives[Objective].bInterruptionOnly)
		{
			return true;
		}
		for (int32 Index = 0; Index <= Objective; ++Index)
		{
			if (!Subject.Objectives[Index].bInterruptionOnly && Subject.Objectives[Index].After >= Case.EndTime)
			{
				return false;
			}
		}
		return true;
	}

	FString FGuideWriter::Describe(const FSimComparison &Comparison, FName Believer) const
	{
		const TCHAR *Verb = Comparison.bNotEqual ? TEXT("is not") : TEXT("is");
		if (Comparison.Operand == ESimOperand::Environment)
		{
			return FString::Printf(TEXT("%s %s %s"), *Comparison.Attribute.ToString(), Verb, *Comparison.Value);
		}
		return FString::Printf(TEXT("%s believes %s.%s %s %s"), *Believer.ToString(), *Comparison.Entity.ToString(), *Comparison.Attribute.ToString(), Verb, *Comparison.Value);
	}

	FString FGuideWriter::Describe(const FSimFormula &Formula, FName Believer) const
	{
		FString Result;
		for (const FSimComparison &Comparison : Formula.Comparisons)
		{
			Result += (Result.IsEmpty() ? TEXT("") : Comparison.bStartsAlternative ? TEXT(" OR ") : TEXT(" AND ")) + Describe(Comparison, Believer);
		}
		return Result;
	}

	TArray<FString> FGuideWriter::Describe(const FSimEffects &Effects) const
	{
		TArray<FString> Result;
		for (const FName Flag : Effects.Flags)
		{
			Result.Add(TEXT("flag ") + Flag.ToString());
		}
		for (const auto &Pair : Effects.Environment)
		{
			Result.Add(FString::Printf(TEXT("%s becomes %s"), *Pair.Key.ToString(), *Pair.Value));
		}
		for (const FSimPossessionEffect &Possession : Effects.Possessions)
		{
			Result.Add(FString::Printf(TEXT("%s goes to %s"), *Possession.Object.ToString(), *(Possession.Subject.IsNone() ? Possession.Location : Possession.Subject).ToString()));
		}
		for (const FSimRouteEffect &Route : Effects.Routes)
		{
			Result.Add(FString::Printf(TEXT("%s takes the route %s"), *Route.Vehicle.ToString(), *Route.Route.ToString()));
		}
		for (const FSimLocationEffect &Location : Effects.Locations)
		{
			Result.Add(Location.Location.IsNone() ? FString::Printf(TEXT("%s leaves the map"), *Location.Subject.ToString()) : FString::Printf(TEXT("%s moves to %s"), *Location.Subject.ToString(), *Location.Location.ToString()));
		}
		for (const FSimBeliefEffect &Belief : Effects.Beliefs)
		{
			for (const auto &Pair : Belief.Attributes)
			{
				Result.Add(FString::Printf(TEXT("%s believes %s.%s is %s"), *Belief.Subject.ToString(), *Belief.Entity.ToString(), *Pair.Key.ToString(), *Pair.Value));
			}
		}
		return Result;
	}

	FString FGuideWriter::DescribeTrigger(const FSimSubject &Subject, const FSimInterruption &Rule, const FSimKeyword *Keyword) const
	{
		const FString During = Rule.Owner == INDEX_NONE ? FString() : TEXT(" during ") + Subject.Objectives[Rule.Owner].Id.ToString();
		if (Keyword)
		{
			return FString::Printf(TEXT("you give %s \"%s\"%s"), *Subject.Id.ToString(), *Keyword->Label, *During);
		}
		return (Rule.Source == ESimInterruptionSource::Time ? TEXT("it is ") + Moment(Rule.Time) : Describe(Rule.Condition, Subject.Id)) + During;
	}

	FString FGuideWriter::DescribeRequirement(const FSimOutcome &Outcome) const
	{
		TArray<FString> Limits;
		if (Outcome.AtLeast > 0.f)
		{
			Limits.Add(TEXT("at least ") + Percent(Outcome.AtLeast));
		}
		if (Outcome.AtMost < 1.f)
		{
			Limits.Add(TEXT("at most ") + Percent(Outcome.AtMost));
		}
		return Outcome.RequiredTrait.ToString() + TEXT(" ") + FString::Join(Limits, TEXT(" and "));
	}

	FString FGuideWriter::DescribeTrait(const FSimSubject &Subject, FName Name) const
	{
		const FSimTrait Trait = Subject.Traits.FindRef(Name);
		return Trait.Max > Trait.Min ? FString::Printf(TEXT("starts at %s, can be %s to %s"), *Percent(Trait.Value), *Percent(Trait.Min), *Percent(Trait.Max)) : FString::Printf(TEXT("it is always %s"), *Percent(Trait.Value));
	}
}

FString FSimCaseGuide::Write(const FSimCase &Case)
{
	return FGuideWriter(Case).Write();
}
