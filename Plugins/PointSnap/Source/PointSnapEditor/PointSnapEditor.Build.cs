// Copyright 2026 NekrasovLE. All Rights Reserved.

using UnrealBuildTool;

public class PointSnapEditor : ModuleRules
{
	public PointSnapEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"PointSnap"
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Slate",
				"SlateCore",
				"PropertyEditor",
				"InputCore"
			}
		);
	}
}
