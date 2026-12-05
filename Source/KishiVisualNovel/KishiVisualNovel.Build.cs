// Copyright 1998-2019 Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class KishiVisualNovel : ModuleRules
{
  public KishiVisualNovel(ReadOnlyTargetRules Target) : base(Target)
  {
    PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

    bUseRTTI = true; // Enable Runtime Type Information if needed.
    bEnableExceptions = true; // Enable exceptions.

    PublicIncludePaths.AddRange(
      new string[] {
				// ... add public include paths required here ...
			}
      );


    PrivateIncludePaths.AddRange(
      new string[] {
				//"KishiVisualNovel/kishi",
				//"KishiVisualNovel/kishi/UE4",
				// ... add other private include paths required here ...
			}
      );


    PublicDependencyModuleNames.AddRange(
      new string[]
      {
        "Core",
        "Kishi",
        "UMG",
        "Slate",
        "SlateCore",
        "InputCore",
        "Paper2D",
        "MediaAssets",
        "LevelSequence",
        "MovieScene",
        "MovieSceneTracks",
        "DeveloperSettings",
				// ... add other public dependencies that you statically link with here ...
			}
      );
    if (Target.bBuildEditor)
    {
      PrivateDependencyModuleNames.Add("FunctionalTesting");
    }


    PrivateDependencyModuleNames.AddRange(
      new string[]
      {
        "CoreUObject",
        "Engine",
        "Kishi",
        "AIModule",
        "NavigationSystem",
				//"Slate",
				//"SlateCore",
				// ... add private dependencies that you statically link with here ...	
			}
      );


    DynamicallyLoadedModuleNames.AddRange(
      new string[]
      {
				// ... add any modules that your module loads dynamically here ...
			}
      );
  }
}
