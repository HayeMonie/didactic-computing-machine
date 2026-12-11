#include "BogCourseEditorScene.h"
#include "BogCabinetFinish.h"
#include "PachinkoMachine.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
FVector BoardPoint(double Depth, FVector2D Point)
{
    return {Depth, Point.X, Point.Y};
}

FTransform Box(double Depth, FVector2D P, double Thickness, double Width, double Height, double Angle = 0.)
{
    return {FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Angle)), BoardPoint(Depth, P), FVector(Thickness, Width, Height) / 100.};
}
}

ABogCourseEditorScene::ABogCourseEditorScene()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CourseStudio")));
    Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("BoardCapture"));
    Capture->SetupAttachment(GetRootComponent());
    Capture->SetRelativeLocation({-1050., 0., 0.});
    Capture->ProjectionType = ECameraProjectionMode::Orthographic;
    Capture->OrthoWidth = 800.;
    Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Capture->CaptureSource = SCS_FinalColorLDR;
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->ShowFlags.SetAtmosphere(false);
    Capture->ShowFlags.SetFog(false);
    Capture->ShowFlags.SetMotionBlur(false);
    Capture->ShowFlags.SetEyeAdaptation(false);
    Capture->ShowFlags.SetBloom(false);
    Capture->ShowFlags.SetSpecular(false);
}

UTextureRenderTarget2D* ABogCourseEditorScene::Texture() const
{
    return Capture->TextureTarget;
}

UStaticMeshComponent* ABogCourseEditorScene::AddMesh(UStaticMesh* Mesh, UMaterialInstanceDynamic* Material)
{
    auto* Component = NewObject<UStaticMeshComponent>(this);
    Component->SetupAttachment(GetRootComponent());
    Component->SetStaticMesh(Mesh);
    Component->SetMaterial(0, Material);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCastShadow(false);
    Component->RegisterComponent();
    Capture->ShowOnlyComponent(Component);
    return Component;
}

bool ABogCourseEditorScene::Build(APachinkoMachine& Machine)
{
    Models = &Machine;
    Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Lit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PachinkoMaterials/M_PachinkoCabinet.M_PachinkoCabinet"));
    auto* Lamp = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PachinkoMaterials/M_PachinkoLamps.M_PachinkoLamps"));
    if (!Cube || !Cylinder || !Sphere || !Lit || !Lamp) return false;

    const auto Tint = [this](UMaterialInterface* Material, FLinearColor Color)
    {
        auto* Instance = UMaterialInstanceDynamic::Create(Material, this);
        Instance->SetScalarParameterValue(TEXT("UseTint"), 1.f);
        Instance->SetVectorParameterValue(TEXT("Tint"), Color);
        return Instance;
    };
    for (int32 I = 0; I < int32(EBogCoursePart::Count); ++I)
    {
        const auto Color = BogCourse::Info(EBogCoursePart(I)).Color;
        BaseColors.Add(Tint(Lit, Color * .55f));
        DetailColors.Add(Tint(Lamp, Color * .68f));
    }
    Accent = Tint(Lamp, FLinearColor(.72f, .94f, .86f));
    Hardware = Tint(Lit, FLinearColor(.057f, .089f, .090f));

    using namespace BogCabinetFinish;
    for (const auto Color : {Ebony, Plum, LacquerRed, Satin, LampGold, Opal})
        CabinetMaterials.Add(Tint(Lit, Color));
    CabinetMaterials.Add(Tint(Lamp, FLinearColor(.009f,.022f,.024f)));

    Background = AddMesh(Cube, Tint(Lamp, FLinearColor(.004f,.009f,.014f)));
    Background->SetRelativeTransform(Box(102., FVector2D::ZeroVector, 4., 820., 820.));
    Grid = NewObject<UInstancedStaticMeshComponent>(this);
    Grid->SetupAttachment(GetRootComponent());
    Grid->SetStaticMesh(Cube);
    Grid->SetMaterial(0, Tint(Lamp, FLinearColor(.021f,.039f,.046f)));
    Grid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Grid->SetCastShadow(false);
    Grid->RegisterComponent();
    Capture->ShowOnlyComponent(Grid);

    for (const FVector Point : {FVector(-440.,-210.,300.), FVector(-410.,230.,-250.)})
    {
        auto* Light = NewObject<UPointLightComponent>(this);
        Light->SetupAttachment(GetRootComponent());
        Light->SetRelativeLocation(Point);
        Light->SetIntensity(42000.f);
        Light->SetAttenuationRadius(1120.f);
        Light->SetCastShadows(false);
        Light->RegisterComponent();
    }

    for (const auto Color : {FLinearColor(1.f,.74f,.43f), FLinearColor(.33f,.83f,1.f), FLinearColor(1.f,.42f,.57f)})
    {
        BallColors.Add(Tint(Lit, Color));
        Marbles.Add(AddMesh(Sphere, BallColors.Last()));
    }
    EffectBall = Tint(Lit, FLinearColor(.91f,.29f,.59f));
    BubbleBall = Tint(Lit, FLinearColor(.32f,1.f,.78f));
    auto* Target = NewObject<UTextureRenderTarget2D>(this);
    Target->ClearColor = FLinearColor(.009f, .019f, .021f);
    Target->InitCustomFormat(800, 800, PF_B8G8R8A8, false);
    Target->UpdateResourceImmediate(true);
    Capture->TextureTarget = Target;
    return true;
}

