#include "Algo/Compare.h"
#include "Case/SimCaseLoader.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Session/SimSession.h"
#include "World/SimAnchorActor.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr auto SimTestFlags = EAutomationTestFlags::ApplicationContextMask | EAutomationTestFlags::EngineFilter;

	/**
	 * A tiny case. The visitor waits in the yard, then asks the guard in the hall to open the gate.
	 * Backticks stand for double quotes.
	 */
	TMap<FString, FString> MakeCaseFiles()
	{
		TMap<FString, FString> Files;
		Files.Add(TEXT("Case.json"), TEXT("{`id`:`test`,`suspect`:`visitor`,`endTime`:`00:01:30`,`subjects`:[`visitor`,`guard`],`objects`:[`key`],")
			TEXT("`globalSignals`:{`environment`:{`alarm`:`off`,`gate`:`shut`}},")
			TEXT("`endings`:[{`id`:`opened`,`type`:`historical`,`when`:`environment['gate'] == 'open'`},{`id`:`late`,`type`:`deadEnd`,`when`:`timeout`}]}"));
		Files.Add(TEXT("Keywords.json"), TEXT("{`keywords`:[{`id`:`noise`,`label`:`a noise`,`tags`:[`noise`]},{`id`:`fire`,`label`:`fire`,`tags`:[`fire`]}]}"));
		Files.Add(TEXT("Profiling.json"), TEXT("{`flags`:[{`flag`:`asked`,`trait`:`calm`,`axis`:`real`,`weight`:0.1},{`flag`:`begged`,`trait`:`calm`,`axis`:`imaginary`,`weight`:-0.1},{`flag`:`laughed_at`,`trait`:`bold`,`axis`:`imaginary`,`weight`:-0.2},{`flag`:`crushed`,`trait`:`bold`,`axis`:`imaginary`,`weight`:-1}]}"));
		Files.Add(TEXT("Traits.json"), TEXT("{`traits`:[{`id`:`bold`,`low`:`shy`,`high`:`bold`},{`id`:`calm`,`low`:`nervous`,`high`:`calm`}]}"));
		Files.Add(TEXT("Locations/hall.json"), TEXT("{`id`:`hall`,`links`:[{`to`:`door`,`seconds`:3}]}"));
		Files.Add(TEXT("Locations/door.json"), TEXT("{`id`:`door`}"));
		Files.Add(TEXT("Locations/yard.json"), TEXT("{`id`:`yard`,`links`:[{`to`:`door`,`seconds`:4}]}"));
		Files.Add(TEXT("Objects/key.json"), TEXT("{`id`:`key`,`possession`:{`subjectId`:`guard`},`states`:[{`id`:`safe`,`when`:`possessedBy?.tag == 'staff'`},{`id`:`taken`,`when`:`possessedBy?.id == 'visitor'`}]}"));
		Files.Add(TEXT("Subjects/guard.json"), TEXT("{`id`:`guard`,`aiModel`:`routine`,`startLocation`:`hall`,`profile`:{`traits`:{`calm`:0.5,`bold`:0.5},`tags`:[`staff`]},`objectiveTree`:{`id`:`guard_hall`,`subObjectives`:[")
			TEXT("{`id`:`watch`,`location`:`hall`,`completionCondition`:`subject.visitor.request == 'made'`,`interruptedBy`:[")
			TEXT("{`source`:`inject`,`event`:`keyword:noise`,`becomesObjective`:`check_noise`,`severity`:`queued`},")
			TEXT("{`source`:`inject`,`event`:`keyword:fire`,`profileGate`:{`trait`:`calm`,`resistAbove`:0.4},`becomesObjective`:`check_noise`,`severity`:`crisis`}]},")
			TEXT("{`id`:`check_noise`,`location`:`door`,`schedule`:{`durationAfterActivation`:`00:00:05`}},")
			TEXT("{`id`:`open_gate`,`location`:`door`,`schedule`:{`durationAfterActivation`:`00:00:02`},`onResolve`:{`setEnvironment`:{`gate`:`open`}}}]}}"));
		Files.Add(TEXT("Subjects/visitor.json"), TEXT("{`id`:`visitor`,`aiModel`:`routine`,`startLocation`:`yard`,`profile`:{`traits`:{`calm`:{`value`:0.5,`min`:0.2,`max`:0.8},`bold`:{`value`:0.6,`min`:0.2,`max`:0.8}}},`objectiveTree`:{`id`:`get_in`,`subObjectives`:[")
			TEXT("{`id`:`wait`,`schedule`:{`before`:`00:00:30`}},")
			TEXT("{`id`:`ask`,`location`:`hall`,`opensConversation`:`at_the_gate`,`onResolve`:{`setPossession`:[{`objectId`:`key`,`subjectId`:`visitor`}],`updatesBelief`:[{`subjectId`:`guard`,`entityId`:`visitor`,`attributes`:{`request`:`made`}}]}}]}}"));
		Files.Add(TEXT("Conversations/at_the_gate.json"), TEXT("{`id`:`at_the_gate`,`participants`:[`visitor`,`guard`],`location`:`hall`,`decides`:`visitor`,`openSeconds`:10,`defaultOutcome`:`ask`,`outcomes`:[")
			TEXT("{`id`:`ask`,`label`:`Ask`,`requires`:{`trait`:`bold`,`atLeast`:0.5},`effects`:{`flags`:[`asked`]}},")
			TEXT("{`id`:`beg`,`label`:`Beg`,`requires`:{`trait`:`bold`,`atMost`:0.4},`effects`:{`flags`:[`begged`]}}]}"));
		return Files;
	}

	bool LoadFiles(const TMap<FString, FString> &Files, FSimCase &OutCase, TArray<FString> &OutErrors)
	{
		const FString Folder = FPaths::AutomationTransientDir() / TEXT("KishiSimulation");
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
		for (const auto &File : Files)
		{
			FFileHelper::SaveStringToFile(File.Value.Replace(TEXT("`"), TEXT("\"")), *(Folder / File.Key));
		}
		const bool bLoaded = FSimCaseLoader::LoadFolder(Folder, OutCase, OutErrors);
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
		return bLoaded;
	}

	bool HasEvent(const USimSession &Session, ESimEventType Type, FName Subject, FName Id)
	{
		return Session.GetLog().ContainsByPredicate([&](const FSimEvent &Event) { return Event.Type == Type && Event.Subject == Subject && Event.Id == Id; });
	}

	void StepTo(USimSession &Session, int32 Time)
	{
		while (Session.GetClock() < Time && Session.Step())
		{
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSimFormulaTest, "KishiSimulation.Formula", SimTestFlags)
bool FSimFormulaTest::RunTest(const FString &)
{
	// a is '1', b is '2', everything else is unknown.
	const auto Evaluate = [this](const TCHAR *Text) {
		FSimFormula Formula;
		FString Error;
		TestTrue(Text, FSimFormula::Parse(Text, Formula, Error));
		return Formula.Evaluate([](const FSimComparison &Comparison, TArray<FString> &OutValues) {
			if (Comparison.Attribute == TEXT("a") || Comparison.Attribute == TEXT("b"))
			{
				OutValues.Add(Comparison.Attribute == TEXT("a") ? TEXT("1") : TEXT("2"));
				return true;
			}
			return false;
		});
	};
	TestTrue(TEXT("equal"), Evaluate(TEXT("environment['a'] == '1'")));
	TestTrue(TEXT("not equal"), Evaluate(TEXT("environment['a'] != '2'")));
	TestTrue(TEXT("&& binds tighter, right"), Evaluate(TEXT("environment['a'] == '1' || environment['b'] == '2' && environment['a'] == '2'")));
	TestTrue(TEXT("&& binds tighter, left"), Evaluate(TEXT("environment['a'] == '2' && environment['b'] == '9' || environment['b'] == '2'")));
	TestFalse(TEXT("both needed"), Evaluate(TEXT("environment['a'] == '1' && environment['b'] == '1'")));
	TestFalse(TEXT("unknown =="), Evaluate(TEXT("object.x.c == '1'")));
	TestFalse(TEXT("unknown !="), Evaluate(TEXT("object.x.c != '1'")));
	TestFalse(TEXT("operators inside quotes are text"), Evaluate(TEXT("environment['a'] == '1 || 2'")));

	for (const TCHAR *Invalid : {TEXT(""), TEXT("environment['a']"), TEXT("environment['a'] = '1'"), TEXT("environment['a'] == 1"), TEXT("environment['a'] == '1"), TEXT("environment['a'] == '1' &&"), TEXT("(environment['a'] == '1')"), TEXT("location.x.y == '1'"), TEXT("possessedBy?.name == 'x'"), TEXT("object.x == '1'")})
	{
		FSimFormula Formula;
		FString Error;
		TestFalse(FString::Printf(TEXT("rejects: %s"), Invalid), FSimFormula::Parse(Invalid, Formula, Error));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSimValidationTest, "KishiSimulation.Validation", SimTestFlags)
bool FSimValidationTest::RunTest(const FString &)
{
	const TMap<FString, FString> Valid = MakeCaseFiles();
	FSimCase Case;
	TArray<FString> Errors;
	TestTrue(TEXT("the unchanged case loads"), LoadFiles(Valid, Case, Errors));
	for (const FString &Error : Errors)
	{
		AddError(Error);
	}

	/** Changes one thing in one file, and expects an error that names the file and contains Expected. */
	const auto ExpectError = [&](const TCHAR *File, const TCHAR *Old, const TCHAR *New, const TCHAR *Expected) {
		TMap<FString, FString> Files = Valid;
		FString &Text = Files[File];
		const FString Before = Text;
		Text = Text.Replace(Old, New, ESearchCase::CaseSensitive);
		TestNotEqual(FString::Printf(TEXT("the test changes %s"), File), Text, Before);
		TArray<FString> Found;
		TestFalse(FString::Printf(TEXT("fails: %s"), Expected), LoadFiles(Files, Case, Found));
		const bool bReported = Found.ContainsByPredicate([&](const FString &Error) { return Error.StartsWith(File) && Error.Contains(Expected); });
		TestTrue(FString::Printf(TEXT("reports \"%s\" among: %s"), Expected, *FString::Join(Found, TEXT(" / "))), bReported);
	};
	ExpectError(TEXT("Case.json"), TEXT("`suspect`"), TEXT("suspect"), TEXT("invalid JSON"));
	ExpectError(TEXT("Case.json"), TEXT("[`key`]"), TEXT("[`kye`]"), TEXT("there is no object \"kye\""));
	ExpectError(TEXT("Case.json"), TEXT("`timeout`"), TEXT("`environment['gate'] == 'shut'`"), TEXT("exactly one ending"));
	ExpectError(TEXT("Case.json"), TEXT("environment['gate']"), TEXT("environment['gaet']"), TEXT("no \"gaet\""));
	ExpectError(TEXT("Locations/yard.json"), TEXT("`seconds`:4"), TEXT("`seconds`:0"), TEXT("at least 1"));
	ExpectError(TEXT("Locations/door.json"), TEXT("{`id`:`door`}"), TEXT("{`id`:`door`,`parent`:`door`}"), TEXT("loop"));
	ExpectError(TEXT("Subjects/guard.json"), TEXT("completionCondition"), TEXT("completionCondtion"), TEXT("unknown field"));
	ExpectError(TEXT("Subjects/guard.json"), TEXT(",`severity`:`queued`"), TEXT(""), TEXT("\"severity\" is missing"));
	ExpectError(TEXT("Subjects/guard.json"), TEXT("'made'"), TEXT("'maed'"), TEXT("nothing ever makes guard believe"));
	ExpectError(TEXT("Subjects/guard.json"), TEXT("`becomesObjective`:`check_noise`"), TEXT("`becomesObjective`:`sleep`"), TEXT("there is no objective \"sleep\""));
	ExpectError(TEXT("Subjects/guard.json"), TEXT("`id`:`open_gate`"), TEXT("`id`:`watch`"), TEXT("used twice"));
	ExpectError(TEXT("Subjects/visitor.json"), TEXT("`schedule`:{`before`:`00:00:30`}"), TEXT("`label`:`wait`"), TEXT("can never resolve"));
	ExpectError(TEXT("Subjects/visitor.json"), TEXT("`schedule`:{`before`:`00:00:30`}"), TEXT("`terminal`:true"), TEXT("can never be reached"));
	ExpectError(TEXT("Subjects/visitor.json"), TEXT("00:00:30"), TEXT("0:30"), TEXT("HH:MM:SS"));
	ExpectError(TEXT("Conversations/at_the_gate.json"), TEXT("`begged`"), TEXT("`cried`"), TEXT("no flag \"cried\""));

	ExpectError(TEXT("Conversations/at_the_gate.json"), TEXT("`begged`"), TEXT("`crushed`"), TEXT("can't say anything about that trait"));
	ExpectError(TEXT("Conversations/at_the_gate.json"), TEXT("`atMost`:0.4"), TEXT("`atMost`:0.1"), TEXT("can never get there"));
	ExpectError(TEXT("Subjects/guard.json"), TEXT(",`bold`:0.5"), TEXT(""), TEXT("the trait \"bold\" is missing"));
	ExpectError(TEXT("Subjects/guard.json"), TEXT("`bold`:0.5"), TEXT("`bold`:0.5,`tall`:0.5"), TEXT("\"tall\" is not one of the traits"));

	// Moments: in time order, and each conversation in one cutscene.
	TMap<FString, FString> WithBeats = Valid;
	WithBeats.Add(TEXT("Beats.json"), TEXT("{`beats`:[{`id`:`start`,`label`:`Start`,`at`:`00:00:00`},")
		TEXT("{`id`:`gate`,`label`:`At the gate`,`at`:`00:00:10`,`transition`:`Later.`,")
		TEXT("`required`:{`id`:`ask`,`label`:`Ask`,`conversations`:[`at_the_gate`]}}]}"));
	Errors.Reset();
	TestTrue(TEXT("the case with moments loads"), LoadFiles(WithBeats, Case, Errors));
	TestEqual(TEXT("two moments"), Case.Beats.Num(), 2);
	TestEqual(TEXT("the second at 10 s"), Case.Beats.Num() == 2 ? Case.Beats[1].Time : 0, 10);
	const auto ExpectBeatError = [&](const TCHAR *Old, const TCHAR *New, const TCHAR *Expected) {
		TMap<FString, FString> Files = WithBeats;
		Files[TEXT("Beats.json")] = Files[TEXT("Beats.json")].Replace(Old, New, ESearchCase::CaseSensitive);
		TArray<FString> Found;
		TestFalse(FString::Printf(TEXT("fails: %s"), Expected), LoadFiles(Files, Case, Found));
		const bool bReported = Found.ContainsByPredicate([&](const FString &Error) { return Error.StartsWith(TEXT("Beats.json")) && Error.Contains(Expected); });
		TestTrue(FString::Printf(TEXT("reports \"%s\" among: %s"), Expected, *FString::Join(Found, TEXT(" / "))), bReported);
	};
	ExpectBeatError(TEXT("`00:00:10`"), TEXT("`00:00:00`"), TEXT("later than the moment before"));
	ExpectBeatError(TEXT("`at`:`00:00:10`"), TEXT("`at`:`00:00:10`,`when`:`environment['nothing'] == 'true'`"), TEXT("no \"nothing\""));
	ExpectBeatError(TEXT("[`at_the_gate`]"), TEXT("[`at_the_door`]"), TEXT("at_the_door"));
	ExpectBeatError(TEXT("[`at_the_gate`]}"), TEXT("[`at_the_gate`]},`optional`:[{`id`:`again`,`label`:`Again`,`conversations`:[`at_the_gate`]}]"), TEXT("already in another cutscene"));
	ExpectBeatError(TEXT("`id`:`ask`"), TEXT("`id`:`ask`,`scene`:`yard`"), TEXT("unknown field"));
	ExpectBeatError(TEXT("[`at_the_gate`]}"), TEXT("[`at_the_gate`],`prompts`:[{`subject`:`guard`,`label`:`Now`}]}"), TEXT("exactly one of"));
	ExpectBeatError(TEXT("[`at_the_gate`]}"), TEXT("[`at_the_gate`],`prompts`:[{`subject`:`guard`,`after`:`elsewhere`,`label`:`Now`}]}"), TEXT("not a conversation of this cutscene"));
	ExpectBeatError(TEXT("[`at_the_gate`]}"), TEXT("[`at_the_gate`],`prompts`:[{`subject`:`guard`,`during`:`dream`,`label`:`Now`}]}"), TEXT("no objective \"dream\""));
	// Looks: at a subject, an object or a crowd, by the narrator or a subject, with a source.
	const TCHAR *Look = TEXT("{`beats`:[{`id`:`start`");
	ExpectBeatError(Look, TEXT("{`looks`:[{`of`:`ghost`,`by`:`narrator`,`text`:`A ghost.`,`source`:`assumed`}],`beats`:[{`id`:`start`"), TEXT("no subject, object or crowd \"ghost\""));
	ExpectBeatError(Look, TEXT("{`looks`:[{`of`:`guard`,`by`:`stranger`,`text`:`Hm.`,`source`:`assumed`}],`beats`:[{`id`:`start`"), TEXT("neither the narrator nor a subject"));
	ExpectBeatError(Look, TEXT("{`looks`:[{`of`:`guard`,`by`:`narrator`,`text`:`A guard.`}],`beats`:[{`id`:`start`"), TEXT("source"));
	ExpectBeatError(Look, TEXT("{`looks`:[{`of`:`guard`,`by`:`narrator`,`text`:`A.`,`source`:`assumed`},{`of`:`guard`,`by`:`guard`,`text`:`B.`,`source`:`assumed`}],`beats`:[{`id`:`start`"), TEXT("already a look at \"guard\""));
	// Crowds: with a state for every case, the last one without a condition.
	const TCHAR *Crowd = TEXT("{`crowds`:[{`id`:`visitors`,`states`:[{`id`:`in`,`label`:`going in`,`when`:`environment['gate'] == 'open'`,`line`:`They push.`},{`id`:`out`,`label`:`waiting`,`line`:`They wait.`}]}],`looks`:[{`of`:`visitors`,`by`:`narrator`,`text`:`People.`,`source`:`assumed`}],`beats`:[{`id`:`start`");
	ExpectBeatError(Look, *FString(Crowd).Replace(TEXT("['gate']"), TEXT("['gaet']")), TEXT("no \"gaet\""));
	ExpectBeatError(Look, *FString(Crowd).Replace(TEXT("`label`:`waiting`"), TEXT("`label`:`waiting`,`when`:`environment['gate'] == 'shut'`")), TEXT("the last state"));
	{
		TMap<FString, FString> Files = WithBeats;
		Files[TEXT("Beats.json")] = Files[TEXT("Beats.json")].Replace(Look, Crowd, ESearchCase::CaseSensitive);
		Files[TEXT("Objects/key.json")] = Files[TEXT("Objects/key.json")].Replace(TEXT("`id`:`safe`"), TEXT("`id`:`safe`,`line`:`On his belt.`"));
		Files[TEXT("Subjects/visitor.json")] = Files[TEXT("Subjects/visitor.json")].Replace(TEXT("`schedule`:{`before`:`00:00:30`}"), TEXT("`thought`:`Is it open yet?`,`schedule`:{`before`:`00:00:30`}"));
		Errors.Reset();
		const bool bLoaded = LoadFiles(Files, Case, Errors);
		TestTrue(FString::Printf(TEXT("the case with looks loads: %s"), *FString::Join(Errors, TEXT(" / "))), bLoaded);
		TestTrue(TEXT("a look at the crowd, by the narrator"), Case.FindLook(TEXT("visitors")) && Case.FindLook(TEXT("visitors"))->By.IsNone());
		TestNull(TEXT("no look at the guard"), Case.FindLook(TEXT("guard")));
		const FSimObject *Key = FSimCase::Find(Case.Objects, TEXT("key"));
		TestEqual(TEXT("the line of the key's state"), Key ? Key->States[0].Line : FString(), FString(TEXT("On his belt.")));
		const FSimSubject *Visitor = FSimCase::Find(Case.Subjects, TEXT("visitor"));
		TestTrue(TEXT("what the visitor thinks"), Visitor && Visitor->Objectives.ContainsByPredicate([](const FSimObjective &Objective) { return Objective.Thought == TEXT("Is it open yet?"); }));
		USimSession &Session = *NewObject<USimSession>();
		Session.StartCase(Case);
		TestTrue(TEXT("the crowd waits at first"), Session.GetCrowdState(TEXT("visitors")) && Session.GetCrowdState(TEXT("visitors"))->Id == TEXT("out"));
		while (Session.Step())
		{
		}
		TestTrue(TEXT("it goes in once the gate is open"), Session.GetCrowdState(TEXT("visitors")) && Session.GetCrowdState(TEXT("visitors"))->Id == TEXT("in"));
	}

	TMap<FString, FString> NoRoute = Valid;
	NoRoute[TEXT("Locations/yard.json")] = TEXT("{`id`:`yard`}");
	Errors.Reset();
	LoadFiles(NoRoute, Case, Errors);
	TestTrue(TEXT("reports a missing route"), Errors.ContainsByPredicate([](const FString &Error) { return Error.Contains(TEXT("no route from \"yard\" to \"hall\"")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSimSessionTest, "KishiSimulation.Session", SimTestFlags)
bool FSimSessionTest::RunTest(const FString &)
{
	FSimCase Case;
	TArray<FString> Errors;
	if (!TestTrue(TEXT("loads"), LoadFiles(MakeCaseFiles(), Case, Errors)))
	{
		return false;
	}
	USimSession &Session = *NewObject<USimSession>();

	// Untouched: 30s wait, 7s walk, 10s talk, then the guard walks 3s and takes 2s to open the gate.
	Session.StartCase(Case);
	TestEqual(TEXT("the guard's key is safe"), Session.GetObjectState(TEXT("key")), FName(TEXT("safe")));
	StepTo(Session, 36);
	TestEqual(TEXT("not open before the visitor arrives"), Session.GetOpenConversations().Num(), 0);
	StepTo(Session, 37);
	TestEqual(TEXT("open on arrival"), Session.GetOpenConversations().Num(), 1);
	StepTo(Session, 47);
	TestEqual(TEXT("closed after openSeconds"), Session.GetOpenConversations().Num(), 0);
	TestEqual(TEXT("the visitor has the key"), Session.GetObjectState(TEXT("key")), FName(TEXT("taken")));
	StepTo(Session, 1000);
	TestEqual(TEXT("ending"), Session.GetEnding(), FName(TEXT("opened")));
	TestEqual(TEXT("end time: the guard notices one step after being told"), Session.GetClock(), 53);
	TestEqual(TEXT("flags"), Session.GetFlags(), TArray<FName>({TEXT("asked")}));
	TestFalse(TEXT("no steps after the end"), Session.Step());

	// A queued interruption returns to the interrupted objective, and one hit mid-walk finishes its link.
	Session.StartCase(Case);
	TestFalse(TEXT("unknown keyword"), Session.Inject(TEXT("guard"), TEXT("nonsense")));
	TestTrue(TEXT("inject"), Session.Inject(TEXT("guard"), TEXT("noise")));
	StepTo(Session, 1);
	TestTrue(TEXT("accepted"), HasEvent(Session, ESimEventType::InjectAccepted, TEXT("guard"), TEXT("noise")));
	TestEqual(TEXT("the watch waits under the noise"), Session.GetObjectiveStack(TEXT("guard")), TArray<FName>({TEXT("watch"), TEXT("check_noise")}));
	FName To;
	float Progress;
	TestTrue(TEXT("walking to the door"), Session.GetSubjectMove(TEXT("guard"), To, Progress) && To == TEXT("door"));
	const float FirstProgress = Progress;
	StepTo(Session, 2);
	Session.GetSubjectMove(TEXT("guard"), To, Progress);
	TestEqual(TEXT("a third of the way further each second"), Progress - FirstProgress, 1.f / 3.f, 0.001f);
	StepTo(Session, 12);
	TestFalse(TEXT("not walking any more"), Session.GetSubjectMove(TEXT("guard"), To, Progress));
	TestEqual(TEXT("back in the hall: 3s there, 5s checking, 3s back"), Session.GetSubjectLocation(TEXT("guard")), FName(TEXT("hall")));
	TestEqual(TEXT("watching again"), Session.GetObjectiveStack(TEXT("guard")), TArray<FName>({TEXT("watch")}));

	// A gate above its limit resists.
	Session.Inject(TEXT("guard"), TEXT("fire"));
	Session.Inject(TEXT("visitor"), TEXT("fire"));
	StepTo(Session, 13);
	TestTrue(TEXT("the guard resists"), HasEvent(Session, ESimEventType::InjectResisted, TEXT("guard"), TEXT("fire")));
	TestTrue(TEXT("the visitor ignores it"), HasEvent(Session, ESimEventType::InjectIgnored, TEXT("visitor"), TEXT("fire")));

	// Focusing stops the clock. An inject during a conversation waits for it to end.
	StepTo(Session, 37);
	TestTrue(TEXT("focus"), Session.FocusConversation(TEXT("at_the_gate")));
	TestFalse(TEXT("the clock is stopped"), Session.Step());
	TestEqual(TEXT("he is too bold to beg"), Session.GetLockedOutcomes(TEXT("at_the_gate")), TArray<FName>({TEXT("beg")}));
	TestFalse(TEXT("a locked outcome is refused"), Session.FinishConversation(TEXT("beg")));
	TestFalse(TEXT("an unknown outcome is refused"), Session.FinishConversation(TEXT("shout")));
	TestTrue(TEXT("finish"), Session.FinishConversation(TEXT("ask")));
	StepTo(Session, 38);
	TestTrue(TEXT("flag"), Session.GetFlags().Contains(TEXT("asked")));

	// What happened in earlier runs moves the traits, but only within their range.
	FSimTrait Bold;
	Session.StartCase(Case, {TEXT("laughed_at"), TEXT("asked")});
	Session.GetTrait(TEXT("visitor"), TEXT("bold"), Bold);
	TestEqual(TEXT("the next run starts lower"), Bold.Value, 0.4f);
	StepTo(Session, 37);
	TestEqual(TEXT("exactly at the limit counts"), Session.GetAvailableOutcomes(TEXT("at_the_gate")), TArray<FName>({TEXT("beg")}));
	StepTo(Session, 1000);
	TestEqual(TEXT("a shy visitor begs by himself"), Session.GetFlags(), TArray<FName>({TEXT("begged")}));
	TestEqual(TEXT("the change stops at the range"), Case.GetStartingTrait(TEXT("visitor"), TEXT("bold"), {TEXT("crushed")}).Value, 0.2f);
	TestEqual(TEXT("real evidence changes nothing"), Case.GetStartingTrait(TEXT("visitor"), TEXT("calm"), {TEXT("asked")}).Value, 0.5f);

	// A crisis abandons the plan: the gate is never opened.
	FSimCase Nervous = Case;
	for (FSimSubject &Subject : Nervous.Subjects)
	{
		if (FSimTrait *Calm = Subject.Traits.Find(TEXT("calm")))
		{
			Calm->Value = Calm->Min = Calm->Max = 0.3f;
		}
	}
	Session.StartCase(Nervous);
	Session.Inject(TEXT("guard"), TEXT("fire"));
	StepTo(Session, 1000);
	TestEqual(TEXT("time runs out"), Session.GetEnding(), FName(TEXT("late")));
	TestEqual(TEXT("at the end time"), Session.GetClock(), 90);

	// Replaying the player's inputs gives the same run, up to any time.
	Session.StartCase(Case, {TEXT("asked")});
	TestTrue(TEXT("inject"), Session.Inject(TEXT("guard"), TEXT("noise")));
	StepTo(Session, 37);
	TestTrue(TEXT("focus at the gate"), Session.FocusConversation(TEXT("at_the_gate")));
	TestTrue(TEXT("finish at the gate"), Session.FinishConversation(TEXT("ask")));
	StepTo(Session, 45);
	const int32 Until = Session.GetClock(); // Where the run got to: it may have ended before 45.
	const FName Ending = Session.GetEnding();
	const TArray<FSimInput> Inputs = Session.GetInputs();
	const TArray<FSimEvent> Played = Session.GetLog();
	TestEqual(TEXT("three inputs"), Inputs.Num(), 3);
	Session.StartCase(Case, Session.GetEarlierFlags());
	TestTrue(TEXT("replay"), Session.Replay(Inputs, Until));
	TestEqual(TEXT("same ending"), Session.GetEnding(), Ending);
	TestEqual(TEXT("same log"), Session.GetLog().Num(), Played.Num());
	TestTrue(TEXT("same events"), Algo::CompareByPredicate(Session.GetLog(), Played, [](const FSimEvent &A, const FSimEvent &B) { return A.ToString() == B.ToString(); }));
	TestEqual(TEXT("the inputs are kept"), Session.GetInputs().Num(), 3);
	TestEqual(TEXT("and the earlier flags"), Session.GetEarlierFlags(), TArray<FName>({TEXT("asked")}));
	Session.StartCase(Case);
	TestFalse(TEXT("an outcome that never opened fails"), Session.Replay({{5, ESimInputType::Finish, NAME_None, TEXT("ask")}}, 10));

	// Edits for debugging change the run at once, and replay like the player's inputs.
	Session.StartCase(Case);
	StepTo(Session, 5);
	const auto Edit = [&Session](ESimInputType Type, FName Subject, FName Id, const FString &Value) {
		FSimInput Input;
		Input.Type = Type;
		Input.Subject = Subject;
		Input.Id = Id;
		Input.Value = Value;
		return Session.Edit(Input);
	};
	FSimTrait Calm;
	TestTrue(TEXT("set a trait"), Edit(ESimInputType::SetTrait, TEXT("guard"), TEXT("calm"), TEXT("0.25")) && Session.GetTrait(TEXT("guard"), TEXT("calm"), Calm));
	TestEqual(TEXT("the trait is set"), Calm.Value, 0.25f);
	TestFalse(TEXT("an unknown trait fails"), Edit(ESimInputType::SetTrait, TEXT("guard"), TEXT("height"), TEXT("0.5")));
	TestTrue(TEXT("set a world value"), Edit(ESimInputType::SetEnvironment, NAME_None, TEXT("edited"), TEXT("yes")));
	TestEqual(TEXT("the world value is set"), Session.GetEnvironment(TEXT("edited")), FString(TEXT("yes")));
	TestTrue(TEXT("raise a flag"), Edit(ESimInputType::SetFlag, NAME_None, TEXT("edited_flag"), TEXT("true")) && Session.GetFlags().Contains(TEXT("edited_flag")));
	TestTrue(TEXT("take a flag back"), Edit(ESimInputType::SetFlag, NAME_None, TEXT("edited_flag"), FString()) && !Session.GetFlags().Contains(TEXT("edited_flag")));
	TestTrue(TEXT("open a conversation by force"), Edit(ESimInputType::OpenConversation, NAME_None, TEXT("at_the_gate"), FString()) && Session.GetOpenConversations().Contains(TEXT("at_the_gate")));
	TestFalse(TEXT("not twice"), Edit(ESimInputType::OpenConversation, NAME_None, TEXT("at_the_gate"), FString()));
	TestTrue(TEXT("finish it by force"), Session.FocusConversation(TEXT("at_the_gate")) && Edit(ESimInputType::ForceFinish, NAME_None, TEXT("ask"), FString()));
	StepTo(Session, 20);
	const TArray<FSimEvent> Edited = Session.GetLog();
	const TArray<FSimInput> Edits = Session.GetInputs();
	const int32 EditedUntil = Session.GetClock();
	Session.StartCase(Case);
	TestTrue(TEXT("edits replay"), Session.Replay(Edits, EditedUntil));
	TestTrue(TEXT("with the same events"), Algo::CompareByPredicate(Session.GetLog(), Edited, [](const FSimEvent &A, const FSimEvent &B) { return A.ToString() == B.ToString(); }));

	// Speed only changes how many steps run.
	Session.StartCase(Case);
	Session.TimeScale = 10.f;
	Session.Advance(0.55f);
	TestEqual(TEXT("5 whole steps"), Session.GetClock(), 5);
	Session.Advance(0.05f);
	TestEqual(TEXT("the rest is kept"), Session.GetClock(), 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSimRouteTest, "KishiSimulation.Routes", SimTestFlags)
bool FSimRouteTest::RunTest(const FString &)
{
	TMap<FString, FString> Files = MakeCaseFiles();
	Files.Add(TEXT("Routes.json"), TEXT("{`vehicles`:[{`id`:`bus`,`route`:`north`}],`routes`:[")
		TEXT("{`id`:`north`,`seconds`:40,`points`:[{`lat`:0,`lon`:0},{`lat`:4,`lon`:0}]},")
		TEXT("{`id`:`round`,`seconds`:8,`loop`:true,`points`:[{`lat`:1,`lon`:0},{`lat`:1,`lon`:1},{`lat`:0,`lon`:1},{`lat`:0,`lon`:0}]}]}"));
	FString &Guard = Files[TEXT("Subjects/guard.json")];
	Guard = Guard.Replace(TEXT("{`id`:`check_noise`,"), TEXT("{`id`:`check_noise`,`onStart`:{`setRoute`:[{`vehicleId`:`bus`,`routeId`:`round`}]},"));
	FSimCase Case;
	TArray<FString> Errors;
	if (!TestTrue(TEXT("loads"), LoadFiles(Files, Case, Errors)))
	{
		return false;
	}
	USimSession &Session = *NewObject<USimSession>();
	Session.StartCase(Case);
	FVector2D Position;
	float Course;
	const auto Expect = [&](const TCHAR *What, const FVector2D &Expected, float ExpectedCourse) {
		TestTrue(TEXT("there is a bus"), Session.GetVehiclePosition(TEXT("bus"), Position, Course));
		TestTrue(FString::Printf(TEXT("%s: at %s, course %.0f"), What, *Position.ToString(), Course), Position.Equals(Expected, 0.01f) && FMath::IsNearlyEqual(Course, ExpectedCourse, 1.f));
	};
	StepTo(Session, 4);
	Expect(TEXT("a tenth of the way after 4 of 40 seconds"), FVector2D(0.4f, 0.f), 0.f);
	Session.Inject(TEXT("guard"), TEXT("noise"));
	StepTo(Session, 5);
	Expect(TEXT("takes the new route from where it is"), FVector2D(0.5f, 0.f), 0.f);
	StepTo(Session, 7);
	Expect(TEXT("a quarter of the round, after half a degree to get there"), FVector2D(1.f, 0.5f), 90.f);
	StepTo(Session, 15);
	Expect(TEXT("the same place one round later"), FVector2D(1.f, 0.5f), 90.f);

	Files[TEXT("Routes.json")] = Files[TEXT("Routes.json")].Replace(TEXT("`route`:`north`"), TEXT("`route`:`south`"));
	TestFalse(TEXT("an unknown route is an error"), LoadFiles(Files, Case, Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSimAnchorTest, "KishiSimulation.Anchors", SimTestFlags)
bool FSimAnchorTest::RunTest(const FString &)
{
	FSimCase Case;
	for (const TCHAR *Id : {TEXT("house"), TEXT("kitchen"), TEXT("attic")})
	{
		Case.Locations.AddDefaulted_GetRef().Id = Id;
	}
	Case.Locations[1].Parent = TEXT("house");
	FSimLink Link;
	Link.To = TEXT("kitchen");
	Case.Locations[2].Links.Add(Link);

	UWorld *World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	for (const TCHAR *Name : {TEXT("house"), TEXT("house.cat"), TEXT("house.cat")})
	{
		World->SpawnActor<ASimAnchorActor>()->Anchor->AnchorName = Name;
	}
	TArray<FString> Problems;
	const FSimAnchorSet Anchors = USimAnchorLibrary::CollectAnchors(World, Case, Problems);
	TestEqual(TEXT("reports the duplicate and the missing anchor"), Problems.Num(), 2);

	Case.Locations[0].Scene = TEXT("home");
	Case.Locations[2].Scene = TEXT("roof");
	TestEqual(TEXT("a place is in the scene of what contains it"), Case.GetScene(TEXT("kitchen")), FName(TEXT("home")));
	USimAnchorLibrary::CollectAnchors(World, Case, Problems, TEXT("home"));
	TestEqual(TEXT("other scenes don't need their anchors"), Problems.Num(), 1);

	const auto Find = [&](FName Location, FName Entity) {
		const USimAnchorComponent *Found = Cast<USimAnchorComponent>(USimAnchorLibrary::FindAnchor(Anchors, Case, Location, Entity));
		return Found ? Found->AnchorName : NAME_None;
	};
	TestEqual(TEXT("own spot"), Find(TEXT("house"), TEXT("cat")), FName(TEXT("house.cat")));
	TestEqual(TEXT("shared spot"), Find(TEXT("house"), TEXT("dog")), FName(TEXT("house")));
	TestEqual(TEXT("parent"), Find(TEXT("kitchen"), TEXT("dog")), FName(TEXT("house")));
	TestEqual(TEXT("none"), Find(TEXT("attic"), TEXT("dog")), FName());

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
