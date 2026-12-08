#pragma once

#include "CoreMinimal.h"
#include "Case/SimCaseTypes.h"
#include "Commandlets/Commandlet.h"

#include "SimRunCommandlet.generated.h"

class USimSession;
struct FSimEvent;

/**
 * Runs a case as text, without a map:
 * UE4Editor-Cmd.exe <project> -run=SimRun -case=Data/Cases/my_case [-play | -script=<file> | -guide] [-details] -silent
 * -guide writes the case's GUIDE.md instead.
 * -play reads commands from the keyboard and -script from a file, one per line; HelpText lists them. With neither, nobody interferes.
 * Returns 1 if the case has errors or a command in the script fails.
 */
UCLASS()
class USimRunCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString &Params) override;

private:
	/** Returns false if the command could not be carried out. */
	bool Execute(const FString &Line);
	/** Steps and prints until an event matches or the run stops. Returns whether one matched. */
	bool RunUntil(TFunctionRef<bool(const FSimEvent &Event)> Matches);
	void PrintNewEvents();
	void PrintEvent(const FSimEvent &Event) const;
	void PrintSubjects() const;
	/** Only once per run. */
	void PrintResult();
	/** Start a run that follows on from the earlier ones. */
	void StartRun(const FSimCase &Case);

	UPROPERTY()
	USimSession *Session = nullptr;

	/** From the runs before this one. */
	TArray<FName> EarlierFlags;
	int32 PrintedEvents = 0;
	bool bPrintedResult = false;
	bool bDetails = false;
	bool bQuit = false;
};