bool ABogCourseEditorScene::DrawItemModel(int32 Index, const FBogCoursePart& Part, EBogItem Item, double ViewScale, double DepthScale, const FTransform& Pose)
{
    if (!Models.IsValid()) return false;
    const bool bWind = Item == EBogItem::Wind;
    const auto Axis = BogCourse::Direction(Part);
    const FQuat Rotation = bWind
        ? FRotationMatrix::MakeFromXZ(BoardPoint(0., Axis), -FVector::ForwardVector).ToQuat()
        : FRotationMatrix::MakeFromXY(-FVector::ForwardVector, BoardPoint(0., Axis)).ToQuat();
    auto& ExpectedKind = ItemVisualKinds.FindOrAdd(Index, EBogItem::Count);
    auto& Visual = ItemVisuals.FindOrAdd(Index);
    if (ExpectedKind != Item)
    {
        if (Visual)
        {
            Capture->RemoveShowOnlyComponent(Visual);
            Visual->DestroyComponent();
        }
        const FName Asset(bWind ? TEXT("WindHousing") : BogItem(Item).Model);
        Visual = Models->AttachTripoItemModel(*this, *GetRootComponent(), Asset, 1., Rotation, bWind ? FName(TEXT("Wind")) : NAME_None);
        if (Visual) Capture->ShowOnlyComponent(Visual);
        ExpectedKind = Item;
    }
    if (!Visual) return false;
    const double Radius = bWind ? 22. * ViewScale : Part.Size * .48;
    const FVector Scale = Item == EBogItem::Bar ? FVector(10. * ViewScale, Part.Size * .48, 10. * ViewScale) : FVector(Radius);
    Visual->SetRelativeTransform(FTransform(Pose.GetRotation() * Rotation, Pose.TransformPosition(BoardPoint(-12. * DepthScale, Part.Position)), Scale));
    Visual->SetVisibility(true);
    return true;
}

