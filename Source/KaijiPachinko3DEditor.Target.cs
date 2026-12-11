using UnrealBuildTool;

public class KaijiPachinko3DEditorTarget : TargetRules
{
    public KaijiPachinko3DEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("KaijiPachinko3D");
    }
}
