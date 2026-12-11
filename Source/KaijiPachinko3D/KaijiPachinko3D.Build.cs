using UnrealBuildTool;

public class KaijiPachinko3D : ModuleRules
{
    public KaijiPachinko3D(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/KaijiPachinkoPCH.h";
        MinFilesUsingPrecompiledHeaderOverride = 1;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore" });
        PrivateDependencyModuleNames.AddRange(new[] {
            "ApplicationCore", "Slate", "SlateCore", "UMG", "Projects",
            "ImageWrapper", "ImageCore", "RenderCore", "RHI", "ProceduralMeshComponent",
            "GeometryCore", "PhysicsCore", "Json"
        });
        if (Target.Platform == UnrealTargetPlatform.Win64)
        {
            PublicSystemLibraries.Add("Comdlg32.lib");
        }
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.Add("UnrealEd");
        }
    }
}
