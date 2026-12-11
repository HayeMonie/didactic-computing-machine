using UnrealBuildTool;

public class KaijiPachinko3DTarget : TargetRules
{
    public KaijiPachinko3DTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("KaijiPachinko3D");
    }
}
