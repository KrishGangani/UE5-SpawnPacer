// SpawnPacerCore - the reusable runtime module (spawn scheduler, cost model, pool, reset contract, settings, telemetry).
// It must not depend on any game module.

using UnrealBuildTool;

public class SpawnPacerCore : ModuleRules
{
	public SpawnPacerCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// DeveloperSettings is public: the public header SpawnPacerSettings.h derives from UDeveloperSettings (S9).
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "DeveloperSettings" });
	}
}
