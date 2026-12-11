#include "PachinkoMaterialCommandlet.h"

#if WITH_EDITOR
#include "PachinkoMachine.h"
#include "Engine/Texture.h"
#include "FileHelpers.h"
#include "GameFramework/PlayerStart.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionDotProduct.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionReflectionVectorWS.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
template<class Expression>
Expression* AddExpr(UMaterial* Material, int32 X, int32 Y)
{
    auto* Node = NewObject<Expression>(Material);
    Node->Material = Material;
    Node->MaterialExpressionEditorX = X;
    Node->MaterialExpressionEditorY = Y;
    Material->GetExpressionCollection().AddExpression(Node);
    return Node;
}

bool WriteMaterial(UPackage* Package,UMaterial* Material)
{
    Material->PostEditChange();
    const FString File=FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension());
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(File),true);
    FSavePackageArgs Args;
    Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(Package,Material,*File,Args);
}

bool SavePachinkoMaterial(const TCHAR* Name, float MetallicVal, float RoughnessVal, float SpecularVal,
    float EmissiveMul, bool bClearCoat = false, bool bTextured = false, bool bGlass = false, bool bLamp = false)
{
    const FString Path = FString(TEXT("/Game/PachinkoMaterials/")) + Name;
    UPackage* Package = CreatePackage(*Path);
    Package->FullyLoad();
    auto* M = FindObject<UMaterial>(Package, Name);
    if (M) return true;
    M = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);

    if (FCString::Strcmp(Name,TEXT("M_PachinkoCabinet"))==0 || bLamp) M->bUsedWithInstancedStaticMeshes=true;
    M->SetShadingModel(bGlass || bLamp ? MSM_Unlit : (bClearCoat ? MSM_ClearCoat : MSM_DefaultLit));
    M->TwoSided = true;
    auto* Data = M->GetEditorOnlyData();
    auto* Color = AddExpr<UMaterialExpressionVertexColor>(M, -520, 0);

    auto Constant = [&](float Value, int32 Y) {
        auto* C = AddExpr<UMaterialExpressionConstant>(M, -500, Y);
        C->R = Value;
        return C;
    };
    auto* Tint = AddExpr<UMaterialExpressionVectorParameter>(M, -550, -200);
    Tint->ParameterName = TEXT("Tint");
    Tint->DefaultValue = FLinearColor::White;
    auto* UseTint = AddExpr<UMaterialExpressionScalarParameter>(M, -550, -105);
    UseTint->ParameterName = TEXT("UseTint");
    auto* Base = AddExpr<UMaterialExpressionLinearInterpolate>(M, -350, -60);
    Base->A.Connect(0, Color);
    Base->B.Connect(0, Tint);
    Base->Alpha.Connect(0, UseTint);
    UMaterialExpression* FinalColor = Base;
    if (bTextured)
    {
        auto* Sample = AddExpr<UMaterialExpressionTextureSampleParameter2D>(M, -560, -380);
        Sample->ParameterName = TEXT("Albedo");
        Sample->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
        auto* UseTexture = AddExpr<UMaterialExpressionScalarParameter>(M, -520, -220);
        UseTexture->ParameterName = TEXT("UseTexture");
        auto* Lerp = AddExpr<UMaterialExpressionLinearInterpolate>(M, -145, -80);
        Lerp->A.Connect(0, Base);
        Lerp->B.Connect(0, Sample);
        Lerp->Alpha.Connect(0, UseTexture);
        FinalColor = Lerp;
    }
    Data->BaseColor.Connect(0, FinalColor);

    Data->Metallic.Connect(0, Constant(MetallicVal, 120));
    Data->Roughness.Connect(0, Constant(RoughnessVal, 200));
    Data->Specular.Connect(0, Constant(SpecularVal, 280));

    auto* Fill = AddExpr<UMaterialExpressionMultiply>(M, -200, 380);
    Fill->A.Connect(0, FinalColor);
    Fill->B.Connect(0, Constant(EmissiveMul, 380));
    Data->EmissiveColor.Connect(0, Fill);

    if (bClearCoat)
    {
        Data->ClearCoat.Connect(0, Constant(1.0f, 500));
        Data->ClearCoatRoughness.Connect(0, Constant(0.08f, 580));
    }
    if (bGlass)
    {
        M->BlendMode = BLEND_Translucent;
        auto* Fresnel = AddExpr<UMaterialExpressionFresnel>(M, -340, 590);
        Fresnel->Exponent = 3.1f;
        Fresnel->BaseReflectFraction = .025f;
        auto* Alpha = AddExpr<UMaterialExpressionMultiply>(M, -140, 590);
        Alpha->A.Connect(0,Fresnel);
        Alpha->B.Connect(0,Constant(.27f,660));
        Data->Opacity.Connect(0,Alpha);
        auto* Glaze = AddExpr<UMaterialExpressionVectorParameter>(M, -350, 740);
        Glaze->ParameterName = TEXT("Glaze");
        Glaze->DefaultValue = FLinearColor(.12f,.36f,.42f);
        Data->EmissiveColor.Connect(0, Glaze);
    }

    return WriteMaterial(Package,M);
}

