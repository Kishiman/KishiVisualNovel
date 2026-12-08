#include "SimRunCommandlet.h"

#include "Case/SimCaseGuide.h"
#include "Case/SimCaseLoader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Session/SimSession.h"

#include <cstdio>

namespace
{
	const TCHAR *HelpText = TEXT("  Enter                       go on to the next thing that happens\n")
		TEXT("  until <id or HH:MM:SS>      go on until a conversation opens, an objective starts, or that time\n")
		TEXT("  choose <outcome>            decide how the open conversation ends\n")
		TEXT("  inject <subject> <keyword>  put a keyword in someone's mind\n")
		TEXT("  who                         where everyone is and what they are doing\n")
		TEXT("  keywords                    the keywords of this case\n")
		TEXT("  end                         go on to the end\n")
		TEXT("  again                       go on to the end, then start a new run with what this one changed\n")
		TEXT("  quit");

	// Straight to the console, because the log would add its own text to each line.
	void Print(const FString &Text, bool bNewLine = true)
	{
		fputs(TCHAR_TO_UTF8(*Text), stdout);
		if (bNewLine)
		{
			fputs("\n", stdout);
		}
		fflush(stdout);
	}

	FString TimeText(int32 Time)
	{
		return FString::Printf(TEXT("%02d:%02d:%02d"), Time / 3600, Time / 60 % 60, Time % 60);
	}

	const FSimObjective *FindObjective(const FSimCase &Case, FName Subject, FName Objective)
	{
		const FSimSubject *Found = FSimCase::Find(Case.Subjects, Subject);
		return Found ? FSimCase::Find(Found->Objectives, Objective) : nullptr;
	}
}

