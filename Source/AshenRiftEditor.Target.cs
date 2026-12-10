using UnrealBuildTool;
using System.Collections.Generic;
public class AshenRiftEditorTarget : TargetRules
{
    public AshenRiftEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V2;
        ExtraModuleNames.Add("AshenRift");
    }
}
