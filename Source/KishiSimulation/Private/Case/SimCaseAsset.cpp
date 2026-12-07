#include "Case/SimCaseAsset.h"

#include "Case/SimCaseLoader.h"
#include "KishiSimulation.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"

void USimCaseAsset::Reimport()
{
	FSimCase Loaded;
	TArray<FString> Errors;
	if (SourceFolder.IsEmpty())
	{
		Errors.Add(TEXT("Source Folder is not set"));
	}
	else
	{
		FSimCaseLoader::LoadFolder(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), SourceFolder), Loaded, Errors);
	}

	FString Message = FString::Printf(TEXT("Imported %s"), *SourceFolder);
	if (Errors.Num() > 0)
	{
		for (const FString &Error : Errors)
		{
			UE_LOG(LogKishiSimulation, Error, TEXT("%s: %s"), *GetName(), *Error);
		}
		Message = FString::Printf(TEXT("Not imported, %d errors:\n\n%s"), Errors.Num(), *FString::Join(Errors, TEXT("\n")));
	}
	else
	{
		Modify();
		Data = MoveTemp(Loaded);
		MarkPackageDirty();
	}
	// Does nothing but log when unattended.
	FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Message));
}
