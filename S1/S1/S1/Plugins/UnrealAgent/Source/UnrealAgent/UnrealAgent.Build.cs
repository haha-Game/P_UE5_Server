using UnrealBuildTool;

public class UnrealAgent : ModuleRules
{
	public UnrealAgent(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new[] {
			"UnrealEd", "EditorSubsystem", "Json", "HTTPServer", "PythonScriptPlugin"
		});
	}
}
