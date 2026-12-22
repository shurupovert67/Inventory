using UnrealBuildTool;

public class Inventory : ModuleRules
{
	public Inventory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"UnrealEd",
				"Kismet",
				"KismetCompiler",
				"BlueprintGraph",
				"UMG",
				"UMGEditor",
				"Slate",
				"SlateCore",
				"AssetTools",
				"AssetRegistry",
				"ApplicationCore",
				"Json",
				"JsonUtilities",
				"EditorScriptingUtilities",
				"BlueprintEditorLibrary"
			});
		}
	}
}
