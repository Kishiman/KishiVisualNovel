#pragma once

#include "CoreMinimal.h"
#include "Case/SimCaseTypes.h"

/** Sums up the rules of a case as IF / THEN / ONLY IF text for people to read. The wording is documented in the project's Docs/SIMULATION_SCHEMA.md. */
struct KISHISIMULATION_API FSimCaseGuide
{
	/** Markdown. The same case always gives the same text. */
	static FString Write(const FSimCase &Case);
};
