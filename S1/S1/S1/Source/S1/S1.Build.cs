// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class S1 : ModuleRules
{
	public S1(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "Sockets",
															"Networking", "EnhancedInput", "AIModule",
															"NavigationSystem", "GameplayTasks" });

		PublicDependencyModuleNames.AddRange(new string[] { "UMG", "Niagara" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ProtobufCore", "Slate", "SlateCore" });

		PrivateIncludePaths.Add(System.IO.Path.GetFullPath(
			System.IO.Path.Combine(ModuleDirectory, "../../../../../UE5_Server/Server/Common")));
		PrivateIncludePaths.AddRange(new string[] {
			"S1/",
			"S1/Network/",
			"S1/Game/",
		});

		if (Target.bBuildEditor)
			PrivateDependencyModuleNames.AddRange(new string[] { "BehaviorTreeEditor", "AIGraph", "UnrealEd" });

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
