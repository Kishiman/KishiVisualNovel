#include "Case/SimCaseLoader.h"

#include "Algo/AnyOf.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	/** A JSON object that knows where it is, so every problem can be reported with its file and field. */
	class FJsonView
	{
	public:
		FJsonView(const TSharedPtr<FJsonObject> &InObject, const FString &InWhere, TArray<FString> &InErrors)
			: Object(InObject), Where(InWhere), Errors(&InErrors)
		{
			if (!Object.IsValid())
			{
				Object = MakeShared<FJsonObject>();
			}
		}

		void Error(const FString &Message) const { Errors->Add(Where + TEXT(": ") + Message); }

		/** Reports any field not in the list, which catches misspelled names. */
		void Allow(std::initializer_list<const TCHAR *> Keys) const
		{
			for (const auto &Pair : Object->Values)
			{
				const bool bKnown = Pair.Key == TEXT("_comment") || Algo::AnyOf(Keys, [&](const TCHAR *Key) { return Pair.Key.Equals(Key, ESearchCase::CaseSensitive); });
				if (!bKnown)
				{
					Error(FString::Printf(TEXT("unknown field \"%s\""), *Pair.Key));
				}
			}
		}

		bool Has(const TCHAR *Key) const { return Object->Values.Contains(Key); }

		FString String(const TCHAR *Key, bool bRequired = false) const
		{
			const TSharedPtr<FJsonValue> Value = Get(Key, EJson::String, TEXT("text"), bRequired);
			const FString Result = Value.IsValid() ? Value->AsString() : FString();
			if (Value.IsValid() && bRequired && Result.IsEmpty())
			{
				Error(FString::Printf(TEXT("\"%s\" is empty"), Key));
			}
			return Result;
		}

		FName Name(const TCHAR *Key, bool bRequired = false) const { return FName(*String(Key, bRequired)); }

		float Number(const TCHAR *Key, float Default, bool bRequired = false) const
		{
			const TSharedPtr<FJsonValue> Value = Get(Key, EJson::Number, TEXT("a number"), bRequired);
			return Value.IsValid() ? static_cast<float>(Value->AsNumber()) : Default;
		}

		/** A whole number of seconds, at least 1. */
		int32 Seconds(const TCHAR *Key) const
		{
			const float Value = Number(Key, 1.f, true);
			if (Value < 1.f || Value > 86400.f || Value != FMath::FloorToFloat(Value))
			{
				Error(FString::Printf(TEXT("\"%s\" must be a whole number of seconds, at least 1"), Key));
				return 1;
			}
			return static_cast<int32>(Value);
		}

		bool Bool(const TCHAR *Key) const
		{
			const TSharedPtr<FJsonValue> Value = Get(Key, EJson::Boolean, TEXT("true or false"), false);
			return Value.IsValid() && Value->AsBool();
		}

		/** HH:MM:SS in seconds, or INDEX_NONE. */
		int32 Time(const TCHAR *Key, bool bRequired = false) const
		{
			const FString Text = String(Key, bRequired);
			if (Text.IsEmpty())
			{
				return INDEX_NONE;
			}
			TArray<FString> Parts;
			Text.ParseIntoArray(Parts, TEXT(":"), false);
			const bool bTwoDigits = !Parts.ContainsByPredicate([](const FString &Part) { return Part.Len() != 2 || !FChar::IsDigit(Part[0]) || !FChar::IsDigit(Part[1]); });
			if (Parts.Num() != 3 || !bTwoDigits || FCString::Atoi(*Parts[1]) > 59 || FCString::Atoi(*Parts[2]) > 59)
			{
				Error(FString::Printf(TEXT("\"%s\" must be a time written HH:MM:SS, not \"%s\""), Key, *Text));
				return INDEX_NONE;
			}
			return FCString::Atoi(*Parts[0]) * 3600 + FCString::Atoi(*Parts[1]) * 60 + FCString::Atoi(*Parts[2]);
		}

		TArray<FName> Names(const TCHAR *Key, bool bRequired = false) const
		{
			TArray<FName> Result;
			const TSharedPtr<FJsonValue> Value = Get(Key, EJson::Array, TEXT("a list"), bRequired);
			if (!Value.IsValid())
			{
				return Result;
			}
			for (const TSharedPtr<FJsonValue> &Item : Value->AsArray())
			{
				if (Item->Type != EJson::String || Item->AsString().IsEmpty())
				{
					Error(FString::Printf(TEXT("\"%s\" must only contain text"), Key));
					continue;
				}
				const FName ItemName(*Item->AsString());
				if (Result.Contains(ItemName))
				{
					Error(FString::Printf(TEXT("\"%s\" lists \"%s\" twice"), Key, *ItemName.ToString()));
					continue;
				}
				Result.Add(ItemName);
			}
			return Result;
		}

		TMap<FName, FString> Strings(const TCHAR *Key, bool bRequired = false) const
		{
			TMap<FName, FString> Result;
			const TSharedPtr<FJsonValue> Value = Get(Key, EJson::Object, TEXT("an object"), bRequired);
			if (!Value.IsValid())
			{
				return Result;
			}
			for (const auto &Pair : Value->AsObject()->Values)
			{
				if (Pair.Value->Type != EJson::String)
				{
					Error(FString::Printf(TEXT("\"%s.%s\" must be text, in quotes"), Key, *Pair.Key));
					continue;
				}
				Result.Add(FName(*Pair.Key), Pair.Value->AsString());
			}
			return Result;
		}

		/** The object under Key. Missing gives an empty one. */
		FJsonView Child(const TCHAR *Key, bool bRequired = false) const
		{
			const TSharedPtr<FJsonValue> Value = Get(Key, EJson::Object, TEXT("an object"), bRequired);
			TSharedPtr<FJsonObject> ChildObject;
			if (Value.IsValid())
			{
				ChildObject = Value->AsObject();
			}
			return FJsonView(ChildObject, Where + TEXT(" > ") + Key, *Errors);
		}

		TArray<FJsonView> Children(const TCHAR *Key, bool bRequired = false) const
		{
			TArray<FJsonView> Result;
			const TSharedPtr<FJsonValue> Value = Get(Key, EJson::Array, TEXT("a list"), bRequired);
			if (!Value.IsValid())
			{
				return Result;
			}
			for (const TSharedPtr<FJsonValue> &Item : Value->AsArray())
			{
				FString Label = FString::Printf(TEXT("%s[%d]"), Key, Result.Num());
				if (Item->Type != EJson::Object)
				{
					Error(Label + TEXT(" must be an object"));
					continue;
				}
				FString ItemId;
				if (Item->AsObject()->TryGetStringField(TEXT("id"), ItemId))
				{
					Label = ItemId;
				}
				Result.Add(FJsonView(Item->AsObject(), Where + TEXT(" > ") + Label, *Errors));
			}
			return Result;
		}

		TSharedPtr<FJsonObject> Object;
		FString Where;

	private:
		TSharedPtr<FJsonValue> Get(const TCHAR *Key, EJson Type, const TCHAR *TypeName, bool bRequired) const
		{
			const TSharedPtr<FJsonValue> *Value = Object->Values.Find(Key);
			if (!Value)
			{
				if (bRequired)
				{
					Error(FString::Printf(TEXT("\"%s\" is missing"), Key));
				}
				return nullptr;
			}
			if ((*Value)->Type != Type)
			{
				Error(FString::Printf(TEXT("\"%s\" must be %s"), Key, TypeName));
				return nullptr;
			}
			return *Value;
		}

		TArray<FString> *Errors;
	};

	/** What a formula may read, by where it is written. */
	enum class EFormulaScope
	{
		World,
		Subject,
		Object
	};

	class FCaseReader
	{
	public:
		FCaseReader(const FString &InFolder, TArray<FString> &InErrors) : Folder(InFolder), Errors(InErrors) {}

		FSimCase Case;

		void Read()
		{
			const FJsonView CaseView = File(TEXT("Case.json"));
			const FJsonView KeywordsView = File(TEXT("Keywords.json"));
			const FJsonView ProfilingView = File(TEXT("Profiling.json"));
			// Cases share the one in the folder above, unless they have their own.
			const FJsonView TraitsView = File(IFileManager::Get().FileExists(*(Folder / TEXT("Traits.json"))) ? TEXT("Traits.json") : TEXT("../Traits.json"));
			if (Errors.Num() > 0)
			{
				return; // Everything refers to these, so going on would only bury the real error.
			}

			KnownSubjects = FileIds(TEXT("Subjects"));
			KnownObjects = FileIds(TEXT("Objects"));
			KnownLocations = FileIds(TEXT("Locations"));
			KnownConversations = FileIds(TEXT("Conversations"));
			KnownRulesets = FileIds(TEXT("Rulesets"));
			LoadedSubjects = CaseView.Names(TEXT("subjects"), true);
			LoadedObjects = CaseView.Names(TEXT("objects"), true);
			LoadedSubjects.Sort(FNameLexicalLess());
			LoadedObjects.Sort(FNameLexicalLess());

			// In this order, because each part refers to the ones before it.
			ReadCase(CaseView);
			if (IFileManager::Get().FileExists(*(Folder / TEXT("Routes.json"))))
			{
				ReadRoutes(File(TEXT("Routes.json")));
			}
			ReadKeywords(KeywordsView);
			ReadTraits(TraitsView);
			ReadProfiling(ProfilingView);
			for (const FName Id : KnownLocations)
			{
				ReadLocation(ItemFile(TEXT("Locations"), Id));
			}
			FinishLocations();
			for (const FName Id : LoadedObjects)
			{
				if (KnownObjects.Contains(Id))
				{
					ReadObject(ItemFile(TEXT("Objects"), Id));
				}
			}
			for (const FName Id : LoadedSubjects)
			{
				if (KnownSubjects.Contains(Id))
				{
					ReadSubject(ItemFile(TEXT("Subjects"), Id));
				}
			}
			for (const FName Id : KnownConversations)
			{
				ReadConversation(ItemFile(TEXT("Conversations"), Id));
			}
			CheckProfiling();
			CheckBeliefs();
			if (IFileManager::Get().FileExists(*(Folder / TEXT("Beats.json"))))
			{
				ReadBeats(File(TEXT("Beats.json")));
			}
		}

	private:
		const FString Folder;
		TArray<FString> &Errors;

		/** Every item with a file. Effects may name one that is not loaded, but not one that does not exist. */
		TArray<FName> KnownSubjects, KnownObjects, KnownLocations, KnownConversations, KnownRulesets;
		TArray<FName> LoadedSubjects, LoadedObjects;

		struct FBeliefRead
		{
			FString Where;
			FName Observer;
			FSimComparison Comparison;
		};
		TArray<FBeliefRead> BeliefReads;
		TArray<FSimBeliefEffect> BeliefWrites;

		TArray<FName> FileIds(const TCHAR *SubFolder) const
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *(Folder / SubFolder / TEXT("*.json")), true, false);
			TArray<FName> Ids;
			for (const FString &FileName : Files)
			{
				Ids.Add(FName(*FPaths::GetBaseFilename(FileName)));
			}
			Ids.Sort(FNameLexicalLess());
			return Ids;
		}

		FJsonView File(const FString &Path)
		{
			TSharedPtr<FJsonObject> Object;
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *(Folder / Path)))
			{
				Errors.Add(FString::Printf(TEXT("%s: can't read the file in %s"), *Path, *Folder));
			}
			else
			{
				const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
				if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
				{
					Errors.Add(FString::Printf(TEXT("%s: invalid JSON. %s"), *Path, *Reader->GetErrorMessage()));
					Object.Reset();
				}
			}
			return FJsonView(Object, Path, Errors);
		}

		FJsonView ItemFile(const TCHAR *SubFolder, FName Id)
		{
			const FJsonView View = File(FString(SubFolder) / Id.ToString() + TEXT(".json"));
			if (View.Name(TEXT("id"), true) != Id)
			{
				View.Error(TEXT("\"id\" must match the file name"));
			}
			return View;
		}

		static void CheckId(const FJsonView &View, const TCHAR *Kind, FName Id, const TArray<FName> &Known)
		{
			if (!Id.IsNone() && !Known.Contains(Id))
			{
				View.Error(FString::Printf(TEXT("there is no %s \"%s\""), Kind, *Id.ToString()));
			}
		}

		template <typename T>
		static void CheckNewId(const FJsonView &View, const TArray<T> &Existing, FName Id)
		{
			if (!Id.IsNone() && FSimCase::Find(Existing, Id))
			{
				View.Error(FString::Printf(TEXT("the id \"%s\" is used twice"), *Id.ToString()));
			}
		}

		void CheckEnvironmentKey(const FJsonView &View, FName Key)
		{
			if (!Case.Environment.Contains(Key))
			{
				View.Error(FString::Printf(TEXT("the environment in Case.json has no \"%s\""), *Key.ToString()));
			}
		}

		FSimFormula Formula(const FJsonView &View, const TCHAR *Key, EFormulaScope Scope, FName Observer, bool bRequired)
		{
			FSimFormula Result;
			if (!View.Has(Key) && !bRequired)
			{
				return Result;
			}
			const FString Text = View.String(Key, true);
			if (Text.IsEmpty())
			{
				return Result;
			}
			FString ParseError;
			if (!FSimFormula::Parse(Text, Result, ParseError))
			{
				View.Error(FString::Printf(TEXT("\"%s\": %s"), Key, *ParseError));
				return Result;
			}
			for (const FSimComparison &Comparison : Result.Comparisons)
			{
				const bool bHolder = Comparison.Operand == ESimOperand::HolderId || Comparison.Operand == ESimOperand::HolderTag;
				if (Comparison.Operand == ESimOperand::Environment)
				{
					CheckEnvironmentKey(View, Comparison.Attribute);
				}
				else if (bHolder && Scope != EFormulaScope::Object)
				{
					View.Error(FString::Printf(TEXT("\"%s\": possessedBy only works in an object's states"), Key));
				}
				else if (!bHolder && Scope != EFormulaScope::Subject)
				{
					View.Error(FString::Printf(TEXT("\"%s\": beliefs only work in a subject's objectives and in conversations"), Key));
				}
				else if (Comparison.Operand == ESimOperand::HolderId)
				{
					CheckId(View, TEXT("subject"), FName(*Comparison.Value), KnownSubjects);
				}
				else if (!bHolder)
				{
					const bool bObject = Comparison.Operand == ESimOperand::ObjectBelief;
					const TArray<FName> &Known = bObject ? KnownObjects : KnownSubjects;
					CheckId(View, bObject ? TEXT("object") : TEXT("subject"), Comparison.Entity, Known);
					if (Known.Contains(Comparison.Entity))
					{
						BeliefReads.Add({View.Where, Observer, Comparison});
					}
				}
			}
			return Result;
		}

		void ReadHolder(const FJsonView &View, FName &OutSubject, FName &OutLocation)
		{
			OutSubject = View.Name(TEXT("subjectId"));
			OutLocation = View.Name(TEXT("locationId"));
			CheckId(View, TEXT("subject"), OutSubject, KnownSubjects);
			CheckId(View, TEXT("location"), OutLocation, KnownLocations);
			if (OutSubject.IsNone() == OutLocation.IsNone())
			{
				View.Error(TEXT("needs either \"subjectId\" or \"locationId\""));
			}
		}

		FSimEffects Effects(const FJsonView &Owner, const TCHAR *Key)
		{
			const FJsonView View = Owner.Child(Key);
			View.Allow({TEXT("setEnvironment"), TEXT("setPossession"), TEXT("setLocation"), TEXT("setRoute"), TEXT("updatesBelief"), TEXT("flags")});

			FSimEffects Result;
			Result.Environment = View.Strings(TEXT("setEnvironment"));
			for (const auto &Pair : Result.Environment)
			{
				CheckEnvironmentKey(View, Pair.Key);
			}
			for (const FJsonView &Item : View.Children(TEXT("setPossession")))
			{
				Item.Allow({TEXT("objectId"), TEXT("subjectId"), TEXT("locationId")});
				FSimPossessionEffect &Effect = Result.Possessions.AddDefaulted_GetRef();
				Effect.Object = Item.Name(TEXT("objectId"), true);
				CheckId(Item, TEXT("object"), Effect.Object, KnownObjects);
				ReadHolder(Item, Effect.Subject, Effect.Location);
			}
			for (const FJsonView &Item : View.Children(TEXT("setLocation")))
			{
				Item.Allow({TEXT("subjectId"), TEXT("locationId")});
				FSimLocationEffect &Effect = Result.Locations.AddDefaulted_GetRef();
				Effect.Subject = Item.Name(TEXT("subjectId"), true);
				CheckId(Item, TEXT("subject"), Effect.Subject, KnownSubjects);
				if (!Item.Object->HasTypedField<EJson::Null>(TEXT("locationId")))
				{
					Effect.Location = Item.Name(TEXT("locationId"), true);
					CheckId(Item, TEXT("location"), Effect.Location, KnownLocations);
				}
			}
			for (const FJsonView &Item : View.Children(TEXT("setRoute")))
			{
				Item.Allow({TEXT("vehicleId"), TEXT("routeId")});
				FSimRouteEffect &Effect = Result.Routes.AddDefaulted_GetRef();
				Effect.Vehicle = Item.Name(TEXT("vehicleId"), true);
				Effect.Route = Item.Name(TEXT("routeId"), true);
				CheckItem(Item, TEXT("vehicle"), Case.Vehicles, Effect.Vehicle);
				CheckItem(Item, TEXT("route"), Case.Routes, Effect.Route);
			}
			for (const FJsonView &Item : View.Children(TEXT("updatesBelief")))
			{
				Item.Allow({TEXT("subjectId"), TEXT("entityId"), TEXT("attributes")});
				FSimBeliefEffect &Effect = Result.Beliefs.AddDefaulted_GetRef();
				Effect.Subject = Item.Name(TEXT("subjectId"), true);
				Effect.Entity = Item.Name(TEXT("entityId"), true);
				Effect.Attributes = Item.Strings(TEXT("attributes"), true);
				CheckId(Item, TEXT("subject"), Effect.Subject, KnownSubjects);
				if (!KnownObjects.Contains(Effect.Entity))
				{
					CheckId(Item, TEXT("subject or object"), Effect.Entity, KnownSubjects);
				}
				BeliefWrites.Add(Effect);
			}
			Result.Flags = View.Names(TEXT("flags"));
			for (const FName Flag : Result.Flags)
			{
				if (!Case.Evidence.ContainsByPredicate([Flag](const FSimEvidence &Evidence) { return Evidence.Flag == Flag; }))
				{
					View.Error(FString::Printf(TEXT("Profiling.json has no flag \"%s\""), *Flag.ToString()));
				}
			}
			return Result;
		}

		void ReadCase(const FJsonView &View)
		{
			View.Allow({TEXT("id"), TEXT("label"), TEXT("suspect"), TEXT("startsAt"), TEXT("endTime"), TEXT("subjects"), TEXT("objects"), TEXT("globalSignals"), TEXT("endings")});
			Case.Id = View.Name(TEXT("id"), true);
			Case.Label = View.String(TEXT("label"));
			Case.Suspect = View.Name(TEXT("suspect"), true);
			if (View.Has(TEXT("startsAt")) && !FDateTime::ParseIso8601(*View.String(TEXT("startsAt"), true), Case.StartsAt))
			{
				View.Error(TEXT("\"startsAt\" must look like 1971-11-24T14:50:00"));
			}
			Case.EndTime = View.Time(TEXT("endTime"), true);
			for (const FName Id : LoadedSubjects)
			{
				CheckId(View, TEXT("subject"), Id, KnownSubjects);
			}
			for (const FName Id : LoadedObjects)
			{
				CheckId(View, TEXT("object"), Id, KnownObjects);
			}
			CheckId(View, TEXT("loaded subject"), Case.Suspect, LoadedSubjects);

			const FJsonView Signals = View.Child(TEXT("globalSignals"), true);
			Signals.Allow({TEXT("elapsedFlightTime"), TEXT("environment")});
			Case.Environment = Signals.Strings(TEXT("environment"), true);

			int32 Timeouts = 0;
			for (const FJsonView &Item : View.Children(TEXT("endings"), true))
			{
				Item.Allow({TEXT("id"), TEXT("label"), TEXT("type"), TEXT("when")});
				FSimEnding Ending;
				Ending.Id = Item.Name(TEXT("id"), true);
				Ending.Label = Item.String(TEXT("label"));
				CheckNewId(Item, Case.Endings, Ending.Id);

				const FString Type = Item.String(TEXT("type"), true);
				if (Type == TEXT("historical"))
				{
					Ending.Type = ESimEndingType::Historical;
				}
				else if (Type == TEXT("imaginary"))
				{
					Ending.Type = ESimEndingType::Imaginary;
				}
				else if (Type != TEXT("deadEnd"))
				{
					Item.Error(TEXT("\"type\" must be historical, imaginary or deadEnd"));
				}

				if (Item.String(TEXT("when")) == TEXT("timeout"))
				{
					++Timeouts;
				}
				else
				{
					Ending.When = Formula(Item, TEXT("when"), EFormulaScope::World, NAME_None, true);
				}
				Case.Endings.Add(Ending);
			}
			if (Timeouts != 1)
			{
				View.Error(TEXT("exactly one ending must have \"when\": \"timeout\""));
			}
		}

		void ReadKeywords(const FJsonView &View)
		{
			View.Allow({TEXT("keywords")});
			for (const FJsonView &Item : View.Children(TEXT("keywords"), true))
			{
				Item.Allow({TEXT("id"), TEXT("label"), TEXT("tags"), TEXT("source")});
				FSimKeyword Keyword;
				Keyword.Id = Item.Name(TEXT("id"), true);
				Keyword.Label = Item.String(TEXT("label"), true);
				Keyword.Tags = Item.Names(TEXT("tags"), true);
				CheckNewId(Item, Case.Keywords, Keyword.Id);
				Case.Keywords.Add(Keyword);
			}
		}

		void ReadTraits(const FJsonView &View)
		{
			View.Allow({TEXT("traits")});
			for (const FJsonView &Item : View.Children(TEXT("traits"), true))
			{
				Item.Allow({TEXT("id"), TEXT("low"), TEXT("high")});
				FSimProfileTrait Trait;
				Trait.Id = Item.Name(TEXT("id"), true);
				Trait.Low = Item.String(TEXT("low"), true);
				Trait.High = Item.String(TEXT("high"), true);
				CheckNewId(Item, Case.ProfileTraits, Trait.Id);
				Case.ProfileTraits.Add(Trait);
			}
		}

		void ReadProfiling(const FJsonView &View)
		{
			View.Allow({TEXT("flags")});
			for (const FJsonView &Item : View.Children(TEXT("flags"), true))
			{
				Item.Allow({TEXT("flag"), TEXT("subject"), TEXT("trait"), TEXT("axis"), TEXT("weight"), TEXT("note")});
				FSimEvidence Evidence;
				Evidence.Flag = Item.Name(TEXT("flag"), true);
				Evidence.Subject = Item.Has(TEXT("subject")) ? Item.Name(TEXT("subject"), true) : Case.Suspect;
				CheckId(Item, TEXT("loaded subject"), Evidence.Subject, LoadedSubjects);
				Evidence.Trait = Item.Name(TEXT("trait"), true);
				Evidence.Weight = Item.Number(TEXT("weight"), 0.f, true);
				Evidence.Note = Item.String(TEXT("note"));
				const FString Axis = Item.String(TEXT("axis"), true);
				Evidence.bImaginary = Axis == TEXT("imaginary");
				if (!Evidence.bImaginary && Axis != TEXT("real"))
				{
					Item.Error(TEXT("\"axis\" must be real or imaginary"));
				}
				if (!FSimCase::Find(Case.ProfileTraits, Evidence.Trait))
				{
					Item.Error(FString::Printf(TEXT("\"%s\" is not one of the traits in Traits.json"), *Evidence.Trait.ToString()));
				}
				Case.Evidence.Add(Evidence);
			}
		}

		/** Reports an id that Routes.json doesn't have. */
		template <typename T>
		static void CheckItem(const FJsonView &View, const TCHAR *Kind, const TArray<T> &Items, FName Id)
		{
			if (!Id.IsNone() && !FSimCase::Find(Items, Id))
			{
				View.Error(FString::Printf(TEXT("Routes.json has no %s \"%s\""), Kind, *Id.ToString()));
			}
		}

		void ReadRoutes(const FJsonView &View)
		{
			View.Allow({TEXT("routes"), TEXT("vehicles")});
			for (const FJsonView &Item : View.Children(TEXT("routes"), true))
			{
				Item.Allow({TEXT("id"), TEXT("label"), TEXT("seconds"), TEXT("loop"), TEXT("groundedness"), TEXT("points")});
				FSimRoute Route;
				Route.Id = Item.Name(TEXT("id"), true);
				Route.Label = Item.String(TEXT("label"));
				Route.Seconds = Item.Seconds(TEXT("seconds"));
				Route.bLoop = Item.Bool(TEXT("loop"));
				Route.Groundedness = Item.Name(TEXT("groundedness"));
				for (const FJsonView &Point : Item.Children(TEXT("points"), true))
				{
					Point.Allow({TEXT("lat"), TEXT("lon")});
					Route.Points.Emplace(Point.Number(TEXT("lat"), 0.f, true), Point.Number(TEXT("lon"), 0.f, true));
				}
				if (Route.Points.Num() < 2)
				{
					Item.Error(TEXT("a route needs at least two points"));
				}
				CheckNewId(Item, Case.Routes, Route.Id);
				Case.Routes.Add(Route);
			}
			for (const FJsonView &Item : View.Children(TEXT("vehicles"), true))
			{
				Item.Allow({TEXT("id"), TEXT("label"), TEXT("route")});
				FSimVehicle Vehicle;
				Vehicle.Id = Item.Name(TEXT("id"), true);
				Vehicle.Label = Item.String(TEXT("label"));
				Vehicle.Route = Item.Name(TEXT("route"), true);
				CheckItem(Item, TEXT("route"), Case.Routes, Vehicle.Route);
				CheckNewId(Item, Case.Vehicles, Vehicle.Id);
				Case.Vehicles.Add(Vehicle);
			}
		}

		void ReadPrompt(const FJsonView &View, FSimCutscene &Cutscene)
		{
			View.Allow({TEXT("subject"), TEXT("during"), TEXT("after"), TEXT("label")});
			FSimPrompt &Prompt = Cutscene.Prompts.AddDefaulted_GetRef();
			Prompt.Subject = View.Name(TEXT("subject"), true);
			Prompt.During = View.Name(TEXT("during"));
			Prompt.After = View.Name(TEXT("after"));
			Prompt.Label = View.String(TEXT("label"), true);
			if (Prompt.During.IsNone() == Prompt.After.IsNone())
			{
				View.Error(TEXT("a prompt needs exactly one of \"during\" and \"after\""));
				return;
			}
			if (!Prompt.After.IsNone() && !Cutscene.Conversations.Contains(Prompt.After))
			{
				View.Error(FString::Printf(TEXT("\"after\": \"%s\" is not a conversation of this cutscene"), *Prompt.After.ToString()));
			}
			const FSimSubject *Subject = FSimCase::Find(Case.Subjects, Prompt.Subject);
			if (!Subject)
			{
				View.Error(FString::Printf(TEXT("there is no subject \"%s\""), *Prompt.Subject.ToString()));
				return;
			}
			const int32 Objective = Prompt.During.IsNone() ? INDEX_NONE : Subject->Objectives.IndexOfByPredicate([&](const FSimObjective &Candidate) { return Candidate.Id == Prompt.During; });
			if (!Prompt.During.IsNone() && Objective == INDEX_NONE)
			{
				View.Error(FString::Printf(TEXT("%s has no objective \"%s\""), *Prompt.Subject.ToString(), *Prompt.During.ToString()));
				return;
			}
			// An idea has to be able to do something then.
			const bool bTakesIdeas = Subject->Interruptions.ContainsByPredicate([&](const FSimInterruption &Rule) {
				return Rule.Source == ESimInterruptionSource::Inject && (Rule.Owner == INDEX_NONE || Objective == INDEX_NONE || Rule.Owner == Objective);
			});
			if (!bTakesIdeas)
			{
				View.Error(FString::Printf(TEXT("no idea can change what %s does then"), *Prompt.Subject.ToString()));
			}
		}

		void ReadCrowd(const FJsonView &View)
		{
			View.Allow({TEXT("id"), TEXT("states")});
			FSimCrowd Crowd;
			Crowd.Id = View.Name(TEXT("id"), true);
			for (const FJsonView &Item : View.Children(TEXT("states"), true))
			{
				Item.Allow({TEXT("id"), TEXT("label"), TEXT("when"), TEXT("line")});
				FSimCrowdState State;
				State.Id = Item.Name(TEXT("id"), true);
				State.Label = Item.String(TEXT("label"), true);
				State.When = Formula(Item, TEXT("when"), EFormulaScope::World, NAME_None, false);
				State.Line = Item.String(TEXT("line"), true);
				CheckNewId(Item, Crowd.States, State.Id);
				Crowd.States.Add(State);
			}
			const int32 Always = Crowd.States.IndexOfByPredicate([](const FSimCrowdState &State) { return !State.When.IsSet(); });
			if (Crowd.States.Num() > 0 && Always != Crowd.States.Num() - 1)
			{
				View.Error(TEXT("the last state, and only that one, has no \"when\": it counts when no other does"));
			}
			CheckNewId(View, Case.Crowds, Crowd.Id);
			Case.Crowds.Add(Crowd);
		}

		void ReadLooks(const FJsonView &View, TArray<FSimLook> &Looks)
		{
			for (const FJsonView &Item : View.Children(TEXT("looks")))
			{
				Item.Allow({TEXT("of"), TEXT("by"), TEXT("text"), TEXT("source")});
				FSimLook Look;
				Look.Of = Item.Name(TEXT("of"), true);
				const FName By = Item.Name(TEXT("by"), true);
				Look.By = By == TEXT("narrator") ? NAME_None : By;
				Look.Text = Item.String(TEXT("text"), true);
				Look.Source = Item.String(TEXT("source"), true);
				if (!FSimCase::Find(Case.Subjects, Look.Of) && !FSimCase::Find(Case.Objects, Look.Of) && !FSimCase::Find(Case.Crowds, Look.Of))
				{
					Item.Error(FString::Printf(TEXT("\"of\": there is no subject, object or crowd \"%s\""), *Look.Of.ToString()));
				}
				if (!Look.By.IsNone() && !FSimCase::Find(Case.Subjects, Look.By))
				{
					Item.Error(FString::Printf(TEXT("\"by\": \"%s\" is neither the narrator nor a subject"), *By.ToString()));
				}
				if (Looks.ContainsByPredicate([&](const FSimLook &Other) { return Other.Of == Look.Of; }))
				{
					Item.Error(FString::Printf(TEXT("there is already a look at \"%s\""), *Look.Of.ToString()));
				}
				Looks.Add(Look);
			}
		}

		void ReadBeats(const FJsonView &View)
		{
			View.Allow({TEXT("beats"), TEXT("crowds"), TEXT("looks")});
			for (const FJsonView &Item : View.Children(TEXT("crowds")))
			{
				ReadCrowd(Item);
			}
			ReadLooks(View, Case.Looks);
			TSet<FName> Played; // A conversation belongs to one cutscene.
			const auto ReadCutscene = [&](const FJsonView &Item, FSimCutscene &Cutscene) {
				Item.Allow({TEXT("id"), TEXT("label"), TEXT("conversations"), TEXT("prompts")});
				Cutscene.Id = Item.Name(TEXT("id"), true);
				Cutscene.Label = Item.String(TEXT("label"), true);
				Cutscene.Conversations = Item.Names(TEXT("conversations"), true);
				for (const FJsonView &Child : Item.Children(TEXT("prompts")))
				{
					ReadPrompt(Child, Cutscene);
				}
				for (const FName Conversation : Cutscene.Conversations)
				{
					CheckId(Item, TEXT("conversation"), Conversation, KnownConversations);
					if (Played.Contains(Conversation))
					{
						Item.Error(FString::Printf(TEXT("the conversation \"%s\" is already in another cutscene"), *Conversation.ToString()));
					}
					Played.Add(Conversation);
				}
			};
			TSet<FName> Cutscenes;
			for (const FJsonView &Item : View.Children(TEXT("beats"), true))
			{
				Item.Allow({TEXT("id"), TEXT("label"), TEXT("at"), TEXT("when"), TEXT("transition"), TEXT("required"), TEXT("optional")});
				FSimBeat Beat;
				Beat.Id = Item.Name(TEXT("id"), true);
				Beat.Label = Item.String(TEXT("label"), true);
				Beat.Time = Item.Time(TEXT("at"), true);
				Beat.When = Formula(Item, TEXT("when"), EFormulaScope::World, NAME_None, false);
				Beat.Transition = Item.String(TEXT("transition"));
				if (Case.Beats.Num() > 0 && Beat.Time <= Case.Beats.Last().Time)
				{
					Item.Error(TEXT("\"at\" must be later than the moment before"));
				}
				if (Item.Has(TEXT("required")))
				{
					ReadCutscene(Item.Child(TEXT("required")), Beat.Required);
				}
				for (const FJsonView &Optional : Item.Children(TEXT("optional")))
				{
					ReadCutscene(Optional, Beat.Optional.AddDefaulted_GetRef());
				}
				for (const FSimCutscene *Cutscene : {&Beat.Required})
				{
					if (!Cutscene->Id.IsNone() && Cutscenes.Contains(Cutscene->Id))
					{
						Item.Error(FString::Printf(TEXT("there is already a cutscene \"%s\""), *Cutscene->Id.ToString()));
					}
					Cutscenes.Add(Cutscene->Id);
				}
				for (const FSimCutscene &Cutscene : Beat.Optional)
				{
					if (Cutscenes.Contains(Cutscene.Id))
					{
						Item.Error(FString::Printf(TEXT("there is already a cutscene \"%s\""), *Cutscene.Id.ToString()));
					}
					Cutscenes.Add(Cutscene.Id);
				}
				CheckNewId(Item, Case.Beats, Beat.Id);
				Case.Beats.Add(Beat);
			}
		}

		void ReadLocation(const FJsonView &View)
		{
			View.Allow({TEXT("id"), TEXT("label"), TEXT("parent"), TEXT("groundedness"), TEXT("scene"), TEXT("advertises"), TEXT("links")});
			FSimLocation Location;
			Location.Id = View.Name(TEXT("id"));
			Location.Label = View.String(TEXT("label"));
			Location.Parent = View.Name(TEXT("parent"));
			Location.Groundedness = View.Name(TEXT("groundedness"));
			Location.Scene = View.Name(TEXT("scene"));
			CheckId(View, TEXT("location"), Location.Parent, KnownLocations);
			for (const FJsonView &Item : View.Children(TEXT("links")))
			{
				Item.Allow({TEXT("to"), TEXT("seconds")});
				FSimLink Link;
				Link.To = Item.Name(TEXT("to"), true);
				Link.Seconds = Item.Seconds(TEXT("seconds"));
				CheckId(Item, TEXT("location"), Link.To, KnownLocations);
				Location.Links.Add(Link);
			}
			Case.Locations.Add(Location);
		}

		void FinishLocations()
		{
			for (int32 Index = 0; Index < Case.Locations.Num(); ++Index)
			{
				const FName From = Case.Locations[Index].Id;
				const TArray<FSimLink> Links = Case.Locations[Index].Links;
				for (const FSimLink &Link : Links)
				{
					FSimLocation *To = Case.Locations.FindByPredicate([&](const FSimLocation &Location) { return Location.Id == Link.To; });
					if (To && !To->Links.ContainsByPredicate([From](const FSimLink &Back) { return Back.To == From; }))
					{
						FSimLink &Back = To->Links.AddDefaulted_GetRef();
						Back.To = From;
						Back.Seconds = Link.Seconds;
					}
				}

				const FSimLocation *Ancestor = &Case.Locations[Index];
				for (int32 Depth = 0; Ancestor; ++Depth)
				{
					if (Depth > Case.Locations.Num())
					{
						Errors.Add(FString::Printf(TEXT("Locations/%s.json: its parents form a loop"), *From.ToString()));
						break;
					}
					Ancestor = FSimCase::Find(Case.Locations, Ancestor->Parent);
				}
			}
		}

		void ReadObject(const FJsonView &View)
		{
			View.Allow({TEXT("id"), TEXT("label"), TEXT("aiModel"), TEXT("possession"), TEXT("states"), TEXT("advertises")});
			FSimObject Object;
			Object.Id = View.Name(TEXT("id"));
			Object.Label = View.String(TEXT("label"));
			const FJsonView Possession = View.Child(TEXT("possession"), true);
			Possession.Allow({TEXT("subjectId"), TEXT("locationId")});
			ReadHolder(Possession, Object.HolderSubject, Object.HolderLocation);
			for (const FJsonView &Item : View.Children(TEXT("states")))
			{
				Item.Allow({TEXT("id"), TEXT("when"), TEXT("line")});
				FSimObjectStateRule State;
				State.Line = Item.String(TEXT("line"));
				State.Id = Item.Name(TEXT("id"), true);
				State.When = Formula(Item, TEXT("when"), EFormulaScope::Object, NAME_None, true);
				CheckNewId(Item, Object.States, State.Id);
				Object.States.Add(State);
			}
			Case.Objects.Add(Object);
		}

		void ReadSubject(const FJsonView &View)
		{
			View.Allow({TEXT("id"), TEXT("label"), TEXT("profile"), TEXT("aiModel"), TEXT("startLocation"), TEXT("relativeStates"), TEXT("objectiveTree"), TEXT("genericRulesetId")});
			FSimSubject Subject;
			Subject.Id = View.Name(TEXT("id"));
			Subject.StartLocation = View.Name(TEXT("startLocation"), true);
			CheckId(View, TEXT("location"), Subject.StartLocation, KnownLocations);

			const FJsonView Profile = View.Child(TEXT("profile"), true);
			Profile.Allow({TEXT("traits"), TEXT("tags"), TEXT("groundedness")});
			Subject.Tags = Profile.Names(TEXT("tags"));
			Subject.Groundedness = Profile.Name(TEXT("groundedness"));
			const FJsonView Traits = Profile.Child(TEXT("traits"));
			for (const auto &Pair : Traits.Object->Values)
			{
				FSimTrait &Trait = Subject.Traits.Add(FName(*Pair.Key));
				if (Pair.Value->Type == EJson::Object)
				{
					const FJsonView Range = Traits.Child(*Pair.Key);
					Range.Allow({TEXT("value"), TEXT("min"), TEXT("max")});
					Trait.Value = Range.Number(TEXT("value"), 0.f, true);
					Trait.Min = Range.Number(TEXT("min"), 0.f, true);
					Trait.Max = Range.Number(TEXT("max"), 0.f, true);
				}
				else
				{
					Trait.Value = Trait.Min = Trait.Max = Traits.Number(*Pair.Key, 0.f, true);
				}
				if (Trait.Min < 0.f || Trait.Value < Trait.Min || Trait.Max < Trait.Value || Trait.Max > 1.f)
				{
					Traits.Error(FString::Printf(TEXT("\"%s\" must be between 0 and 1, with its value between min and max"), *Pair.Key));
				}
			}

			for (const FSimProfileTrait &Trait : Case.ProfileTraits)
			{
				if (!Subject.Traits.Contains(Trait.Id))
				{
					Profile.Error(FString::Printf(TEXT("the trait \"%s\" is missing"), *Trait.Id.ToString()));
				}
			}
			for (const auto &Pair : Subject.Traits)
			{
				if (!FSimCase::Find(Case.ProfileTraits, Pair.Key))
				{
					Profile.Error(FString::Printf(TEXT("\"%s\" is not one of the traits in Traits.json"), *Pair.Key.ToString()));
				}
			}

			const FString Model = View.String(TEXT("aiModel"), true);
			if (Model == TEXT("routine"))
			{
				ReadRoutine(View.Child(TEXT("objectiveTree"), true), Subject);
			}
			else if (Model == TEXT("smartObject"))
			{
				CheckId(View, TEXT("ruleset"), View.Name(TEXT("genericRulesetId"), true), KnownRulesets);
				if (View.Has(TEXT("objectiveTree")))
				{
					View.Error(TEXT("a smartObject can't have an \"objectiveTree\""));
				}
			}
			else
			{
				View.Error(TEXT("\"aiModel\" must be routine or smartObject"));
			}
			Case.Subjects.Add(Subject);
		}

		void ReadRoutine(const FJsonView &Main, FSimSubject &Subject)
		{
			Main.Allow({TEXT("id"), TEXT("label"), TEXT("location"), TEXT("terminal"), TEXT("subObjectives"), TEXT("interruptedBy")});
			Subject.MainObjective.Id = Main.Name(TEXT("id"), true);
			Subject.MainObjective.Label = Main.String(TEXT("label"));
			Subject.MainObjective.Location = Main.Name(TEXT("location"));
			Subject.MainObjective.bTerminal = true;
			CheckObjectiveLocation(Main, Subject, Subject.MainObjective.Location);

			const TArray<FJsonView> Items = Main.Children(TEXT("subObjectives"), true);
			for (const FJsonView &Item : Items)
			{
				const FSimObjective Objective = ReadObjective(Item, Subject);
				CheckNewId(Item, Subject.Objectives, Objective.Id);
				Subject.Objectives.Add(Objective);
			}

			// The rules refer to objectives by id, so they come after.
			ReadInterruptions(Main, INDEX_NONE, Subject);
			for (int32 Index = 0; Index < Items.Num(); ++Index)
			{
				ReadInterruptions(Items[Index], Index, Subject);
			}

			FName Terminal;
			for (int32 Index = 0; Index < Items.Num(); ++Index)
			{
				const FSimObjective &Objective = Subject.Objectives[Index];
				if (Objective.bInterruptionOnly)
				{
					continue;
				}
				if (!Terminal.IsNone())
				{
					Items[Index].Error(FString::Printf(TEXT("can never be reached, because \"%s\" before it is terminal"), *Terminal.ToString()));
				}
				else if (Objective.bTerminal)
				{
					Terminal = Objective.Id;
				}
			}
		}

		void CheckObjectiveLocation(const FJsonView &View, const FSimSubject &Subject, FName Location)
		{
			CheckId(View, TEXT("location"), Location, KnownLocations);
			FSimLink Link;
			if (KnownLocations.Contains(Location) && KnownLocations.Contains(Subject.StartLocation) && Location != Subject.StartLocation && !Case.FindNextLink(Subject.StartLocation, Location, Link))
			{
				View.Error(FString::Printf(TEXT("there is no route from \"%s\" to \"%s\""), *Subject.StartLocation.ToString(), *Location.ToString()));
			}
		}

		FSimObjective ReadObjective(const FJsonView &View, const FSimSubject &Subject)
		{
			View.Allow({TEXT("id"), TEXT("label"), TEXT("reason"), TEXT("thought"), TEXT("location"), TEXT("schedule"), TEXT("completionCondition"), TEXT("opensConversation"), TEXT("terminal"), TEXT("onStart"), TEXT("onResolve"), TEXT("interruptedBy")});
			FSimObjective Objective;
			Objective.Id = View.Name(TEXT("id"), true);
			Objective.Label = View.String(TEXT("label"));
			Objective.Reason = View.String(TEXT("reason"));
			Objective.Thought = View.String(TEXT("thought"));
			Objective.Location = View.Name(TEXT("location"));
			CheckObjectiveLocation(View, Subject, Objective.Location);

			const FJsonView Schedule = View.Child(TEXT("schedule"));
			Schedule.Allow({TEXT("after"), TEXT("before"), TEXT("durationAfterActivation")});
			Objective.After = Schedule.Time(TEXT("after"));
			Objective.Before = Schedule.Time(TEXT("before"));
			Objective.Duration = Schedule.Time(TEXT("durationAfterActivation"));
			if (Objective.After != INDEX_NONE && Objective.Before != INDEX_NONE && Objective.Before <= Objective.After)
			{
				Schedule.Error(TEXT("\"before\" must be later than \"after\""));
			}

			Objective.CompletionCondition = Formula(View, TEXT("completionCondition"), EFormulaScope::Subject, Subject.Id, false);
			Objective.OpensConversation = View.Name(TEXT("opensConversation"));
			CheckId(View, TEXT("conversation"), Objective.OpensConversation, KnownConversations);
			Objective.bTerminal = View.Bool(TEXT("terminal"));

			// Checks the fields, not the parsed values: one that failed to parse is already reported.
			const bool bResolves = Schedule.Has(TEXT("before")) || Schedule.Has(TEXT("durationAfterActivation")) || View.Has(TEXT("completionCondition")) || View.Has(TEXT("opensConversation"));
			if (Objective.bTerminal && bResolves)
			{
				View.Error(TEXT("is terminal, so it can't also have a way to resolve"));
			}
			else if (!Objective.bTerminal && !bResolves)
			{
				View.Error(TEXT("can never resolve. Give it a way to, or mark it \"terminal\": true"));
			}

			Objective.OnStart = Effects(View, TEXT("onStart"));
			Objective.OnResolve = Effects(View, TEXT("onResolve"));
			return Objective;
		}

		void ReadInterruptions(const FJsonView &Owner, int32 OwnerIndex, FSimSubject &Subject)
		{
			for (const FJsonView &Item : Owner.Children(TEXT("interruptedBy")))
			{
				Item.Allow({TEXT("source"), TEXT("event"), TEXT("profileGate"), TEXT("becomesObjective"), TEXT("severity"), TEXT("onReject")});
				FSimInterruption Rule;
				Rule.Owner = OwnerIndex;

				const FString Source = Item.String(TEXT("source"), true);
				if (Source == TEXT("inject"))
				{
					Rule.Source = ESimInterruptionSource::Inject;
					FString Tag = Item.String(TEXT("event"), true);
					if (!Tag.RemoveFromStart(TEXT("keyword:")))
					{
						Item.Error(TEXT("\"event\" must be keyword:<tag>"));
					}
					Rule.KeywordTag = FName(*Tag);
					if (!Case.Keywords.ContainsByPredicate([&](const FSimKeyword &Keyword) { return Keyword.Tags.Contains(Rule.KeywordTag); }))
					{
						Item.Error(FString::Printf(TEXT("no keyword has the tag \"%s\""), *Tag));
					}
				}
				else if (Source == TEXT("environment"))
				{
					Rule.Condition = Formula(Item, TEXT("event"), EFormulaScope::Subject, Subject.Id, true);
				}
				else if (Source == TEXT("time"))
				{
					Rule.Source = ESimInterruptionSource::Time;
					Rule.Time = Item.Time(TEXT("event"), true);
				}
				else
				{
					Item.Error(TEXT("\"source\" must be inject, environment or time"));
				}

				const FString Severity = Item.String(TEXT("severity"), true);
				Rule.bCrisis = Severity == TEXT("crisis");
				if (!Severity.IsEmpty() && !Rule.bCrisis && Severity != TEXT("queued"))
				{
					Item.Error(TEXT("\"severity\" must be queued or crisis"));
				}

				const FName TargetId = Item.Name(TEXT("becomesObjective"), true);
				Rule.Target = Subject.Objectives.IndexOfByPredicate([TargetId](const FSimObjective &Objective) { return Objective.Id == TargetId; });
				if (Rule.Target == INDEX_NONE)
				{
					Item.Error(FString::Printf(TEXT("there is no objective \"%s\""), *TargetId.ToString()));
				}
				else if (Rule.Target == OwnerIndex)
				{
					Item.Error(TEXT("an objective can't interrupt itself"));
				}
				else
				{
					Subject.Objectives[Rule.Target].bInterruptionOnly = true;
					if (!Rule.bCrisis && Subject.Objectives[Rule.Target].bTerminal)
					{
						Item.Error(FString::Printf(TEXT("is queued, but \"%s\" is terminal, so the subject could never return"), *TargetId.ToString()));
					}
				}

				if (Item.Has(TEXT("profileGate")))
				{
					const FJsonView Gate = Item.Child(TEXT("profileGate"));
					Gate.Allow({TEXT("trait"), TEXT("resistAbove")});
					Rule.GateTrait = Gate.Name(TEXT("trait"), true);
					Rule.ResistAbove = Gate.Number(TEXT("resistAbove"), 0.f, true);
					CheckTrait(Gate, Subject, Rule.GateTrait);
				}
				Rule.OnReject = Effects(Item, TEXT("onReject"));
				CheckOwnTrait(Item, Subject.Id, Rule.GateTrait, Rule.OnReject);
				if (Rule.Target != INDEX_NONE)
				{
					CheckOwnTrait(Item, Subject.Id, Rule.GateTrait, Subject.Objectives[Rule.Target].OnStart);
				}
				Subject.Interruptions.Add(Rule);
			}
		}

		static void CheckTrait(const FJsonView &View, const FSimSubject &Subject, FName Trait)
		{
			if (!Trait.IsNone() && !Subject.Traits.Contains(Trait))
			{
				View.Error(FString::Printf(TEXT("%s has no trait \"%s\""), *Subject.Id.ToString(), *Trait.ToString()));
			}
		}

		/** Something that depends on a trait must not be what changes it. The way to unlock it has to be somewhere else. */
		void CheckOwnTrait(const FJsonView &View, FName Subject, FName Trait, const FSimEffects &InEffects)
		{
			for (const FSimEvidence &Evidence : Case.Evidence)
			{
				if (!Trait.IsNone() && Evidence.Subject == Subject && Evidence.Trait == Trait && InEffects.Flags.Contains(Evidence.Flag))
				{
					View.Error(FString::Printf(TEXT("depends on \"%s\", so its flag \"%s\" can't say anything about that trait"), *Trait.ToString(), *Evidence.Flag.ToString()));
				}
			}
		}

		void ReadConversation(const FJsonView &View)
		{
			View.Allow({TEXT("id"), TEXT("label"), TEXT("participants"), TEXT("voices"), TEXT("location"), TEXT("heardAt"), TEXT("decides"), TEXT("openSeconds"), TEXT("keywords"), TEXT("defaultOutcome"), TEXT("outcomes")});
			FSimConversation Conversation;
			Conversation.Id = View.Name(TEXT("id"));
			Conversation.Label = View.String(TEXT("label"));
			Conversation.Participants = View.Names(TEXT("participants"), true);
			Conversation.Voices = View.Names(TEXT("voices"));
			Conversation.Location = View.Name(TEXT("location"), true);
			Conversation.HeardAt = View.Names(TEXT("heardAt"));
			Conversation.Decides = View.Name(TEXT("decides"), true);
			Conversation.OpenSeconds = View.Seconds(TEXT("openSeconds"));
			Conversation.Keywords = View.Names(TEXT("keywords"));
			Conversation.DefaultOutcome = View.Name(TEXT("defaultOutcome"), true);

			CheckId(View, TEXT("location"), Conversation.Location, KnownLocations);
			for (const FName Place : Conversation.HeardAt)
			{
				CheckId(View, TEXT("location"), Place, KnownLocations);
			}
			for (const FName Participant : Conversation.Participants)
			{
				CheckId(View, TEXT("loaded subject"), Participant, LoadedSubjects);
			}
			CheckId(View, TEXT("participant"), Conversation.Decides, Conversation.Participants);
			for (const FName Keyword : Conversation.Keywords)
			{
				if (!FSimCase::Find(Case.Keywords, Keyword))
				{
					View.Error(FString::Printf(TEXT("there is no keyword \"%s\""), *Keyword.ToString()));
				}
			}

			const FSimSubject *Decider = FSimCase::Find(Case.Subjects, Conversation.Decides);
			for (const FJsonView &Item : View.Children(TEXT("outcomes"), true))
			{
				Item.Allow({TEXT("id"), TEXT("label"), TEXT("when"), TEXT("requires"), TEXT("effects")});
				FSimOutcome Outcome;
				Outcome.Id = Item.Name(TEXT("id"), true);
				Outcome.Label = Item.String(TEXT("label"), true);
				Outcome.When = Formula(Item, TEXT("when"), EFormulaScope::Subject, Conversation.Decides, false);
				if (Item.Has(TEXT("requires")))
				{
					const FJsonView Requires = Item.Child(TEXT("requires"));
					Requires.Allow({TEXT("trait"), TEXT("atLeast"), TEXT("atMost")});
					Outcome.RequiredTrait = Requires.Name(TEXT("trait"), true);
					Outcome.AtLeast = Requires.Number(TEXT("atLeast"), 0.f);
					Outcome.AtMost = Requires.Number(TEXT("atMost"), 1.f);
					if (Outcome.AtLeast > Outcome.AtMost)
					{
						Requires.Error(TEXT("\"atLeast\" is above \"atMost\""));
					}
					if (Decider)
					{
						CheckTrait(Requires, *Decider, Outcome.RequiredTrait);
						const FSimTrait Trait = Decider->Traits.FindRef(Outcome.RequiredTrait);
						if (Trait.Max < Outcome.AtLeast || Trait.Min > Outcome.AtMost)
						{
							Requires.Error(FString::Printf(TEXT("%s's \"%s\" can never get there"), *Decider->Id.ToString(), *Outcome.RequiredTrait.ToString()));
						}
					}
				}
				Outcome.Effects = Effects(Item, TEXT("effects"));
				CheckOwnTrait(Item, Conversation.Decides, Outcome.RequiredTrait, Outcome.Effects);
				CheckNewId(Item, Conversation.Outcomes, Outcome.Id);
				Conversation.Outcomes.Add(Outcome);
			}
			if (!Conversation.DefaultOutcome.IsNone() && !FSimCase::Find(Conversation.Outcomes, Conversation.DefaultOutcome))
			{
				View.Error(FString::Printf(TEXT("there is no outcome \"%s\""), *Conversation.DefaultOutcome.ToString()));
			}
			Case.Conversations.Add(Conversation);
		}

		void CheckProfiling()
		{
			for (const FSimEvidence &Evidence : Case.Evidence)
			{
				const FSimSubject *Subject = FSimCase::Find(Case.Subjects, Evidence.Subject);
				const FSimTrait *Trait = Subject ? Subject->Traits.Find(Evidence.Trait) : nullptr;
				if (Evidence.bImaginary && Trait && Trait->Min >= Trait->Max)
				{
					Errors.Add(FString::Printf(TEXT("Profiling.json: \"%s\" should move %s's \"%s\", which has no range to move in"), *Evidence.Flag.ToString(), *Evidence.Subject.ToString(), *Evidence.Trait.ToString()));
				}
			}
		}

		/** A formula that waits for a belief nobody ever gives that subject would silently never be true. */
		void CheckBeliefs()
		{
			for (const FBeliefRead &Read : BeliefReads)
			{
				const FSimComparison &Comparison = Read.Comparison;
				const bool bGiven = BeliefWrites.ContainsByPredicate([&](const FSimBeliefEffect &Write) {
					const FString *Value = Write.Subject == Read.Observer && Write.Entity == Comparison.Entity ? Write.Attributes.Find(Comparison.Attribute) : nullptr;
					return Value && (*Value == Comparison.Value) != Comparison.bNotEqual;
				});
				if (!bGiven)
				{
					Errors.Add(FString::Printf(TEXT("%s: nothing ever makes %s believe that %s.%s %s '%s'"), *Read.Where, *Read.Observer.ToString(), *Comparison.Entity.ToString(), *Comparison.Attribute.ToString(), Comparison.bNotEqual ? TEXT("!=") : TEXT("=="), *Comparison.Value));
				}
			}
		}
	};
}

bool FSimCaseLoader::LoadFolder(const FString &Folder, FSimCase &OutCase, TArray<FString> &OutErrors)
{
	TArray<FString> Errors;
	FCaseReader Reader(Folder, Errors);
	Reader.Read();
	OutErrors.Append(Errors);
	if (Errors.Num() > 0)
	{
		return false;
	}
	OutCase = MoveTemp(Reader.Case);
	return true;
}
