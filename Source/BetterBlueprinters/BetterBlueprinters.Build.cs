using UnrealBuildTool;

public class BetterBlueprinters : ModuleRules
{
	public BetterBlueprinters(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"NetCore",
			"FactoryGame",
			"SML",
			"DummyHeaders"
		});
	}
}