int32 USimRunCommandlet::Main(const FString &Params)
{
	FString Folder, ScriptFile;
	FParse::Value(*Params, TEXT("case="), Folder);
	FParse::Value(*Params, TEXT("script="), ScriptFile);
	const bool bPlay = FParse::Param(*Params, TEXT("play"));
	bDetails = FParse::Param(*Params, TEXT("details"));

	TArray<FString> Script;
	if (!ScriptFile.IsEmpty() && !FFileHelper::LoadFileToStringArray(Script, *ScriptFile))
	{
		Print(TEXT("Can't read the script ") + ScriptFile);
		return 1;
	}
	FSimCase Case;
	TArray<FString> Errors;
	const FString FullFolder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Folder);
	if (!FSimCaseLoader::LoadFolder(FullFolder, Case, Errors))
	{
		Print(FString::Printf(TEXT("%d errors in %s:\n%s"), Errors.Num(), *Folder, *FString::Join(Errors, TEXT("\n"))));
		return 1;
	}

	if (FParse::Param(*Params, TEXT("guide")))
	{
		const bool bSaved = FFileHelper::SaveStringToFile(FSimCaseGuide::Write(Case), *(FullFolder / TEXT("GUIDE.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		Print((bSaved ? TEXT("Wrote ") : TEXT("Can't write ")) + Folder / TEXT("GUIDE.md"));
		return bSaved ? 0 : 1;
	}

	Session = NewObject<USimSession>(this);
	Print(FString::Printf(TEXT("\n=== %s ==="), *Case.Label));
	if (!Case.GetDateText(0).IsEmpty())
	{
		Print(FString::Printf(TEXT("00:00:00 is %s, %s"), *Case.GetDateText(0), *Case.GetTimeText(0)));
	}
	StartRun(Case);

	for (int32 Index = 0; Index < Script.Num() && !bQuit; ++Index)
	{
		const FString Line = Script[Index].TrimStartAndEnd();
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#")))
		{
			continue;
		}
		Print(TEXT("> ") + Line);
		if (!Execute(Line))
		{
			Print(FString::Printf(TEXT("Stopped at line %d of %s"), Index + 1, *ScriptFile));
			return 1;
		}
	}
	if (bPlay)
	{
		Print(HelpText);
		ANSICHAR Buffer[512];
		while (!bQuit)
		{
			PrintResult();
			Print(TEXT("> "), false);
			if (!fgets(Buffer, sizeof(Buffer), stdin))
			{
				break;
			}
			Execute(FString(UTF8_TO_TCHAR(Buffer)).TrimStartAndEnd());
		}
	}
	if (!bQuit)
	{
		RunUntil([](const FSimEvent &) { return false; });
		PrintResult();
	}
	return 0;
}

bool USimRunCommandlet::Execute(const FString &Line)
{
	const FSimCase &Case = Session->GetCase();
	TArray<FString> Words;
	Line.ParseIntoArrayWS(Words);
	const FString Command = Words.Num() > 0 ? Words[0] : TEXT("next");
	const auto Fail = [](const FString &Message) {
		Print(TEXT("  ") + Message);
		return false;
	};

	if (Command == TEXT("next"))
	{
		RunUntil([](const FSimEvent &Event) { return Event.Type == ESimEventType::ObjectiveStarted || Event.Type == ESimEventType::ConversationOpened || Event.Type == ESimEventType::ConversationClosed; });
		return true;
	}
	if (Command == TEXT("until") && Words.Num() == 2)
	{
		TArray<FString> Parts;
		if (Words[1].ParseIntoArray(Parts, TEXT(":")) == 3)
		{
			const int32 Time = FCString::Atoi(*Parts[0]) * 3600 + FCString::Atoi(*Parts[1]) * 60 + FCString::Atoi(*Parts[2]);
			while (Session->GetClock() < Time && Session->Step())
			{
				PrintNewEvents();
			}
			return Session->GetClock() == Time || Fail(FString::Printf(TEXT("it is already %s"), *TimeText(Session->GetClock())));
		}
		// An objective can share its name with the conversation it opens, which may open later.
		const FName Id(*Words[1]);
		const bool bConversation = FSimCase::Find(Case.Conversations, Id) != nullptr;
		if (!bConversation && !Case.Subjects.ContainsByPredicate([Id](const FSimSubject &Subject) { return FSimCase::Find(Subject.Objectives, Id) != nullptr; }))
		{
			return Fail(FString::Printf(TEXT("there is no conversation or objective \"%s\""), *Words[1]));
		}
		const ESimEventType Type = bConversation ? ESimEventType::ConversationOpened : ESimEventType::ObjectiveStarted;
		return RunUntil([&](const FSimEvent &Event) { return Event.Type == Type && Event.Id == Id; }) || Fail(FString::Printf(TEXT("the run ended before \"%s\""), *Words[1]));
	}
	if (Command == TEXT("choose") && Words.Num() == 2)
	{
		const FName Outcome(*Words[1]);
		for (const FName Conversation : Session->GetOpenConversations())
		{
			if (Session->GetAvailableOutcomes(Conversation).Contains(Outcome) && Session->FocusConversation(Conversation))
			{
				Session->FinishConversation(Outcome);
				Session->Step();
				PrintNewEvents();
				return true;
			}
		}
		return Fail(FString::Printf(TEXT("\"%s\" can't be chosen now"), *Words[1]));
	}
	if (Command == TEXT("inject") && Words.Num() == 3)
	{
		if (!Session->Inject(FName(*Words[1]), FName(*Words[2])))
		{
			return Fail(TEXT("no such subject or keyword. Try who and keywords"));
		}
		Session->Step();
		PrintNewEvents();
		return true;
	}
	if (Command == TEXT("who"))
	{
		PrintSubjects();
		return true;
	}
	if (Command == TEXT("keywords"))
	{
		for (const FSimKeyword &Keyword : Case.Keywords)
		{
			Print(FString::Printf(TEXT("  %-20s %s"), *Keyword.Id.ToString(), *Keyword.Label));
		}
		return true;
	}
	if (Command == TEXT("end"))
	{
		RunUntil([](const FSimEvent &) { return false; });
		return true;
	}
	if (Command == TEXT("again"))
	{
		RunUntil([](const FSimEvent &) { return false; });
		PrintResult();
		for (const FName Flag : Session->GetFlags())
		{
			EarlierFlags.AddUnique(Flag);
		}
		StartRun(Case);
		return true;
	}
	if (Command == TEXT("quit"))
	{
		bQuit = true;
		return true;
	}
	Print(HelpText);
	return Command == TEXT("help");
}

bool USimRunCommandlet::RunUntil(TFunctionRef<bool(const FSimEvent &Event)> Matches)
{
	while (Session->Step())
	{
		const int32 FirstEvent = PrintedEvents;
		PrintNewEvents();
		for (int32 Index = FirstEvent; Index < PrintedEvents; ++Index)
		{
			if (Matches(Session->GetLog()[Index]))
			{
				return true;
			}
		}
	}
	return false;
}

void USimRunCommandlet::PrintNewEvents()
{
	for (; PrintedEvents < Session->GetLog().Num(); ++PrintedEvents)
	{
		PrintEvent(Session->GetLog()[PrintedEvents]);
	}
}

void USimRunCommandlet::PrintEvent(const FSimEvent &Event) const
{
	if (bDetails)
	{
		Print(Event.ToString());
	}
	const FSimCase &Case = Session->GetCase();
	const FString Subject = Event.Subject.ToString();
	const FString Id = Event.Id.ToString();
	const FSimConversation *Conversation = FSimCase::Find(Case.Conversations, Event.Id);
	const FSimObjective *Objective = FindObjective(Case, Event.Subject, Event.Id);
	FString Text;
	switch (Event.Type)
	{
	case ESimEventType::ObjectiveStarted:
		Text = FString::Printf(TEXT("%s: %s  [%s]"), *Subject, Objective ? *Objective->Label : TEXT(""), *Id);
		break;
	case ESimEventType::ObjectiveInterrupted:
		Text = FString::Printf(TEXT("%s drops %s"), *Subject, *Event.From.ToString());
		break;
	case ESimEventType::ObjectiveResumed:
		Text = FString::Printf(TEXT("%s goes back to %s"), *Subject, *Id);
		break;
	case ESimEventType::FlagRaised:
		Text = FString::Printf(TEXT("  + %s"), *Id);
		break;
	case ESimEventType::InjectAccepted:
		Text = FString::Printf(TEXT("%s is influenced by \"%s\""), *Subject, *Id);
		break;
	case ESimEventType::InjectResisted:
		Text = FString::Printf(TEXT("%s resists \"%s\" (%s)"), *Subject, *Id, *Event.From.ToString());
		break;
	case ESimEventType::InjectIgnored:
		Text = FString::Printf(TEXT("\"%s\" means nothing to %s right now"), *Id, *Subject);
		break;
	case ESimEventType::ConversationOpened:
		Text = FString::Printf(TEXT("* %s  [%s, %ds]"), *Conversation->Label, *Id, Event.Seconds);
		for (const FSimOutcome &Outcome : Conversation->Outcomes)
		{
			const bool bAvailable = Session->GetAvailableOutcomes(Event.Id).Contains(Outcome.Id);
			Text += FString::Printf(TEXT("\n              %-14s %s%s"), *Outcome.Id.ToString(), *Outcome.Label, bAvailable ? TEXT("") : TEXT(" (locked)"));
		}
		break;
	case ESimEventType::ConversationClosed:
		Text = FString::Printf(TEXT("* %s: %s"), *Subject, *FSimCase::Find(Conversation->Outcomes, Event.From)->Label);
		break;
	default:
		return;
	}
	if (!bDetails || Event.Type == ESimEventType::ConversationOpened)
	{
		Print(TimeText(Event.Time) + TEXT("  ") + Text);
	}
}

void USimRunCommandlet::PrintSubjects() const
{
	for (const FSimSubject &Subject : Session->GetCase().Subjects)
	{
		const TArray<FName> Stack = Session->GetObjectiveStack(Subject.Id);
		Print(FString::Printf(TEXT("  %-20s %-18s %s"), *Subject.Id.ToString(), *Session->GetSubjectLocation(Subject.Id).ToString(), Stack.Num() > 0 ? *Stack.Last().ToString() : TEXT("-")));
	}
}

void USimRunCommandlet::StartRun(const FSimCase &Case)
{
	Session->StartCase(Case, EarlierFlags);
	PrintedEvents = 0;
	bPrintedResult = false;
	if (EarlierFlags.Num() > 0)
	{
		Print(TEXT("\n=== New run+ ==="));
	}
	for (const FSimSubject &Subject : Session->GetCase().Subjects)
	{
		for (const auto &Pair : Subject.Traits)
		{
			FSimTrait Trait;
			Session->GetTrait(Subject.Id, Pair.Key, Trait);
			if (!FMath::IsNearlyEqual(Trait.Value, Pair.Value.Value, 0.001f))
			{
				Print(FString::Printf(TEXT("  %s's %s is now %.0f%% instead of %.0f%%"), *Subject.Id.ToString(), *Pair.Key.ToString(), Trait.Value * 100.f, Pair.Value.Value * 100.f));
			}
		}
	}
	PrintNewEvents();
}

void USimRunCommandlet::PrintResult()
{
	const FSimCase &Case = Session->GetCase();
	const FSimEnding *Ending = FSimCase::Find(Case.Endings, Session->GetEnding());
	if (!Ending || bPrintedResult)
	{
		return;
	}
	bPrintedResult = true;
	Print(FString::Printf(TEXT("\n=== %s: %s  [%s] ==="), *TimeText(Session->GetClock()), *Ending->Label, *Ending->Id.ToString()));
	for (const FSimEvidence &Evidence : Case.Evidence)
	{
		if (Session->GetFlags().Contains(Evidence.Flag))
		{
			Print(FString::Printf(TEXT("  %-10s %-19s %-10s %+4.0f%%  %s"), Evidence.bImaginary ? TEXT("imaginary") : TEXT("real"), *Evidence.Subject.ToString(), *Evidence.Trait.ToString(), Evidence.Weight * 100.f, *Evidence.Note));
		}
	}
}