void ABogCourseEditorScene::RefreshGrid(const BogCourse::FCanvasView& View)
{
    if (GridView.IsSet() && GridView->Center == View.Center && GridView->HalfSpan == View.HalfSpan) return;
    GridView = View;
    const double WorldStep = View.GridStep();
    const double Scale = 400. / View.HalfSpan;
    const double Pitch = Scale * WorldStep;
    const FVector2D Offset(FMath::Fmod(View.Center.X, WorldStep) * Scale, FMath::Fmod(View.Center.Y, WorldStep) * Scale);
    TArray<FTransform> Lines;
    const int32 Limit = FMath::CeilToInt(400. / Pitch) + 1;
    for (int32 I = -Limit; I <= Limit; ++I)
    {
        Lines.Add(Box(63., {I * Pitch - Offset.X, 0.}, 1., 1.5, 810.));
        Lines.Add(Box(62., {0., I * Pitch - Offset.Y}, 1., 810., 1.5));
    }
    Grid->ClearInstances();
    Grid->AddInstances(Lines, false, false, false);
}

void ABogCourseEditorScene::Draw(TConstArrayView<FBogCustomCourse> Machines, const BogCourse::FCanvasView& View, const BogCourse::FOrbitView& Orbit,
    int32 ActiveMachine, int32 ActivePart, const BogCourse::FTrial* Trial)
{
    using Kind = EBogCoursePart;
    using Shape = EBogCourseShape;
    RefreshGrid(View);
    const double Scale = 400. / View.HalfSpan;
    const FBox2D ViewBounds(View.ToWorld({-1., -1.}), View.ToWorld({1., 1.}));
    const auto Camera = Orbit.Rotation();
    const bool bShowBackboard = Camera.Vector().X > .25;
    bool bScaleGridDepth = Orbit.bEnabled;
    TArray<bool, TInlineAllocator<BogCourse::MaxMachines>> Visible;
    double FurthestDepth = 0., BackDepth = 0.;
    const auto CameraRight = Camera.RotateVector(FVector::RightVector).GetAbs();
    const auto CameraUp = Camera.RotateVector(FVector::UpVector).GetAbs();
    for (const auto& Course : Machines)
    {
        const auto Bounds = Course.CanvasBounds().ExpandBy(BogCourse::CabinetRim * 2.);
        if (!Orbit.bEnabled && !ViewBounds.Intersect(Bounds))
        {
            Visible.Add(false);
            continue;
        }
        double Extent = 85., Rear = 0.;
        bool bSpatial = false;
        for (const auto& Part : Course.Parts)
        {
            if (!Part.IsSpatial()) continue;
            bSpatial = true;
            const double Reach = Part.RotateX != 0. || Part.RotateZ != 0. ? Part.Size + 24. : 28.;
            Extent = FMath::Max(Extent, FMath::Abs(Part.Depth) + Reach);
            Rear = FMath::Max(Rear, -Part.Depth + Reach);
        }
        const FVector WorldExtent(FMath::Max(Extent, Rear + 90.), Bounds.GetExtent().X, Bounds.GetExtent().Y);
        const auto Center = Orbit.Project(BoardPoint(0., Course.CanvasPosition), View).GetAbs();
        const bool bVisible = !Orbit.bEnabled ||
            (Center.X <= 1. + FVector::DotProduct(WorldExtent, CameraRight) / View.HalfSpan &&
             Center.Y <= 1. + FVector::DotProduct(WorldExtent, CameraUp) / View.HalfSpan);
        Visible.Add(bVisible);
        if (!bVisible) continue;
        bScaleGridDepth |= bSpatial;
        FurthestDepth = FMath::Max(FurthestDepth, Extent + (Orbit.bEnabled ? FMath::Abs(Orbit.Depth) : 0.));
        BackDepth = FMath::Max(BackDepth, Rear);
    }
    Capture->SetRelativeRotation(Camera);
    Capture->SetRelativeLocation(FVector(Orbit.bEnabled ? -Orbit.Depth * Scale : 0., 0., 0.) -
        Camera.Vector() * FMath::Max(1050., (FurthestDepth + 90.) * Scale + 800.));
    Background->SetVisibility(bShowBackboard);
    Background->SetRelativeLocation(FVector(BackDepth * Scale + (bScaleGridDepth ? 102. * FMath::Max(1., Scale) : 102.), 0., 0.));
    Grid->SetVisibility(bShowBackboard);
    Grid->SetRelativeLocation(FVector(BackDepth * Scale, 0., 0.));
    Grid->SetRelativeScale3D(FVector(Orbit.bEnabled ? Scale : bScaleGridDepth ? FMath::Min(Scale, 1.) : 1., 1., 1.));
    TSet<int32> VisibleModels;

    int32 Next = 0;
    const auto Mesh = [&](UStaticMesh* ShapeMesh, UMaterialInstanceDynamic* Material, const FTransform& Transform)
    {
        if (!PartMeshes.IsValidIndex(Next)) PartMeshes.Add(AddMesh(ShapeMesh, Material));
        auto* Component = PartMeshes[Next++].Get();
        if (Component->GetStaticMesh() != ShapeMesh) Component->SetStaticMesh(ShapeMesh);
        if (Component->GetMaterial(0) != Material) Component->SetMaterial(0, Material);
        Component->SetRelativeTransform(Transform);
        Component->SetVisibility(true);
    };

    for (int32 MachineIndex = 0; MachineIndex < Machines.Num(); ++MachineIndex)
    {
        if (!Visible[MachineIndex]) continue;
        const auto& Course = Machines[MachineIndex];
        const bool bSpatial = Course.IsSpatial();
        const double DepthScale = Orbit.bEnabled || bSpatial ? Scale : 1.;
        const FVector2D MachineOffset = (Course.CanvasPosition - View.Center) * Scale;
        const auto ToView = [&](FVector2D Point){ return MachineOffset + Point * Scale; };
        const double DepthBias = -.14 * MachineIndex;
        FTransform PartPose = FTransform::Identity;
        const auto Plate = [&](UMaterialInstanceDynamic* Material, double Depth, FVector2D Center, double Thickness, double Width, double Height, double Angle)
        {
            const auto Flat = Box(Depth * DepthScale + DepthBias, ToView(Center), Thickness * DepthScale, Width * Scale, Height * Scale, Angle);
            Mesh(Cube, Material, Flat * PartPose);
        };
        const auto Round = [&](UMaterialInstanceDynamic* Material, double Depth, FVector2D Center, double Thickness, double Diameter)
        {
            const double D = Diameter * Scale;
            const FTransform Flat(FQuat(FVector::RightVector, UE_HALF_PI), BoardPoint(Depth * DepthScale + DepthBias, ToView(Center)),
                FVector(D, D, Thickness * DepthScale) / 100.);
            Mesh(Cylinder, Material, Flat * PartPose);
        };
        constexpr double Rim = BogCourse::CabinetRim;
        const auto Half = Course.Dimensions * .5;
        // Reuse the main cabinet's lacquer, dark fascia and brass rails around the custom cassette.
        if (bShowBackboard)
        {
            const double Recess = BackDepth * Scale / DepthScale;
            Plate(CabinetMaterials[0], Recess + 78., {}, 21., Course.Dimensions.X + 2. * Rim, Course.Dimensions.Y + 2. * Rim, 0.);
            Plate(CabinetMaterials[6], Recess + 70., {}, 5., Course.Dimensions.X, Course.Dimensions.Y, 0.);
        }
        for (double Side : {-1., 1.})
        {
            Plate(CabinetMaterials[1], 37., {Side * (Half.X + Rim * .52), 0.}, 36., Rim, Course.Dimensions.Y + 2. * Rim, 0.);
            Plate(CabinetMaterials[2], 16., {Side * (Half.X + Rim * .58), 0.}, 13., Rim * .66, Course.Dimensions.Y + Rim, 0.);
            Plate(CabinetMaterials[3], 13., {Side * (Half.X + 2.), 0.}, 7., 4., Course.Dimensions.Y, 0.);
            Plate(CabinetMaterials[2], 19., {0., Side * (Half.Y + Rim * .54)}, 23., Course.Dimensions.X + 2. * Rim, Rim * .78, 0.);
            Plate(CabinetMaterials[4], 10., {0., Side * (Half.Y + 3.)}, 8., Course.Dimensions.X, 4., 0.);
        }
        Plate(CabinetMaterials[0], 9., {0., -Half.Y - Rim * .68}, 8., Course.Dimensions.X * .68, Rim * .29, 0.);
        if (MachineIndex != ActiveMachine && FMath::Max(Half.X, Half.Y) * Scale < 22.) continue;

        const auto* Run = MachineIndex == ActiveMachine ? Trial : nullptr;
        const double Time = Run ? Run->Elapsed : 0.;
        for (int32 I = 0; I < Course.Parts.Num(); ++I)
        {
            const auto& Setup = Course.Parts[I];
            const auto Part = BogCourse::MovingPart(Setup, Time, Run && Run->IsSwitched(I));
            const bool bSelected = MachineIndex == ActiveMachine && I == ActivePart;
            const bool bConsumed = Run && Run->IsConsumed(I);
            const auto ShapeKind = BogCourse::Info(Part.Kind).Shape;
            auto* Base = BaseColors[int32(Part.Kind)].Get();
            auto* Detail = DetailColors[int32(Part.Kind)].Get();
            const FVector2D P = Part.Position;
            const FVector Pivot = BoardPoint(DepthBias, ToView(Setup.Position));
            const auto Tilt = Part.SceneTilt();
            PartPose = FTransform(Tilt, Pivot - Tilt.RotateVector(Pivot) + FVector(-Part.Depth * Scale, 0., 0.));
            const FVector2D Along = BogCourse::Direction(Part);
            const FVector2D Up(-Along.Y, Along.X);
            const auto Line = [&](UMaterialInstanceDynamic* Material, double Depth, FVector2D A, FVector2D B, double Width)
            {
                const auto Offset = B - A;
                Plate(Material, Depth, (A + B) * .5, bSpatial && Material == Base ? 14. : 7., Offset.Size(), Width,
                    FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X)));
            };

            switch (Part.Kind)
            {
            case EBogCoursePart::Start:
                Round(Detail, 7., P, 10., 38.);
                Round(Hardware, 0., P, 8., 26.);
                break;
            case EBogCoursePart::Finish:
            {
                const double Left = FMath::Max(P.X - Part.Size * .5, -Half.X);
                const double Right = FMath::Min(P.X + Part.Size * .5, Half.X);
                const double Width = Right - Left;
                const FVector2D Goal((Left + Right) * .5, P.Y);
                Plate(Hardware, bSpatial ? 0. : 8., Goal, bSpatial ? 2. * BogCourse::FinishHalfDepth : 15., Width, 16., 0.);
                for (int32 Tile = 0; Tile < 10; ++Tile)
                {
                    const double Pitch = Width / 10.;
                    const auto TilePosition = Goal + FVector2D((Tile - 4.5) * Pitch, Tile % 2 == 0 ? 3. : -3.);
                    Plate(Detail, bSpatial ? -BogCourse::FinishHalfDepth - 1. : -1., TilePosition, 4., Pitch, 6., 0.);
                    if (bSpatial && Orbit.bEnabled) Plate(Detail, BogCourse::FinishHalfDepth + 1., TilePosition, 4., Pitch, 6., 0.);
                }
                break;
            }
            case EBogCoursePart::Disk:
            {
                Round(Base, 0., P, 26., Part.Size);
                Round(Detail, -14., P, 4., Part.Size * .94);
                Round(Hardware, -17., P, 5., Part.Size * .80);
                const double Rotation = Part.Angle + FMath::Fmod(Time * Part.Power, 360.);
                for (int32 Spoke = 0; Spoke < 4; ++Spoke)
                {
                    const double Offset = 90. * Spoke + Rotation - Part.Angle;
                    Plate(Detail, -22., P + BogCourse::Direction(Part, Offset) * (Part.Size * .255), 5., Part.Size * .26, 6., Rotation + 90. * Spoke);
                }
                Round(Base, -24., P, 11., Part.Size * .25);
                break;
            }
            case EBogCoursePart::Belt:
            case EBogCoursePart::Jump:
            case EBogCoursePart::Rail:
            {
                Plate(Base, 0., P, 28., Part.Size, 14., Part.Angle);
                for (double Sign : {-1., 1.}) Round(Base, 0., P + Along * (Sign * Part.Size * .5), 28., 14.);
                Plate(Detail, -16., P - Up * 4., 5., Part.Size, 3., Part.Angle);
                if (Part.Kind == EBogCoursePart::Belt || Part.Kind == EBogCoursePart::Jump)
                {
                    const double Sign = Part.Kind == EBogCoursePart::Jump || Part.Power >= 0. ? 1. : -1.;
                    const double Offset = Part.Kind == EBogCoursePart::Jump ? 90. : Sign < 0. ? 180. : 0.;
                    for (int32 Arrow = -1; Arrow <= 1; ++Arrow)
                    {
                        const FVector2D Center = P + Along * (Arrow * Part.Size * .30);
                        const FVector2D Motion = BogCourse::Direction(Part, Offset);
                        for (double Wing : {-1., 1.})
                            Plate(Detail, -18., Center - Motion * 2. + FVector2D(-Motion.Y, Motion.X) * (Wing * 2.6),
                                4., 7., 2.7, Part.Angle + Offset - 42. * Wing);
                    }
                }
                break;
            }
            default:
            {
                const auto Item = BogCourse::ItemType(Part.Kind);
                const int32 Key = MachineIndex * BogCourse::MaxParts + I;
                auto Apparent = Part;
                Apparent.Position = ToView(P);
                Apparent.Size *= Scale;
                const bool bHasModel = Item.IsSet() && !bConsumed && DrawItemModel(Key, Apparent, Item.GetValue(), Scale, DepthScale, PartPose);
                if (bHasModel) VisibleModels.Add(Key);
                if (Part.Kind == Kind::ItemWind)
                {
                    const FVector2D Width = Up * BogWindHalfWidth;
                    const FVector2D End = P + Along * Part.Size;
                    Line(Detail, 26., P - Width, End - Width, 2.);
                    Line(Detail, 26., P + Width, End + Width, 2.);
                    for (const double Side : {-1., 1.})
                        Line(Detail, 25., End - Along * 17. + Up * (Side * 12.), End, 3.);
                }
                else if (ShapeKind == Shape::Zone)
                {
                    if (!bConsumed)
                    {
                        Round(Detail, 4., P, 12., Part.Size);
                        Round(Hardware, -4., P, 8., Part.Size * .79);
                        if (Part.Kind == Kind::PortalIn || Part.Kind == Kind::PortalOut)
                        {
                            const double End = Part.Size * .32;
                            Line(Detail, -12., P - Along * End, P + Along * End, 4.);
                            for (const double Side : {-1., 1.})
                                Line(Detail, -12., P + Up * (Side * End * .55), P + Along * End, 3.);
                            if (bSelected && Run && Run->PortalExit(I) != INDEX_NONE)
                            {
                                const auto Exit = Course.Parts[Run->PortalExit(I)].Position;
                                for (int32 Dash = 0; Dash < 12; ++Dash)
                                    Line(Detail, 28., FMath::Lerp(P, Exit, Dash / 12.), FMath::Lerp(P, Exit, (Dash + .52) / 12.), 2.);
                            }
                        }
                        else if (!bHasModel) Round(Detail, -18., P, 7., Part.Size * .34);
                    }
                }
                else if (ShapeKind == Shape::Circle)
                {
                    Round(Base, 6., P, 18., Part.Size);
                    if (!bHasModel) Round(Detail, -7., P, 7., Part.Size * .68);
                }
                else
                {
                    for (const auto& Segment : BogCourse::Segments(Part))
                    {
                        Line(Base, 2., Segment.A, Segment.B, BogCourse::SurfaceHalfWidth * 2.);
                        Line(Detail, -3., Segment.A, Segment.B, Part.Kind == Kind::Tube ? 4. : 3.);
                    }
                    if (Part.Kind == Kind::Crown || Part.Kind == Kind::SpringChute)
                    {
                        for (const double Side : {-1., 1.})
                            Round(Detail, -6., P - Up * (Part.Size * .26) + Along * (Side * Part.Size * .16), 8., 12.);
                    }
                    if (Part.Kind == Kind::Fork || Part.Kind == Kind::Flipper || Part.Kind == Kind::Arm)
                        Round(Accent, -8., P, 8., 15.);
                    if (Part.Kind == Kind::Gate)
                    {
                        for (const double Side : {-1., 1.}) Line(Detail, -7., P + Along * (Side * 12.), P - Up * 14., 4.);
                    }
                }
                break;
            }
            }
            if (bSelected)
            {
                const double Span = Part.Kind == Kind::Start || Part.Kind == Kind::ItemWind ? 27. : Part.Size * .5 + 12.;
                for (double Side : {-1., 1.}) Plate(Accent, -24., P + Along * (Span * Side), 4., 3., 26., Part.Angle);
            }
        }
    }
    for (; Next < PartMeshes.Num(); ++Next) PartMeshes[Next]->SetVisibility(false);

    for (auto It = ItemVisuals.CreateIterator(); It; ++It)
    {
        const int32 Key = It.Key();
        const int32 MachineIndex = Key / BogCourse::MaxParts, PartIndex = Key % BogCourse::MaxParts;
        if (!Machines.IsValidIndex(MachineIndex) || !Machines[MachineIndex].Parts.IsValidIndex(PartIndex) ||
            !BogCourse::ItemType(Machines[MachineIndex].Parts[PartIndex].Kind).IsSet())
        {
            if (auto* Visual = It.Value().Get())
            {
                Capture->RemoveShowOnlyComponent(Visual);
                Visual->DestroyComponent();
            }
            ItemVisualKinds.Remove(Key);
            It.RemoveCurrent();
        }
        else if (It.Value()) It.Value()->SetVisibility(VisibleModels.Contains(Key));
    }

    for (int32 I = 0; I < Marbles.Num(); ++I)
    {
        auto* Marble = Marbles[I].Get();
        if (!Trial || !Machines.IsValidIndex(ActiveMachine) || !Trial->Balls.IsValidIndex(I) || Trial->Balls[I].bMissed)
        {
            Marble->SetVisibility(false);
            continue;
        }
        const auto& Ball = Trial->Balls[I];
        auto* Material = Ball.Effects.Pig > Trial->Elapsed ? EffectBall.Get() :
            Ball.Effects.Bubble > Trial->Elapsed ? BubbleBall.Get() : BallColors[I].Get();
        if (Marble->GetMaterial(0) != Material) Marble->SetMaterial(0, Material);
        Marble->SetVisibility(true);
        const auto& Course = Machines[ActiveMachine];
        const auto WorldPosition = Course.CanvasPosition + FVector2D(Ball.Position.X, Ball.Position.Y);
        const bool bSpatial = Course.IsSpatial();
        const double Depth = bSpatial ? -Ball.Position.Z * Scale : Orbit.bEnabled ? 0. : -32.;
        Marble->SetRelativeLocation(BoardPoint(Depth, (WorldPosition - View.Center) * Scale));
        Marble->SetRelativeScale3D(FVector(bSpatial || Orbit.bEnabled ? Scale : FMath::Min(Scale, 6.), Scale, Scale) * (Ball.Radius() * 2. / 100.));
    }
    Capture->CaptureScene();
}
