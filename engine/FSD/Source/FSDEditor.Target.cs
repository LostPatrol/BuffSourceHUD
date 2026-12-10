// Compile the editor authoring target under the game's script module name.
using UnrealBuildTool;

public class FSDEditorTarget : TargetRules
{
    // Use UE 4.27's standard editor target.
    public FSDEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V2;
        ExtraModuleNames.Add("FSD");
    }
}
