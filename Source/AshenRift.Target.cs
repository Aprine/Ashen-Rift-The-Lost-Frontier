using UnrealBuildTool;
using System.Collections.Generic;
public class AshenRiftTarget : TargetRules
{
    public AshenRiftTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V2;
        ExtraModuleNames.Add("AshenRift");
    }
}
