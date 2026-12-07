#include "Formula/SimFormula.h"

namespace
{
	struct FScanner
	{
		const FString &Text;
		int32 Pos = 0;

		explicit FScanner(const FString &InText) : Text(InText) {}

		void SkipSpaces()
		{
			while (Pos < Text.Len() && FChar::IsWhitespace(Text[Pos]))
			{
				++Pos;
			}
		}
		bool AtEnd()
		{
			SkipSpaces();
			return Pos >= Text.Len();
		}
		/** Takes Token if it comes next, ignoring spaces before it. */
		bool Take(const TCHAR *Token)
		{
			SkipSpaces();
			const int32 Len = FCString::Strlen(Token);
			if (!Text.Mid(Pos, Len).Equals(Token, ESearchCase::CaseSensitive))
			{
				return false;
			}
			Pos += Len;
			return true;
		}
		bool Quoted(FString &Out)
		{
			if (!Take(TEXT("'")))
			{
				return false;
			}
			const int32 End = Text.Find(TEXT("'"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Pos);
			if (End == INDEX_NONE)
			{
				return false;
			}
			Out = Text.Mid(Pos, End - Pos);
			Pos = End + 1;
			return true;
		}
		bool Identifier(FString &Out)
		{
			const int32 Start = Pos;
			while (Pos < Text.Len() && (FChar::IsAlnum(Text[Pos]) || Text[Pos] == TEXT('_')))
			{
				++Pos;
			}
			Out = Text.Mid(Start, Pos - Start);
			return Pos > Start;
		}
	};

	bool ParseOperand(FScanner &Scanner, FSimComparison &Out)
	{
		FString Entity, Attribute;
		if (Scanner.Take(TEXT("environment[")))
		{
			Out.Operand = ESimOperand::Environment;
			if (!Scanner.Quoted(Attribute) || Attribute.IsEmpty() || !Scanner.Take(TEXT("]")))
			{
				return false;
			}
			Out.Attribute = FName(*Attribute);
			return true;
		}
		if (Scanner.Take(TEXT("possessedBy?.")))
		{
			if (!Scanner.Identifier(Attribute))
			{
				return false;
			}
			Out.Operand = Attribute == TEXT("id") ? ESimOperand::HolderId : ESimOperand::HolderTag;
			return Attribute == TEXT("id") || Attribute == TEXT("tag");
		}
		if (Scanner.Take(TEXT("object.")))
		{
			Out.Operand = ESimOperand::ObjectBelief;
		}
		else if (Scanner.Take(TEXT("subject.")))
		{
			Out.Operand = ESimOperand::SubjectBelief;
		}
		else
		{
			return false;
		}
		if (!Scanner.Identifier(Entity) || !Scanner.Take(TEXT(".")) || !Scanner.Identifier(Attribute))
		{
			return false;
		}
		Out.Entity = FName(*Entity);
		Out.Attribute = FName(*Attribute);
		return true;
	}
}

bool FSimFormula::Parse(const FString &Text, FSimFormula &OutFormula, FString &OutError)
{
	OutFormula = FSimFormula();
	FScanner Scanner(Text);
	TArray<FSimComparison> Comparisons;
	bool bStartsAlternative = true;

	const auto Fail = [&](const TCHAR *Expected) {
		OutError = FString::Printf(TEXT("expected %s at character %d of \"%s\""), Expected, Scanner.Pos + 1, *Text);
		return false;
	};

	while (true)
	{
		FSimComparison Comparison;
		Comparison.bStartsAlternative = bStartsAlternative;
		if (!ParseOperand(Scanner, Comparison))
		{
			return Fail(TEXT("environment['key'], object.<id>.<attribute>, subject.<id>.<attribute>, possessedBy?.id or possessedBy?.tag"));
		}
		if (Scanner.Take(TEXT("!=")))
		{
			Comparison.bNotEqual = true;
		}
		else if (!Scanner.Take(TEXT("==")))
		{
			return Fail(TEXT("== or !="));
		}
		if (!Scanner.Quoted(Comparison.Value))
		{
			return Fail(TEXT("a value in single quotes"));
		}
		Comparisons.Add(Comparison);

		if (Scanner.AtEnd())
		{
			break;
		}
		bStartsAlternative = Scanner.Take(TEXT("||"));
		if (!bStartsAlternative && !Scanner.Take(TEXT("&&")))
		{
			return Fail(TEXT("&& or ||"));
		}
	}

	OutFormula.Text = Text;
	OutFormula.Comparisons = MoveTemp(Comparisons);
	return true;
}

bool FSimFormula::Evaluate(FLookup Lookup) const
{
	bool bAlternative = false;
	for (const FSimComparison &Comparison : Comparisons)
	{
		if (Comparison.bStartsAlternative)
		{
			if (bAlternative)
			{
				return true;
			}
			bAlternative = true;
		}
		if (!bAlternative)
		{
			continue;
		}
		TArray<FString> Values;
		const bool bKnown = Lookup(Comparison, Values);
		// Ignores case, because names lose theirs in packaged builds.
		const bool bFound = Values.Contains(Comparison.Value);
		bAlternative = bKnown && bFound != Comparison.bNotEqual;
	}
	return bAlternative;
}
