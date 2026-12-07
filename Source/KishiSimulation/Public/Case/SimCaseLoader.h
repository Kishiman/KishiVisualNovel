#pragma once

#include "CoreMinimal.h"
#include "Case/SimCaseTypes.h"

/** Reads and validates a case folder. The format is documented in the project's Docs/SIMULATION_SCHEMA.md. */
struct KISHISIMULATION_API FSimCaseLoader
{
	/** Returns false and leaves OutCase alone if anything is wrong. Each error names its file and field; all of them are reported together. */
	static bool LoadFolder(const FString &Folder, FSimCase &OutCase, TArray<FString> &OutErrors);
};
