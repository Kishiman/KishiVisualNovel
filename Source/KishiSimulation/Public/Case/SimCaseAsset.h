#pragma once

#include "CoreMinimal.h"
#include "Case/SimCaseTypes.h"
#include "Engine/DataAsset.h"

#include "SimCaseAsset.generated.h"

/**
 * A case imported from a folder of JSON files. Create it as a Data Asset, set the folder and press Reimport.
 * It keeps the imported data, so a packaged game does not need the JSON files.
 */
UCLASS(BlueprintType)
class KISHISIMULATION_API USimCaseAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** The case folder, relative to the project, such as Data/Cases/my_case. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sim Case")
	FString SourceFolder;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sim Case")
	FSimCase Data;

	/** Read the JSON files again. If they have errors, the errors go to the log and the old data is kept. */
	UFUNCTION(CallInEditor, Category = "Sim Case")
	void Reimport();
};