bool SaveRunoutPlastic()
{
    const TCHAR* Name=TEXT("M_CrownRunoutPlastic");
    auto* Package=CreatePackage(*(FString(TEXT("/Game/PachinkoMaterials/"))+Name));
    Package->FullyLoad();
    if(FindObject<UMaterial>(Package,Name)) return true;
    auto* M=NewObject<UMaterial>(Package,Name,RF_Public|RF_Standalone);
    M->BlendMode=BLEND_Translucent;
    M->SetShadingModel(MSM_Unlit);

    auto* Reflection=AddExpr<UMaterialExpressionReflectionVectorWS>(M,-820,-360);
    auto* Light=AddExpr<UMaterialExpressionConstant3Vector>(M,-820,-205);
    Light->Constant=FLinearColor(.56f,-.82f,.12f);
    auto* FacingLight=AddExpr<UMaterialExpressionDotProduct>(M,-610,-290);
    FacingLight->A.Connect(0,Reflection);
    FacingLight->B.Connect(0,Light);
    auto* Highlight=AddExpr<UMaterialExpressionPower>(M,-420,-290);
    Highlight->Base.Connect(0,FacingLight);
    Highlight->ConstExponent=19.f;

    auto* HighlightColor=AddExpr<UMaterialExpressionConstant3Vector>(M,-415,-430);
    HighlightColor->Constant=FLinearColor(.86f,.90f,.96f);
    auto* Specular=AddExpr<UMaterialExpressionMultiply>(M,-205,-300);
    Specular->A.Connect(0,HighlightColor);
    Specular->B.Connect(0,Highlight);
    auto* Glaze=AddExpr<UMaterialExpressionVectorParameter>(M,-205,-160);
    Glaze->ParameterName=TEXT("Glaze");
    Glaze->DefaultValue=FLinearColor(.10f,.25f,.31f);
    auto* Color=AddExpr<UMaterialExpressionAdd>(M,15,-220);
    Color->A.Connect(0,Specular);
    Color->B.Connect(0,Glaze);

    auto* Angle=AddExpr<UMaterialExpressionFresnel>(M,-620,20);
    Angle->Exponent=3.6f;
    Angle->BaseReflectFraction=.025f;
    auto* Rim=AddExpr<UMaterialExpressionMultiply>(M,-425,20);
    Rim->A.Connect(0,Angle);
    Rim->ConstB=.23f;
    auto* Surface=AddExpr<UMaterialExpressionScalarParameter>(M,-425,155);
    Surface->ParameterName=TEXT("SurfaceOpacity");
    Surface->DefaultValue=.023f;
    auto* Body=AddExpr<UMaterialExpressionAdd>(M,-205,45);
    Body->A.Connect(0,Rim);
    Body->B.Connect(0,Surface);
    auto* HighlightOpacity=AddExpr<UMaterialExpressionMultiply>(M,-205,210);
    HighlightOpacity->A.Connect(0,Highlight);
    HighlightOpacity->ConstB=.21f;
    auto* Opacity=AddExpr<UMaterialExpressionAdd>(M,15,60);
    Opacity->A.Connect(0,Body);
    Opacity->B.Connect(0,HighlightOpacity);

    auto* Data=M->GetEditorOnlyData();
    Data->EmissiveColor.Connect(0,Color);
    Data->Opacity.Connect(0,Opacity);
    return WriteMaterial(Package,M);
}

