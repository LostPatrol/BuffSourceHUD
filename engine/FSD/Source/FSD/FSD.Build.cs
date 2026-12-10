// Link the UE modules used to author the runtime Blueprint and its widget.
using UnrealBuildTool;

public class FSD : ModuleRules
{
    // The editor binary supplies typing and graph construction during Cook.
    public FSD(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "BlueprintGraph",
            "KismetCompiler", "AssetRegistry", "UMG", "UMGEditor", "Slate", "SlateCore"
        });
    }
}
