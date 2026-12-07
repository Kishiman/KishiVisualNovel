#pragma once

#include "CoreMinimal.h"

#include "SimFormula.generated.h"

/** What the left side of a comparison reads. */
UENUM(BlueprintType)
enum class ESimOperand : uint8
{
	/** environment['key']: the true world state. */
	Environment,
	/** object.<id>.<attribute>: what the subject believes about an object. */
	ObjectBelief,
	/** subject.<id>.<attribute>: what the subject believes about a subject. */
	SubjectBelief,
	/** possessedBy?.id: the subject holding the object. */
	HolderId,
	/** possessedBy?.tag: the profile tags of the subject holding the object. */
	HolderTag
};

USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimComparison
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	ESimOperand Operand = ESimOperand::Environment;
	/** The believed entity; unused by the other operands. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Entity;
	/** The environment key or the believed attribute. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FName Attribute;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	bool bNotEqual = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Value;
	/** True for the first comparison and after each ||. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	bool bStartsAlternative = false;
};

/** A condition from the case data, parsed on load. && binds tighter than ||, and there are no parentheses, so a flat list is enough. */
USTRUCT(BlueprintType)
struct KISHISIMULATION_API FSimFormula
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	FString Text;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim")
	TArray<FSimComparison> Comparisons;

	/** Fills OutValues with what the operand holds now. Returns false if there is nothing to compare, such as a missing belief. */
	using FLookup = TFunctionRef<bool(const FSimComparison &Comparison, TArray<FString> &OutValues)>;

	static bool Parse(const FString &Text, FSimFormula &OutFormula, FString &OutError);

	bool IsSet() const { return Comparisons.Num() > 0; }
	/** An unset formula is false. A comparison with nothing to compare is false, for != too. */
	bool Evaluate(FLookup Lookup) const;
};
