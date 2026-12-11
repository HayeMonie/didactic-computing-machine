#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BogCourseEditorData.h"
#include "BogCourseEditorScene.generated.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class APachinkoMachine;
class USceneCaptureComponent2D;
class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UTextureRenderTarget2D;

UCLASS()
class ABogCourseEditorScene final : public AActor
{
    GENERATED_BODY()
public:
    ABogCourseEditorScene();
    bool Build(APachinkoMachine& Machine);
    UTextureRenderTarget2D* Texture() const;
    void Draw(TConstArrayView<FBogCustomCourse> Machines, const BogCourse::FCanvasView& View, const BogCourse::FOrbitView& Orbit,
        int32 ActiveMachine, int32 ActivePart, const BogCourse::FTrial* Trial);

private:
    UStaticMeshComponent* AddMesh(UStaticMesh* Mesh, UMaterialInstanceDynamic* Material);
    bool DrawItemModel(int32 Index, const FBogCoursePart& Part, EBogItem Item, double ViewScale, double DepthScale, const FTransform& Pose);
    void RefreshGrid(const BogCourse::FCanvasView& View);
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Capture;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Cylinder;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Background;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Grid;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> CabinetMaterials;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Marbles;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BallColors;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> EffectBall;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BubbleBall;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> PartMeshes;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BaseColors;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> DetailColors;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Accent;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Hardware;
    UPROPERTY() TMap<int32, TObjectPtr<UProceduralMeshComponent>> ItemVisuals;
    TMap<int32, EBogItem> ItemVisualKinds;
    TWeakObjectPtr<APachinkoMachine> Models;
    TOptional<BogCourse::FCanvasView> GridView;
};