bool SaveFeedbackMaterial()
{
    const TCHAR* Name=TEXT("M_BogFeedback");
    const FString Path=FString(TEXT("/Game/PachinkoMaterials/"))+Name;
    auto* Package=CreatePackage(*Path);
    Package->FullyLoad();
    if(FindObject<UMaterial>(Package,Name))return true;
    auto* M=NewObject<UMaterial>(Package,Name,RF_Public|RF_Standalone);
    M->SetShadingModel(MSM_Unlit);
    M->BlendMode=BLEND_Additive;
    M->TwoSided=true;
    auto* V=AddExpr<UMaterialExpressionVertexColor>(M,-380,0);
    auto* Gain=AddExpr<UMaterialExpressionConstant>(M,-380,95);
    Gain->R=3.2f;
    auto* G=AddExpr<UMaterialExpressionMultiply>(M,-140,0);G->A.Connect(0,V);G->B.Connect(0,Gain);
    M->GetEditorOnlyData()->EmissiveColor.Connect(0,G);
    M->GetEditorOnlyData()->Opacity.Connect(4,V);
    return WriteMaterial(Package,M);
}

bool SaveBogMap()
{
    const FString MapPath = TEXT("/Game/Maps/Bog");
    if (FPackageName::DoesPackageExist(MapPath)) return true;
    UWorld* World = UEditorLoadingAndSavingUtils::NewBlankMap(false);
    if (!World) return false;
    World->SpawnActor<APachinkoMachine>()->SetActorLabel(TEXT("The Bog - 3D Pachinko Machine"));
    World->SpawnActor<APlayerStart>(FVector(890, 0, 300), FRotator(0, 180, 0));
    if (World->EditorViews.Num() < 4) World->EditorViews.SetNum(4);
    const FVector Start(812,236,429);
    World->EditorViews[0] = FLevelViewportInfo(Start,(FVector(21,0,290)-Start).Rotation(),0);
    return UEditorLoadingAndSavingUtils::SaveMap(World, MapPath);
}
}
#endif

UPachinkoMaterialCommandlet::UPachinkoMaterialCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UPachinkoMaterialCommandlet::Main(const FString&)
{
#if WITH_EDITOR
    const bool bOk1 = SavePachinkoMaterial(TEXT("M_PachinkoCabinet"), .52f, .39f, .58f, .22f);
    const bool bOk2 = SavePachinkoMaterial(TEXT("M_PachinkoMarble"), .46f, .16f, .77f, .42f, true);
    const bool bOk3 = SavePachinkoMaterial(TEXT("M_PachinkoTripo"), .43f, .44f, .69f, .46f, false, true);
    const bool bOk4 = SavePachinkoMaterial(TEXT("M_PachinkoLamps"), 0, 0, 0, 1.35f, false, false, false, true);
    const bool bOk5 = SavePachinkoMaterial(TEXT("M_PachinkoGlass"), 0, 0, 0, 0, false, false, true);
    return (bOk1 && bOk2 && bOk3 && bOk4 && bOk5 && SavePachinkoMaterial(TEXT("M_BogWorkshopBall"),.25f,.24f,.66f,.26f,true,true) && SaveRunoutPlastic() && SaveFeedbackMaterial() && SaveBogMap()) ? 0 : 1;
#else
    return 1;
#endif
}
