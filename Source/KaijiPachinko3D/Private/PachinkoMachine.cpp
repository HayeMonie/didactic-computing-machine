#include "PachinkoMachine.h"
#include "AmberCassette.h"
#include "BogEnduranceCourse.h"
#include "BogCabinetFinish.h"
#include "BogInfiniteItems.h"
#include "RHI.h"
#include "Components/SphereComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Components/CapsuleComponent.h"

#include "CompGeom/Delaunay2.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"

namespace
{
const FLinearColor Gold(.63f, .32f, .082f), Brass(.41f, .20f, .054f), Ivory(.96f, .78f, .43f);
const FLinearColor Dark(.021f, .026f, .032f), Teal(.018f, .12f, .124f);
const FLinearColor Mint(.045f, .87f, .67f), Ruby(.79f, .055f, .048f);
const FVector Facing(1, 0, 0);
const FLinearColor RailSteel(.28f,.32f,.34f), Nickel(.50f,.54f,.53f), Gunmetal(.092f,.114f,.123f);
const FLinearColor AgedBronze(.29f,.17f,.088f), BeltRubber(.044f,.051f,.053f), BeltTread(.106f,.118f,.115f);
enum ECourseDraw : int32 { RailTubes=21, RailFittings, RailBushings, RailBrackets, BeltSurface, BeltCleats, IceBacking, GravelBacking, CourseDrawCount };

template <typename T>
T* MakeMachineComponent(APachinkoMachine& Owner, USceneComponent* Parent, const FVector& P, const FQuat& Q = FQuat::Identity)
{
    T* C = NewObject<T>(&Owner, NAME_None, RF_Transient | RF_DuplicateTransient);
    C->CreationMethod = EComponentCreationMethod::UserConstructionScript;
    C->SetupAttachment(Parent ? Parent : Owner.GetRootComponent());
    C->SetMobility(EComponentMobility::Movable);
    C->SetRelativeLocationAndRotation(P, Q);
    C->RegisterComponent();
    return C;
}

struct FSurface
{
    TArray<FVector> P, N;
    TArray<FVector2D> UV;
    TArray<FLinearColor> C;
    TArray<int32> I;

    void Tri(const FVector& A, const FVector& B, const FVector& D, const FLinearColor& Color)
    {
        const FVector Normal = FVector::CrossProduct(B - A, D - A).GetSafeNormal();
        const int32 Index = P.Num();
        for (const FVector& V : {A, B, D})
        {
            P.Add(V); N.Add(Normal); UV.Add(FVector2D(V.X, V.Y) * .01); C.Add(Color);
        }
        I.Append({Index, Index + 2, Index + 1});
    }

    void Quad(const FVector& A, const FVector& B, const FVector& D, const FVector& E, const FLinearColor& Color)
    {
        Tri(A, B, D, Color); Tri(A, D, E, Color);
    }

    void Apply(UProceduralMeshComponent& Mesh, int32 Section, bool bCollision) const
    {
        Mesh.CreateMeshSection_LinearColor(Section, P, I, N, UV, C, {}, bCollision, true);
    }
};

bool ReadTripoSurface(const FString& Base,double Size,FSurface& Surface)
{
    TArray<uint8> Bytes;
    if(!FFileHelper::LoadFileToArray(Bytes,*(Base+TEXT(".kmesh"))) || Bytes.Num()<12) return false;
    FMemoryReader Input(Bytes);
    uint32 Magic=0,Vertices=0,Indices=0;
    Input<<Magic<<Vertices<<Indices;
    if(Magic!=0x48534d4b || !Vertices || Vertices>2000000 || Indices%3!=0 ||
        12+int64(Vertices)*36+int64(Indices)*4!=Bytes.Num()) return false;
    for(uint32 I=0;I<Vertices;++I){
        float X,Y,Z,NX,NY,NZ,U,V;
        uint8 R,G,B,A;
        Input<<X<<Y<<Z<<NX<<NY<<NZ<<U<<V<<R<<G<<B<<A;
        Surface.P.Add(FVector(Z,X,Y)*Size);
        Surface.N.Add(FVector(NZ,NX,NY));
        Surface.UV.Add({U,V});
        Surface.C.Add(FLinearColor::FromSRGBColor(FColor(R,G,B,A)));
    }
    for(uint32 I=0;I<Indices;I+=3){
        uint32 A,B,C;
        Input<<A<<B<<C;
        if(A>=Vertices || B>=Vertices || C>=Vertices) return false;
        Surface.I.Append({int32(A),int32(C),int32(B)});
    }
    return true;
}

void ClearTube(APachinkoMachine& Owner,USceneComponent* Parent,TConstArrayView<FVector> Path,
    TConstArrayView<double> Radius,UMaterialInterface* Plastic,const FVector& DepthAxis,int32 Sort=0)
{
    constexpr int32 Sides=36,Subdivisions=8;
    TArray<FVector> Points;
    TArray<double> Radii;
    for(int32 I=0;I<Path.Num()-1;++I){
        const FVector A=Path[I],B=Path[I+1];
        const FVector Start=(B-Path[FMath::Max(0,I-1)])*.48;
        const FVector End=(Path[FMath::Min(Path.Num()-1,I+2)]-A)*.48;
        for(int32 J=0;J<Subdivisions;++J){
            const double T=double(J)/Subdivisions;
            Points.Add(FMath::CubicInterp(A,Start,B,End,T));
            Radii.Add(FMath::Lerp(Radius[I],Radius[I+1],T));
        }
    }
    Points.Add(Path.Last());
    Radii.Add(Radius.Last());
    FSurface Tube;
    const auto AddRing=[&](int32 I,double RadiusAtRing,double Offset=0.,double RadialNormal=1.,double AxialNormal=0.){
        const FVector Tangent=(Points[FMath::Min(I+1,Points.Num()-1)]-Points[FMath::Max(0,I-1)]).GetSafeNormal();
        const FVector Lateral=FVector::CrossProduct(DepthAxis,Tangent).GetSafeNormal();
        const FVector Front=FVector::CrossProduct(Tangent,Lateral).GetSafeNormal();
        const int32 Ring=Tube.P.Num();
        for(int32 J=0;J<Sides;++J){
            const double Angle=J*UE_TWO_PI/Sides;
            const FVector Radial=Lateral*FMath::Cos(Angle)+Front*FMath::Sin(Angle);
            Tube.P.Add(Points[I]+Tangent*Offset+Radial*RadiusAtRing);
            Tube.N.Add((Radial*RadialNormal+Tangent*AxialNormal).GetSafeNormal());
            Tube.UV.Add({double(J)/Sides,double(I)/(Points.Num()-1)});Tube.C.Add(FLinearColor::White);
        }
        return Ring;
    };
    const auto JoinRings=[&](int32 A,int32 B){
        for(int32 J=0;J<Sides;++J){
            const int32 Next=(J+1)%Sides;
            Tube.I.Append({A+J,B+J,B+Next,A+J,B+Next,A+Next});
        }
    };
    for(int32 I=0;I<Points.Num();++I){
        const int32 Ring=AddRing(I,Radii[I]);
        if(I>0) JoinRings(Ring-Sides,Ring);
    }
    // Roll the visible end face into a short inner return so the open bore has a real edge.
    for(int32 End:{0,Points.Num()-1}){
        const double Side=End==0?-1.:1.;
        const double R=Radii[End],Wall=FMath::Clamp(R*.072,.48,1.12);
        const int32 LipOuter=AddRing(End,R-Wall*.18,Side*Wall*.25,.66,Side*.75);
        const int32 LipInner=AddRing(End,R-Wall*.79,Side*Wall*.25,-.55,Side*.84);
        const int32 Inner=AddRing(End,R-Wall,-Side*Wall*2.,-1.);
        if(End==0){
            JoinRings(Inner,LipInner);JoinRings(LipInner,LipOuter);JoinRings(LipOuter,0);
        }else{
            JoinRings(End*Sides,LipOuter);JoinRings(LipOuter,LipInner);JoinRings(LipInner,Inner);
        }
    }
    auto* Shell=MakeMachineComponent<UProceduralMeshComponent>(Owner,Parent,FVector::ZeroVector);
    Tube.Apply(*Shell,0,false);
    Shell->SetMaterial(0,Plastic);
    Shell->SetCastShadow(false);
    Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shell->TranslucencySortPriority=Sort;
    Shell->MarkRenderStateDirty();
}

UMaterialInstanceDynamic* Tint(UObject* Outer, UMaterialInterface* Base, const FLinearColor& C)
{
    if (!Base) return nullptr;
    auto* MID = UMaterialInstanceDynamic::Create(Base, Outer);
    MID->SetScalarParameterValue(TEXT("UseTint"), 1);
    MID->SetVectorParameterValue(TEXT("Tint"), C);
    return MID;
}

UStaticMeshComponent* Solid(APachinkoMachine& Owner, const TCHAR* Shape, FVector P, FVector Scale,
    const FLinearColor& Color, UMaterialInterface* Material, bool bCollision = false,
    FQuat Q = FQuat::Identity, USceneComponent* Parent = nullptr)
{
    auto* M = MakeMachineComponent<UStaticMeshComponent>(Owner, Parent, P, Q);
    const FString Path = FString(TEXT("/Engine/BasicShapes/")) + Shape + TEXT(".") + Shape;
    M->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *Path));
    M->SetRelativeScale3D(Scale);
    if (auto* MID = Tint(M, Material, Color)) M->SetMaterial(0, MID);
    M->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    M->SetCollisionResponseToAllChannels(ECR_Block);
    M->SetGenerateOverlapEvents(false);
    return M;
}

UStaticMeshComponent* Box(APachinkoMachine& Owner, FVector P, FVector Size, const FLinearColor& Color,
    UMaterialInterface* Material, bool bCollision = false, FQuat Q = FQuat::Identity, USceneComponent* Parent = nullptr)
{
    return Solid(Owner, TEXT("Cube"), P, Size / 100, Color, Material, bCollision, Q, Parent);
}

void MetalRod(APachinkoMachine& Owner,USceneComponent* Parent,const FVector& A,const FVector& B,
    double Radius,const FLinearColor& Color,UMaterialInterface* Material)
{
    const FVector Axis=B-A;
    Solid(Owner,TEXT("Cylinder"),(A+B)*.5,{Radius*.02,Radius*.02,Axis.Size()*.01},
        Color,Material,false,FRotationMatrix::MakeFromZ(Axis).ToQuat(),Parent);
}

void CoilSpring(APachinkoMachine& Owner,USceneComponent* Parent,const FVector& Base,UMaterialInterface* Material)
{
    constexpr int32 Turns=4, Segments=Turns*12, Sides=8;
    constexpr double Radius=5.2, Wire=1.15, Length=18.;
    FSurface Surface;
    for(int32 I=0;I<=Segments;++I){
        const double T=double(I)/Segments,A=T*Turns*UE_TWO_PI;
        const FVector Radial(FMath::Cos(A),0.,FMath::Sin(A));
        const FVector Axis(-Radius*FMath::Sin(A),Length/(Turns*UE_TWO_PI),Radius*FMath::Cos(A));
        const FVector Cross=FVector::CrossProduct(Axis,Radial).GetSafeNormal();
        for(int32 Side=0;Side<Sides;++Side){
            const double B=Side*UE_TWO_PI/Sides;
            const FVector Normal=Radial*FMath::Cos(B)+Cross*FMath::Sin(B);
            Surface.P.Add(Base+Radial*Radius+FVector(0.,T*Length,0.)+Normal*Wire);
            Surface.N.Add(Normal);Surface.UV.Add({T,double(Side)/Sides});Surface.C.Add(Nickel);
            if(I==0) continue;
            const int32 Next=(Side+1)%Sides,PrevRing=(I-1)*Sides,ThisRing=I*Sides;
            Surface.I.Append({PrevRing+Side,ThisRing+Side,ThisRing+Next,PrevRing+Side,ThisRing+Next,PrevRing+Next});
        }
    }
    auto* Mesh=MakeMachineComponent<UProceduralMeshComponent>(Owner,Parent,FVector::ZeroVector);
    Surface.Apply(*Mesh,0,false);
    Mesh->SetMaterial(0,Material);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void Beam(APachinkoMachine& Owner, FVector A, FVector B, double Depth, double Width, const FLinearColor& Color,
    UMaterialInterface* Material, bool bCollision = false, USceneComponent* Parent = nullptr)
{
    const FVector Direction = B - A;
    const FQuat Q = FRotationMatrix::MakeFromZX(Direction, Facing).ToQuat();
    Box(Owner, (A + B) * .5, FVector(Depth, Width, Direction.Size() + .4), Color, Material, bCollision, Q, Parent);
}

void Label(APachinkoMachine& Owner, FVector P, const TCHAR* Text, float Size, FColor Color)
{
    auto* L = MakeMachineComponent<UTextRenderComponent>(Owner, nullptr, P);
    L->SetText(FText::FromString(Text));
    L->SetHorizontalAlignment(EHTA_Center);
    L->SetVerticalAlignment(EVRTA_TextCenter);
    L->SetWorldSize(Size);
    L->SetTextRenderColor(Color);
}

}

const TCHAR* BogPropName(EBogProp Prop)
{
    const TCHAR* names[]={TEXT("EMPTY"),TEXT("WIND"),TEXT("DISC"),TEXT("BAR"),TEXT("SPRING"),TEXT("TRIANGLE"),TEXT("JET CANDY"),TEXT("GLUE"),TEXT("BOX")};return names[int(Prop)];
}
int32 BogPropCost(EBogProp p){const int costs[]={0,2,1,1,2,1,2,3,1};return costs[int(p)];}
APachinkoMachine::APachinkoMachine()
{
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickGroup=TG_PrePhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("MachineRoot")));
    RootComponent->SetMobility(EComponentMobility::Movable);
}

void APachinkoMachine::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (!IsRunningCommandlet() && GetWorld() &&
        (GetWorld()->IsGameWorld() || GetWorld()->WorldType == EWorldType::Editor)) Build();
}

void APachinkoMachine::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
    if (!IsRunningCommandlet() && GetWorld() && GetWorld()->WorldType == EWorldType::Editor) Build();
}

void APachinkoMachine::BeginPlay()
{
    Super::BeginPlay();
    Build();
}

namespace
{
constexpr double Unit=.49, Clearance=19.2;
constexpr double PropWindFanHalfSize=17.;
constexpr double WidthScale=APachinkoMachine::WidthScale, AcrossUnit=Unit*WidthScale;
constexpr int32 EdgeGuideKind=16;
constexpr double EntryLaneSpan=204., EntryOffset=EntryLaneSpan*1.23;
const TArray<LongRun::Obstacle>& CourseParts();
FVector2D CourseVector(FVector2D V){return {V.X*WidthScale,V.Y};}
FVector2D BladeVector(double Angle){return CourseVector({FMath::Cos(Angle),FMath::Sin(Angle)});}
const FVector Across(0,-1,0),Down(.104528463,0,-.994521895),Face(.994521895,0,.104528463);
const FQuat PanelQ=FRotationMatrix::MakeFromXZ(Face,-Down).ToQuat();
// Keep the foot of the course at the tray and extend the cabinet uphill.
const FVector CabinetRise=-Down*((LongRun::H-798.)*Unit);
const FVector ApronOffset=Facing*APachinkoMachine::CabinetApronExtension;
}

void APachinkoMachine::BuildHall()
{
    const double FloorSpan=LongRun::H*Unit*6.;
    auto* Floor=Box(*this,FVector(0,0,-14),FVector(FloorSpan,FloorSpan*WidthScale,24),Dark,Metal);
    Floor->SetIgnoreBoundsForEditorFocus(true);
    BuildMarker=Floor;
    for (int32 Side : {-1, 1})
        for (int32 I=0; I<5; ++I)
            Box(*this, FVector(110+I*73, Side*282*WidthScale, -.8)+ApronOffset, FVector(46, 3, 1), I%2 ? Teal : Brass*.35f, Lamps);
    auto* Key = MakeMachineComponent<UDirectionalLightComponent>(*this, nullptr, FVector::ZeroVector, FRotator(-42, 152, 0).Quaternion());
    Key->SetIntensity(2.8f);
    Key->SetLightColor(FColor(255, 222, 174));
    Key->SetForwardShadingPriority(1);
    auto* Fill = MakeMachineComponent<UDirectionalLightComponent>(*this, nullptr, FVector::ZeroVector, FRotator(-18, -139, 0).Quaternion());
    Fill->SetIntensity(1.05f); Fill->SetLightColor(FColor(128, 204, 236)); Fill->SetCastShadows(false);
    auto* Lower = MakeMachineComponent<UPointLightComponent>(*this, nullptr, FVector(267, -138*WidthScale, 183)+ApronOffset);
    Lower->SetIntensity(3500); Lower->SetAttenuationRadius(490); Lower->SetLightColor(FColor(64, 211, 197)); Lower->SetCastShadows(false);
}


namespace
{
constexpr int32 CrownChoiceDisk=1, CrownSectors=40, BlueSlot=3, GoldSlot=23, CrownSlotWidth=3;
constexpr double CrownSectorAngle=UE_TWO_PI/CrownSectors;
constexpr double CrownRadius=125., CrownCenterRadius=12., CrownCenterOffset=22., CrownSlope=.33;
constexpr double CrownSlotInner=CrownRadius*.44, CrownSlotOuter=CrownRadius*.67;
constexpr double CrownRates[]={.49,-.60,.65,0};
const FLinearColor Enamels[]={{.016f,.065f,.082f},{.035f,.046f,.077f},{.018f,.074f,.074f},{.050f,.036f,.072f},{.028f,.070f,.052f},{.020f,.053f,.070f},{.085f,.046f,.039f}};
const FLinearColor Signals[]={Ivory,{.44f,.65f,.97f},Mint,{.73f,.44f,.96f},{.36f,.84f,.48f},Ivory,Gold};
const FLinearColor ToolColor[]={Dark,{.26f,.74f,.98f},{.99f,.36f,.08f},{.68f,.37f,.9f},{.15f,.88f,.46f},{1,.19f,.40f},{.27f,.57f,.95f},{.96f,.65f,.10f},{.13f,.82f,.66f}};
void Collider(UPrimitiveComponent* c,UPhysicalMaterial* pm)
{
    c->SetCollisionProfileName(TEXT("BlockAll"));c->SetGenerateOverlapEvents(false);
    c->SetPhysMaterialOverride(pm);
}
FQuat BladeAngle(double Angle){
    const FVector2D Axis=BladeVector(Angle);
    return FRotationMatrix::MakeFromXZ(Face,Across*Axis.X+Down*Axis.Y).ToQuat();
}
}
FVector APachinkoMachine::Board(double x,double y,double depth)
{return FVector(-11,0,465)+CabinetRise+Across*((x-300)*AcrossUnit)+Down*(y*Unit)+Face*depth;}
FVector APachinkoMachine::BoardNormal(){return Face;}
FVector APachinkoMachine::Coordinate(FVector world)
{
    auto d=world-Board(0,0);return {FVector::DotProduct(d,Across)/AcrossUnit,FVector::DotProduct(d,Down)/Unit,FVector::DotProduct(d,Face)};
}
bool APachinkoMachine::IsCabinetOccluding(const FVector& Eye,const FVector& Point) const
{
    const FVector Scale(AcrossUnit,Unit,1.);
    const FVector Start=Coordinate(Eye)*Scale,End=Coordinate(Point)*Scale;
    const FVector Direction=End-Start;
    return CabinetOccluders.ContainsByPredicate([&](const FBox& Occluder){
        return FMath::LineBoxIntersection(Occluder,Start,End,Direction);
    });
}

FVector APachinkoMachine::KeepRaceCameraClear(const FVector& Target,const FVector& Offset) const
{
    if(!IsCabinetOccluding(Target+Offset,Target)) return Offset;

    const double Distance=Offset.Size();
    const FRotator Requested=Offset.Rotation();
    FRotator ClearView(Requested.Pitch,Face.Rotation().Yaw,0.);
    // Correct a blocked side angle without taking away vertical control.
    if(IsCabinetOccluding(Target+ClearView.Vector()*Distance,Target))
        ClearView=Face.Rotation();
    const auto At=[&](double Blend){
        return FRotator(FMath::Lerp(ClearView.Pitch,Requested.Pitch,Blend),
            FMath::Lerp(ClearView.Yaw,Requested.Yaw,Blend),0.).Vector()*Distance;
    };
    double Clear=0.,Blocked=1.;
    for(int32 I=0;I<6;++I){
        const double Blend=(Clear+Blocked)*.5;
        if(IsCabinetOccluding(Target+At(Blend),Target)) Blocked=Blend;
        else Clear=Blend;
    }
    return At(Clear);
}
FVector APachinkoMachine::Entry(double lane,double jitter){return Board(300+lane*EntryLaneSpan+jitter,60.0,Clearance*.53);}
double APachinkoMachine::Boundary(int n){return LongRun::Bounds[FMath::Clamp(n,0,7)];}
const TCHAR* APachinkoMachine::Zone(int n)
{
    return LongRun::Names[FMath::Clamp(n,0,6)];
}
bool APachinkoMachine::Goal(FVector a,FVector b,double& fraction)
{
    const double y=LongRun::GoalY;
    if(a.Y>=y || b.Y<y || b.Y<=a.Y)return false;
    fraction=(y-a.Y)/(b.Y-a.Y);
    FVector at=FMath::Lerp(a,b,fraction);
    return at.X>LongRun::FinishLeft && at.X<LongRun::FinishRight && at.Z>=0. && at.Z<=Clearance;
}
void APachinkoMachine::Build()
{
    if(bBuilt && BuildMarker.IsValid())return; bBuilt=true;
    CoursePropSeed.Reset();
    Slots.Reset();SlotMarkers.Reset();Props.Reset();PropWindRotors.Reset();SlotCoords.Reset();Movers.Reset();Kinds.Reset();Angles.Reset();LastStroke.Reset();NextAllowed.Reset();PropParts.Reset();
    Contacts.Reset();TripoTextures.Reset();LoadedTripo=0;bRunning=false;MotorTime=0;Gfx.Reset();
    Metal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_PachinkoCabinet.M_PachinkoCabinet"));
    Lacquer=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_PachinkoMarble.M_PachinkoMarble"));
    Lamps=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_PachinkoLamps.M_PachinkoLamps"));
    Glass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_PachinkoGlass.M_PachinkoGlass"));
    // steel pins, rubber bumper, rails, dead felt, glass bed
    for(auto pair:{FVector2D(.17,.38),FVector2D(.42,.83),FVector2D(.19,.17),FVector2D(.72,.045),FVector2D(.17,.11),FVector2D(.07,.13)})
    {
        auto* pm=NewObject<UPhysicalMaterial>(this);
        pm->Friction=pair.X;pm->Restitution=pair.Y;
        pm->bOverrideRestitutionCombineMode=true;pm->RestitutionCombineMode=EFrictionCombineMode::Average;
        Contacts.Add(pm);
    }
    BuildHall();
    BuildCabinet();
    MakeBoard();
    LoadedTripo+=AddSculpture(TEXT("JackpotCrownTopper"),FVector(-8,0,595)+CabinetRise+ApronOffset*.5,64.)?1:0;
    LoadedTripo+=AddSculpture(TEXT("BogDemonGate"),FVector(163,0,43)+ApronOffset,35.)?1:0;
    UE_LOG(LogTemp,Display,TEXT("ENDURANCE BUILD acts=7 cells=%d parts=%d height=%.1f slots=%d Tripo=%d width_cm=%.2f length_cm=%.2f"),CellCount(),CourseParts().Num(),LongRun::H,Slots.Num(),LoadedTripo,(LongRun::FinishRight-LongRun::FinishLeft)*AcrossUnit,LongRun::GoalY*Unit);
}
USceneComponent* APachinkoMachine::MakePin(double x,double y,double r,FLinearColor c,int mat,bool bumper)
{
    auto* root=MakeMachineComponent<USceneComponent>(*this,nullptr,Board(x,y,Clearance*.5),FRotationMatrix::MakeFromZ(Face).ToQuat());
    const double rr=r*Unit;
    auto* body=MakeMachineComponent<UCapsuleComponent>(*this,root,FVector::ZeroVector);
    body->ComponentTags.Add(bumper?TEXT("Bumper"):TEXT("Peg"));body->SetCapsuleSize(rr,Clearance*.5+rr+.7);Collider(body,Contacts[mat]);

    return root;
}
USceneComponent* APachinkoMachine::MakeBlade(double x,double y,double len,double radius,double ang,FLinearColor c,int mat)
{
    auto* root=MakeMachineComponent<USceneComponent>(*this,nullptr,Board(x,y,Clearance*.5),BladeAngle(ang));
    const double l=len*Unit*BladeVector(ang).Size(),r=radius*Unit;
    auto* box=MakeMachineComponent<UBoxComponent>(*this,root,FVector::ZeroVector);
    box->ComponentTags.Add(TEXT("Blade"));box->SetBoxExtent({Clearance*.5+.6,r,l*.5});Collider(box,Contacts[mat]);

    for(int end:{-1,1}){
        FVector at(0,0,end*l*.5);FQuat q=FRotationMatrix::MakeFromZ(FVector::XAxisVector).ToQuat();
        auto* cap=MakeMachineComponent<UCapsuleComponent>(*this,root,at,q);
        cap->SetCapsuleSize(r,Clearance*.5+r+.6);Collider(cap,Contacts[mat]);

    }

    return root;
}
void APachinkoMachine::BuildCabinet()
{
    // Everything in this assembly is furniture, outside the active glass cassette.
    // Local convention: X faces the player; Y spans the machine; Z is height (cm).
    using namespace BogCabinetFinish;
    FSurface body,trim;
    auto mould=[&](TArray<FVector2D> shape,double front,double back,const FLinearColor& paint){
        // Convex fascia, chamfered manually in the Y/Z outline; dark sides give it visible thickness.
        FVector2D mid(0,0);for(auto q:shape)mid+=q;mid/=shape.Num();
        auto v=[](double x,FVector2D q){return FVector(x,q.X,q.Y);};
        for(int i=0;i<shape.Num();++i){
            FVector2D a=shape[i],b=shape[(i+1)%shape.Num()];
            body.Tri(v(front,mid),v(front,a),v(front,b),paint);
            body.Quad(v(front,a),v(back,a),v(back,b),v(front,b),paint*.48f);
            body.Tri(v(back,mid),v(back,b),v(back,a),Ebony);
        }
    };
    auto section=[&](double z,double x0,double x1,double half,double bevel){
        return TArray<FVector>{{x0+bevel,-half,z},{x1-bevel,-half,z},{x1,-half+bevel,z},{x1,half-bevel,z},
            {x1-bevel,half,z},{x0+bevel,half,z},{x0,half-bevel,z},{x0,-half+bevel,z}};
    };
    auto deck=[&](double z0,double z1,double back,double front,double lower,double upper,FLinearColor c){
        front+=CabinetApronExtension;
        auto bot=section(z0,back,front,lower,17),top=section(z1,back+2,front-2,upper,17);
        for(int i=0;i<8;++i){int j=(i+1)%8;body.Quad(bot[i],bot[j],top[j],top[i],c*(i==1||i==3?.82f:1.f));
            body.Tri({(back+front)*.5,0,z1},top[i],top[j],c*.78f);}
    };
    // The extended plinth supports the cabinet and leaves room for the return tray.
    constexpr double PlinthWidth=1.29;
    const auto Wide=[&](double HalfWidth){return HalfWidth*PlinthWidth*WidthScale;};
    deck(2,11,-122,163,Wide(203),Wide(207),Ebony);
    deck(11,17,-120,164,Wide(207),Wide(208),Satin);
    deck(17,42,-119,161,Wide(204),Wide(198),Plum);
    deck(42,47,-118,159,Wide(198),Wide(199),Gold);
    deck(47,67,-113,150,Wide(195),Wide(184),LacquerRed);
    // Use the depth required by the circular decks for the entire cabinet.
    constexpr double Front=CabinetFrontDepth, Back=-285., First=-5., Last=LongRun::H;
    CabinetOccluders.Reset();
    const auto Span=[&](double X,double From,double To,double Depth,double Thickness,double Width,FLinearColor Color){
        const double Middle=(From+To)*.5,Length=(To-From)*Unit;
        Width*=WidthScale;
        const FVector Center(X*AcrossUnit,Middle*Unit,Depth);
        const FVector Half(Width*.5,Length*.5,Thickness*.5);
        CabinetOccluders.Emplace(Center-Half,Center+Half);
        Box(*this,Board(X,Middle,Depth),{Thickness,Width,Length},Color,Metal,false,PanelQ);
    };
    Span(300.,-38.,Last,Back-8.,18.,484.,Ebony);
    Span(300.,-65.,First,(Front+Back)*.5,Front-Back,484.,Plum);
    auto* Pane=Box(*this,Board(300.,(First+Last)*.5,Front),{.24,604.*AcrossUnit,(Last-First)*Unit},
        Teal,Glass,false,PanelQ);
    GlassPanel=Pane;
    if(auto* Material=Cast<UMaterialInstanceDynamic>(Pane->GetMaterial(0)))
        Material->SetVectorParameterValue(TEXT("Glaze"),FLinearColor(.010f,.025f,.035f));
    Pane->SetVisibility(false);
    Pane->SetCastShadow(false);
    Pane->TranslucencySortPriority=2;
    Pane->MarkRenderStateDirty();
    for(int32 Side:{-1,1}){
        Span(300.+Side*472.,First,Last,(Front+Back)*.5,Front-Back,28.,Plum);
        Span(300.+Side*373.,First,Last,Front-7.,22.,56.,LacquerRed);
        Span(300.+Side*316.,First,Last,Front-1.,7.,13.,Ebony);
        Span(300.+Side*312.,First,Last,Front+2.,5.,3.2,Gold);
        Span(300.+Side*421.,First,Last,Front+1.,6.,6.,Brass);
    }
    for(int32 I=0;I<CellCount();++I){
        const double Y=CellStart(I);
        for(int32 Side:{-1,1}){
            Span(300.+Side*407.,Y+55.,Y+121.,Front+1.,8.,32.,Ebony);
            for(int32 Tick=0;Tick<3;++Tick){
                const double Mark=Y+67.+Tick*20.;
                const double X=300.+Side*407.;
                Box(*this,Board(X,Mark,Front+6.),{3.,20.-Tick*4.,3.2},Tick==0?Teal:Brass,
                    Tick==0?Lamps.Get():Metal.Get(),false,PanelQ);
            }
        }
    }
    for(int32 I=1;I<7;++I){
        const double Y=Boundary(I);
        Span(300.,Y-18.,Y+18.,Back-19.,8.,484.,Satin);
        for(int32 Side:{-1,1}){
            Span(300.+Side*402.,Y-26.,Y+26.,Front-12.,47.,111.,Plum);
            Span(300.+Side*402.,Y-19.,Y+19.,Front+12.,5.,95.,Satin);
        }
    }
    // Stepped, glass-fronted marquee and the original crown mount.
    { const int first=body.P.Num();
    const double Extension=CabinetApronExtension;
    const FVector MarqueeOffset=CabinetRise+ApronOffset;
    mould({{-188,456},{-165,444},{165,444},{188,456},{188,481},{172,498},{-172,498},{-188,481}},44+Extension,-112,Gold);
    mould({{-179,461},{-161,450},{161,450},{179,461},{179,478},{165,490},{-165,490},{-179,478}},47+Extension,44+Extension,Plum);
    mould({{-118,458},{118,458},{130,468},{118,480},{-118,480},{-130,468}},49+Extension,46+Extension,Ebony);
    Label(*this,FVector(50.5,0,498)+MarqueeOffset,TEXT("T H E   B O G"),22.0,FColor(252,217,145));
    for(int side:{-1,1})
        for(int j=0;j<3;++j){
            double y=side*(138.+9*j);
            Beam(*this,FVector(50,y,491.)+MarqueeOffset,FVector(50,y+side*6,502.)+MarqueeOffset,2.2,2.,j<2?Gold:Ivory,Metal);
        }
    Box(*this,FVector(-10,0,527)+CabinetRise+ApronOffset*.5,{94,116*WidthScale,7},Brass,Metal);
    Box(*this,FVector(-10,0,533)+CabinetRise+ApronOffset*.5,{80,91*WidthScale,6},Ebony,Metal);
    for(int k=first;k<body.P.Num();++k){
        body.P[k].Y*=PlinthWidth*WidthScale;
        body.P[k]+=CabinetRise+FVector(0.,0.,28.);
        body.N[k].Y/=PlinthWidth*WidthScale;
        body.N[k].Normalize();
    } }
    // Draw a U-shaped cast metal tray in plan. The interior is concave and rimmed.
    const FVector basin=FVector(103,29*WidthScale,72)+ApronOffset;
    constexpr int N=72;
    auto oval=[&](double rx,double ry,double z,double a){return basin+FVector(rx*FMath::Cos(a),ry*WidthScale*FMath::Sin(a),z);};
    for(int j=0;j<N;++j){
        double a=j*UE_TWO_PI/N,b=(j+1)*UE_TWO_PI/N;
        auto o0=oval(48,102,10,a),o1=oval(48,102,10,b);
        auto i0=oval(43.5,96.5,10,a),i1=oval(43.5,96.5,10,b);
        auto f0=oval(30,77,-.5,a),f1=oval(30,77,-.5,b);
        trim.Quad(oval(44,98,-2.,a),oval(44,98,-2.,b),o1,o0,Satin);
        trim.Quad(o0,o1,i1,i0,Chrome); trim.Quad(i0,i1,f1,f0,Chrome*.49f);
        trim.Tri(basin+FVector(0,0,-.5),f0,f1,Ebony);
    }
    // Ready-stock marbles rest in the separate tray, with no game collision.
    for(int row=0;row<3;++row)
        for(int col=0;col<5-row;++col){
            double x=basin.X-9+row*5.,y=basin.Y+WidthScale*(43.+col*5.5+row*1.65);
            Solid(*this,TEXT("Sphere"),{x,y,74.5+row*.20},{.055,.055,.055},Chrome,Metal);
        }
    // A proper launch handle: a canted mounting collar, knurled rim and finger rest.
    auto n=FVector(.84,-.10,.53).GetSafeNormal();
    auto q=FRotationMatrix::MakeFromZ(n).ToQuat();const FVector dial=FVector(118,-133*WidthScale,85)+ApronOffset;
    auto cyl=[&](FVector p,double r,double h,FLinearColor c){return Solid(*this,TEXT("Cylinder"),p,{r*.02,r*.02,h*.01},c,Metal,false,q);};
    cyl(dial,28,8,Ebony);cyl(dial+n*5,25.5,4,Chrome);cyl(dial+n*11,20.5,12,Satin);
    cyl(dial+n*18,17.4,5,Plum);cyl(dial+n*21.2,11.2,2.5,Ebony);
    for(int j=0;j<22;++j){
        double a=j*UE_TWO_PI/22.;
        FVector v=q.RotateVector({FMath::Cos(a),FMath::Sin(a),0});
        auto tick=FRotationMatrix::MakeFromXZ(v,n).ToQuat();
        Box(*this,dial+n*9.+v*20.,{3,1.15,6},Chrome,Metal,false,tick);
    }
    FVector root=dial+n*22,tip=root+q.RotateVector({11,-19,5});
    Beam(*this,root,tip,5,6,Gold,Metal);
    Solid(*this,TEXT("Sphere"),tip,{.12,.12,.12},Plum,Lacquer);
    // Raised stone escutcheon in the front of the plinth, below the physical finish sensor.
    Box(*this,FVector(156,0,37)+ApronOffset,{8,65,42},Ebony,Metal);
    for(int side:{-1,1}){
        Beam(*this,FVector(161,side*27.,18)+ApronOffset,FVector(161,side*39.,31)+ApronOffset,3,2,Gold,Metal);
        Beam(*this,FVector(161,side*39.,31)+ApronOffset,FVector(161,side*30.,53)+ApronOffset,3,2,Gold,Metal);
        for(int k=0;k<3;++k) Box(*this,FVector(160,side*(65.+11*k),33.+2*k)+ApronOffset,{2,8,1.6},Brass,Metal);
    }
    // Lower cabinet's ornament sits below the exit throat, not in a competing lane.
    Box(*this,FVector(150,100*WidthScale,50.)+ApronOffset,{7,77,14},Ebony,Metal);
    Label(*this,FVector(154.5,100*WidthScale,50.)+ApronOffset,TEXT("A M B E R   F A L L S"),5.7,FColor(241,204,135));
    // Glass-to-tray chute is decorative after the physical scoring cup.
    for(int s:{-1,1})Beam(*this,FVector(39,s*28.,85)+ApronOffset,FVector(67,s*21.,71)+ApronOffset,5,3.4,Gold,Metal);
    auto* skin=MakeMachineComponent<UProceduralMeshComponent>(*this,nullptr,FVector::ZeroVector);
    skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    // The cabinet material reads linear vertex colour, so do not encode these values to sRGB twice.
    for(auto pair:{TPair<int,FSurface*>(0,&body),TPair<int,FSurface*>(1,&trim)}){
        const FSurface& f=*pair.Value;
        skin->CreateMeshSection_LinearColor(pair.Key,f.P,f.I,f.N,f.UV,f.C,{},false,false);
    }
    skin->SetMaterial(0,Metal);skin->SetMaterial(1,Metal);
}

namespace 
{

struct FEndPose
{
    FVector2D C;
    double A;
    double LengthScale=1.;

    FVector2D AxisInBoardUnits() const { return BladeVector(A)*LengthScale; }
};

bool HasFixedBladePivot(const LongRun::Obstacle& Part)
{
    return !Part.Pin && (Part.Motion==2 || (Part.Motion==4 && Part.AX==0.));
}

FEndPose RigidBladePose(FVector2D Pivot,double InitialAngle,double Turn)
{
    // Rotate the widened rest shape in physical board space, then convert for the board helpers.
    const FVector2D Rest=BladeVector(InitialAngle);
    const double S=FMath::Sin(Turn),C=FMath::Cos(Turn);
    const FVector2D MapAxis((C*Rest.X-S*Rest.Y)/WidthScale,S*Rest.X+C*Rest.Y);
    return {Pivot,FMath::Atan2(MapAxis.Y,MapAxis.X),MapAxis.Size()};
}

FEndPose Pose(const LongRun::Obstacle& o,double clock)
{
    const double q=o.Om*clock+o.Ph;
    if(o.Motion==1)return {{o.PX+o.AX*FMath::Cos(q),o.PY+o.AY*FMath::Sin(q)},0};
    if(o.Motion==2)return RigidBladePose({o.PX,o.PY},o.Base+o.Ph,o.Om*clock);
    if(o.Motion==3)return {{o.PX+o.AX*FMath::Sin(q),o.PY},o.Base};
    if(o.Motion==4){
        const double Initial=o.Base+o.AY*FMath::Sin(o.Ph),Angle=o.Base+o.AY*FMath::Sin(q);
        return RigidBladePose({o.PX+o.AX*FMath::Cos(Angle),o.PY+o.AX*FMath::Sin(Angle)},Initial,Angle-Initial);
    }
    return {{o.X,o.Y},o.A};
}

struct FObstacleClearance
{
    FVector Start,End;
    double Radius;
};

FObstacleClearance ClearanceFor(const LongRun::Obstacle& Part)
{
    const double Radius=Part.R*Unit;
    if(Part.Motion){
        const FVector Pivot(Part.PX*AcrossUnit,Part.PY*Unit,0.);
        const double Travel=FMath::Max(FMath::Abs(Part.AX)*AcrossUnit,FMath::Abs(Part.AY)*Unit);
        return {Pivot,Pivot,Radius+Travel+Part.L*AcrossUnit*.5};
    }
    const FVector Center(Part.X*AcrossUnit,Part.Y*Unit,0.);
    const FVector2D Axis=BladeVector(Part.A)*(Part.L*Unit*.5);
    const FVector Extent(Axis.X,Axis.Y,0.);
    return {Center-Extent,Center+Extent,Radius};
}

FVector CoursePlane(FVector2D Map)
{
    return {Map.X*AcrossUnit,Map.Y*Unit,0.};
}

bool ClearsReliefWalls(const FObstacleClearance& Footprint)
{
    const double Radius=Footprint.Radius;
    if(FMath::Min(Footprint.Start.X,Footprint.End.X)-Radius < LongRun::FinishLeft*AcrossUnit ||
       FMath::Max(Footprint.Start.X,Footprint.End.X)+Radius > LongRun::FinishRight*AcrossUnit)
        return false;

    struct FWallSlice
    {
        FVector Corners[4];
        FVector2D Left,Right;
        double Top,Bottom;
    };
    static const TArray<FWallSlice> Walls=[]
    {
        TArray<FWallSlice> Result;
        for(const auto& Slice:LongRun::Land)
        {
            if(FMath::Max(Slice.R0-Slice.L0,Slice.R1-Slice.L1)<.02) continue;
            const double Top=LongRun::CourseY(Slice.Lo),Bottom=LongRun::CourseY(Slice.Hi);
            Result.Add({{CoursePlane({Slice.L0,Top}),CoursePlane({Slice.R0,Top}),
                         CoursePlane({Slice.R1,Bottom}),CoursePlane({Slice.L1,Bottom})},
                {Slice.L0*AcrossUnit,Slice.L1*AcrossUnit},{Slice.R0*AcrossUnit,Slice.R1*AcrossUnit},
                 Top*Unit,Bottom*Unit});
        }
        return Result;
    }();

    const double Top=FMath::Min(Footprint.Start.Y,Footprint.End.Y)-Radius;
    const double Bottom=FMath::Max(Footprint.Start.Y,Footprint.End.Y)+Radius;
    for(const auto& Wall:Walls)
    {
        if(Wall.Bottom<Top || Wall.Top>Bottom ||
           FMath::Max(Footprint.Start.X,Footprint.End.X)+Radius<FMath::Min(Wall.Left.X,Wall.Left.Y) ||
           FMath::Min(Footprint.Start.X,Footprint.End.X)-Radius>FMath::Max(Wall.Right.X,Wall.Right.Y)) continue;

        for(const FVector& Point:{Footprint.Start,Footprint.End})
        {
            if(Point.Y<Wall.Top || Point.Y>Wall.Bottom) continue;
            const double T=(Point.Y-Wall.Top)/(Wall.Bottom-Wall.Top);
            if(Point.X>=FMath::Lerp(Wall.Left.X,Wall.Left.Y,T) && Point.X<=FMath::Lerp(Wall.Right.X,Wall.Right.Y,T)) return false;
        }
        for(int32 Edge=0;Edge<4;++Edge)
        {
            FVector OnFootprint,OnWall;
            FMath::SegmentDistToSegmentSafe(Footprint.Start,Footprint.End,Wall.Corners[Edge],Wall.Corners[(Edge+1)%4],OnFootprint,OnWall);
            if(FVector::DistSquared(OnFootprint,OnWall)<=FMath::Square(Radius)) return false;
        }
    }
    return true;
}

bool HasCoursePassage(const FObstacleClearance& Candidate,TConstArrayView<FObstacleClearance> Blockers,double PassageWidth)
{
    for(const auto& Blocker:Blockers){
        const double Margin=PassageWidth+Candidate.Radius+Blocker.Radius;
        if(FMath::Max(Candidate.Start.Y,Candidate.End.Y)+Margin<FMath::Min(Blocker.Start.Y,Blocker.End.Y) ||
            FMath::Min(Candidate.Start.Y,Candidate.End.Y)-Margin>FMath::Max(Blocker.Start.Y,Blocker.End.Y) ||
            FMath::Max(Candidate.Start.X,Candidate.End.X)+Margin<FMath::Min(Blocker.Start.X,Blocker.End.X) ||
            FMath::Min(Candidate.Start.X,Candidate.End.X)-Margin>FMath::Max(Blocker.Start.X,Blocker.End.X)) continue;
        FVector OnPart,OnBlocker;
        FMath::SegmentDistToSegmentSafe(Candidate.Start,Candidate.End,Blocker.Start,Blocker.End,OnPart,OnBlocker);
        if(FVector::DistSquared(OnPart,OnBlocker)<FMath::Square(Margin)) return false;
    }
    return true;
}

const TArray<LongRun::Obstacle>& CourseParts()
{
    static const TArray<LongRun::Obstacle> Parts=[]
    {
        TArray<LongRun::Obstacle> Result;
        Result.Append(LongRun::Parts.data(),LongRun::PartCount);
        TArray<FObstacleClearance> Blockers;
        for(const auto& Part:Result)
            if(Part.Style!=7) Blockers.Add(ClearanceFor(Part));

        // Preserve room for two marbles between added obstacles and the existing motion envelopes.
        constexpr double PassageWidth=28.;
        const auto AddIfClear=[&](const LongRun::Obstacle& Part)
        {
            const auto Candidate=ClearanceFor(Part);
            if(!HasCoursePassage(Candidate,Blockers,PassageWidth)) return false;
            Result.Add(Part);
            Blockers.Add(Candidate);
            return true;
        };

        // Stagger the deflectors vertically so each launch lane has its own first contact and a side exit.
        for(int32 Lane=0;Lane<BogRunnerCount;++Lane)
        {
            LongRun::Obstacle Guide{};
            Guide.Style=2;
            Guide.X=FMath::Lerp(300.-EntryOffset,300.+EntryOffset,double(Lane)/(BogRunnerCount-1));
            Guide.Y=98.+(Lane%3)*23.;
            Guide.R=3.8;
            Guide.L=15.;
            Guide.A=Lane%2==0?.97:2.17;
            Guide.E=.46;
            Guide.Fr=.32;
            Result.Add(Guide);
            Blockers.Add(ClearanceFor(Guide));
        }

        constexpr double GuideRadius=5.4,GuideGrade=.94;
        constexpr double GuideInset=GuideRadius*Unit/AcrossUnit+.2;
        // Keep the previous slope, but cut the mount back inside the rail by a full cap radius.
        constexpr double GuideLeadIn=9.;
        const auto Place=[&](int32 Side,double StartY,double Reach)
        {
            const double Inward=Side<0?1.:-1.;
            const double WallX=Side<0?LongRun::FinishLeft:LongRun::FinishRight;
            const FVector2D A(WallX+GuideInset*Inward,StartY+(GuideInset+GuideLeadIn)*GuideGrade);
            const FVector2D B(WallX+Reach*Inward,StartY+(Reach+GuideLeadIn)*GuideGrade);
            const FVector2D Mid=(A+B)*.5,Delta=B-A;
            LongRun::Obstacle Guide{};
            Guide.Style=2;
            Guide.X=Mid.X;
            Guide.Y=Mid.Y;
            Guide.R=GuideRadius;
            Guide.L=Delta.Size();
            Guide.A=FMath::Atan2(Delta.Y,Delta.X);
            Guide.Kind=EdgeGuideKind;
            Guide.E=.26;
            Guide.Fr=.45;
            if(!AddIfClear(Guide)) return false;
            UE_LOG(LogTemp,Verbose,TEXT("EDGE GUIDE side=%d y=%.2f reach=%.2f inside_cm=%.2f"),
                Side,A.Y,Reach,GuideInset*AcrossUnit-GuideRadius*Unit);
            return true;
        };

        const auto AddSection=[&](int32 Side,double First,double Last)
        {
            constexpr double Pitch=370.;
            constexpr double Offsets[]={0.,-24.,24.,-48.,48.,-72.,72.,-96.,96.,-120.,120.,-144.,144.};
            for(int32 Row=0;First+Pitch*Row<Last;++Row){
                const double CenterY=First+Pitch*Row;
                bool bPlaced=false;
                for(double Reach:{Row%2?77.:89.,65.,51.,39.}){
                    for(double Offset:Offsets){
                        const double StartY=CenterY+Offset;
                        if(StartY<First-65. || StartY+(GuideLeadIn+Reach)*GuideGrade>Last+40.) continue;
                        if(Place(Side,StartY,Reach)){
                            bPlaced=true;
                            break;
                        }
                    }
                    if(bPlaced) break;
                }
            }
        };
        const int32 UpperStart=Result.Num();
        AddSection(-1,255.,LongRun::Crux-250.);
        const int32 UpperLeft=Result.Num()-UpperStart;
        AddSection(1,415.,LongRun::Crux-250.);
        const int32 UpperRight=Result.Num()-UpperStart-UpperLeft;
        const int32 FinishStart=Result.Num();
        AddSection(-1,LongRun::FinishCourse+206.,LongRun::SpringPortalSection-95.);
        const int32 FinishLeft=Result.Num()-FinishStart;
        AddSection(1,LongRun::FinishCourse+362.,LongRun::SpringPortalSection-95.);
        UE_LOG(LogTemp,Display,TEXT("EDGE GUIDES upper_left=%d upper_right=%d finish_left=%d finish_right=%d"),
            UpperLeft,UpperRight,FinishLeft,Result.Num()-FinishStart-FinishLeft);

        const int32 BeforePins=Result.Num();
        for(size_t I=0;I+1<LongRun::Cells.size();++I){
            const double Start=LongRun::Cells[I].Start;
            if(Start>=LongRun::Crux) break;
            const double End=FMath::Min(LongRun::Cells[I+1].Start,LongRun::Crux-145.);
            const double Span=End-Start;
            if(Span<170.) continue;

            // Stagger one pin per row and choose an open pocket across the playable middle.
            const int32 Rows=FMath::Clamp(FMath::FloorToInt(Span/180.),1,5);
            constexpr double Columns[]={115.,205.,300.,395.,485.};
            constexpr double Offsets[]={0.,-29.,29.,-58.,58.};
            for(int32 Row=0;Row<Rows;++Row){
                const int32 First=int32((I+Row*2)%UE_ARRAY_COUNT(Columns));
                LongRun::Obstacle Pin{};
                Pin.Pin=1;
                Pin.R=7.;
                Pin.E=.72;
                Pin.Fr=.85;
                bool bPlaced=false;
                for(double Offset:Offsets){
                    Pin.Y=Start+Span*(Row+1.)/(Rows+1.)+Offset;
                    for(int32 Attempt=0;Attempt<UE_ARRAY_COUNT(Columns);++Attempt){
                        Pin.X=Columns[(First+Attempt)%UE_ARRAY_COUNT(Columns)];
                        if(AddIfClear(Pin)){
                            bPlaced=true;
                            break;
                        }
                    }
                    if(bPlaced) break;
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("ADDITIONAL COURSE PINS count=%d"),Result.Num()-BeforePins);
        return Result;
    }();
    return Parts;
}
}
int APachinkoMachine::CellCount(){return int32(LongRun::Cells.size());}
int APachinkoMachine::CellAt(double y)
{
    int lo=0,hi=CellCount();while(lo+1<hi){int mid=(lo+hi)/2;if(LongRun::Cells[mid].Start<=y)lo=mid;else hi=mid;}return lo;
}
double APachinkoMachine::CellStart(int i){return i>=CellCount()?LongRun::H:LongRun::Cells[FMath::Max(i,0)].Start;}
const TCHAR* APachinkoMachine::CellName(int i){return LongRun::Cells[FMath::Clamp(i,0,CellCount()-1)].Name;}
const TCHAR* APachinkoMachine::CellDisplayName(int i)
{
    const auto& Cell=LongRun::Cells[FMath::Clamp(i,0,CellCount()-1)];
    return Cell.DisplayName?Cell.DisplayName:Cell.Name;
}
const TCHAR* APachinkoMachine::CellHint(int i){return LongRun::Cells[FMath::Clamp(i,0,CellCount()-1)].Hint;}
double APachinkoMachine::GoalDistance(){return LongRun::GoalY;}
double APachinkoMachine::CrownRunoutStart(){return LongRun::Runout;}
double APachinkoMachine::CrownSpringStart(){return LongRun::SpringJump;}
double APachinkoMachine::CrownFinishStart(){return LongRun::FinishCourse;}
const TCHAR* APachinkoMachine::CrownFinishStage(double Y)
{
    if(Y<LongRun::FinishBelts) return TEXT("之字弯");
    if(Y<LongRun::FinishArms) return TEXT("对向传送带");
    if(Y<LongRun::SpringPortalSection) return TEXT("转臂关");
    if(Y<LongRun::FinishApron) return TEXT("下吹风扇强簧传送槽");
    return TEXT("终点线");
}
FVector APachinkoMachine::RacePoint(double X,double Y,double Depth){return Board(X,Y,Depth);}
int32 APachinkoMachine::RaceTerrain(double Y){return LongRun::Cells[CellAt(Y)].Surf;}
int32 APachinkoMachine::RaceLayer(const FVector& World) const
{
    const double Y=Coordinate(World).Y;
    if(Y<LongRun::Crux+25 || Y>=LongRun::GoalY || CruxBodies.Num()<3) return INDEX_NONE;
    for(int32 I=0;I<3;++I)
        if(Y<Coordinate(CruxBodies[I]->GetComponentLocation()).Y+41.) return I;
    return INDEX_NONE;
}
FVector APachinkoMachine::RacePort(int32 Layer,bool bSide) const
{
    if(!CruxBodies.IsValidIndex(Layer)) return FVector::ZeroVector;
    const double A=(BlueSlot+CrownSlotWidth*.5)*CrownSectorAngle;
    const FVector Local=bSide?FVector(69.*FMath::Cos(A),69.*FMath::Sin(A),17.):FVector(Layer==3?0.:CrownCenterOffset,0.,1.);
    return CruxBodies[Layer]->GetComponentTransform().TransformPosition(Local);
}
EBogCrownPort APachinkoMachine::CrossCrownPort(const FVector& From,const FVector& To,double& Fraction) const
{
    if(!CruxBodies.IsValidIndex(CrownChoiceDisk)) return EBogCrownPort::None;
    const FTransform& Disk=CruxBodies[CrownChoiceDisk]->GetComponentTransform();
    // Sample both ends in the disk's frame for their respective physics ticks.
    const FVector A=PreviousCrownDisk.InverseTransformPosition(From);
    const FVector B=Disk.InverseTransformPosition(To);
    if(A.Z<B.Z || A.Z<0. || B.Z>(CrownSlotOuter-CrownCenterRadius)*CrownSlope)
        return EBogCrownPort::None;

    EBogCrownPort Port=EBogCrownPort::None;
    Fraction=1.;
    if(A.Z>=0. && B.Z<0.){
        const double T=A.Z/(A.Z-B.Z);
        const FVector At=FMath::Lerp(A,B,T)-FVector(CrownCenterOffset,0.,0.);
        if(At.SizeSquared2D()<=FMath::Square(CrownCenterRadius)){
            Port=EBogCrownPort::Center;
            Fraction=T;
        }
    }

    // Each opening takes the place of three sloped quads in the disk mesh.
    const double HalfStep=CrownSectorAngle*.5;
    const double CosHalf=FMath::Cos(HalfStep);
    const double TanHalf=FMath::Tan(HalfStep);
    for(int32 Start:{BlueSlot,GoldSlot}){
        for(int32 Sector=Start;Sector<Start+CrownSlotWidth;++Sector){
            const double Angle=(Sector+.5)*CrownSectorAngle;
            const FVector Radial(FMath::Cos(Angle),FMath::Sin(Angle),0.);
            const FVector Tangent(-Radial.Y,Radial.X,0.);
            const auto HeightOverSlot=[&](const FVector& P){
                return P.Z-(P.Dot(Radial)/CosHalf-CrownCenterRadius)*CrownSlope;
            };
            const double H0=HeightOverSlot(A), H1=HeightOverSlot(B);
            if(H0<0. || H1>=0.) continue;
            const double T=H0/(H0-H1);
            const FVector At=FMath::Lerp(A,B,T);
            const double R=At.Dot(Radial);
            if(T<=Fraction && R>=CrownSlotInner*CosHalf && R<=CrownSlotOuter*CosHalf &&
                FMath::Abs(At.Dot(Tangent))<=R*TanHalf){
                Port=Start==GoldSlot?EBogCrownPort::Gold:EBogCrownPort::Blue;
                Fraction=T;
            }
        }
    }
    return Port;
}

bool APachinkoMachine::CrownNudgeTarget(const FVector& World,FVector& Target) const
{
    if(!CruxBodies.IsValidIndex(CrownChoiceDisk)) return false;
    const FTransform& Disk=CruxBodies[CrownChoiceDisk]->GetComponentTransform();
    const FVector Local=Disk.InverseTransformPosition(World);
    if(Local.Z<5. || Local.Z>77.) return false;

    constexpr double LeadTime=.28;
    const double SlowTime=SkillDisk==CrownChoiceDisk?FMath::Clamp(SkillDiskUntil-MotorTime,0.,LeadTime):0.;
    const double Angle=(GoldSlot+CrownSlotWidth*.5)*CrownSectorAngle+CrownRates[CrownChoiceDisk]*(LeadTime-SlowTime*.65);
    const double Radius=(CrownSlotInner+CrownSlotOuter)*.5;
    const FVector Aim(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),(Radius-CrownCenterRadius)*CrownSlope);
    Target=Disk.TransformPosition(Aim);
    return FVector::DistSquared2D(Aim,Local)<=FMath::Square(115.);
}
int32 APachinkoMachine::CrownObstacleTier(const UPrimitiveComponent* Part) const
{
    for(int32 Tier=0;Tier<UE_ARRAY_COUNT(CrownObstacles);++Tier)
        if(CrownObstacles[Tier]==Part) return Tier;
    return INDEX_NONE;
}

FVector APachinkoMachine::RaceSidePort(int32 Layer,const FVector& From) const
{
    const FVector A=RacePort(Layer,true);
    if(!CruxBodies.IsValidIndex(Layer)) return A;
    const auto Transform=CruxBodies[Layer]->GetComponentTransform();
    FVector B=Transform.InverseTransformPosition(A); B.X=-B.X; B.Y=-B.Y;
    B=Transform.TransformPosition(B);
    return FVector::DistSquared(A,From)<FVector::DistSquared(B,From)?A:B;
}
int32 APachinkoMachine::RaceFeatureId(UPrimitiveComponent* Part) const
{
    if(const int32* Id=RefIDs.Find(Part)) return *Id;
    return INDEX_NONE;
}
bool APachinkoMachine::NearRaceFeature(const FVector& World,EBogRaceFeature Kind,double Distance,FVector& Point,int32& Id) const
{
    const FVector P=Coordinate(World);
    const FVector2D Pos=CourseVector({P.X,P.Y});
    const double Radius=Distance/Unit;
    double Best=Radius*Radius;
    Id=INDEX_NONE;
    for(int32 I=0;I<CourseParts().Num();++I)
    {
        const auto& O=CourseParts()[I];
        if(FMath::Abs(O.Y-P.Y)>Radius+O.L*.52+FMath::Abs(O.AY)+28.) continue;
        const double Slope=FMath::Abs(FMath::Sin(O.A));
        bool bMatch=false;
        switch(Kind)
        {
            case EBogRaceFeature::Peg: bMatch=O.Pin!=0; break;
            case EBogRaceFeature::Arm: bMatch=O.Motion!=0 && O.Pin==0; break;
            case EBogRaceFeature::Belt: bMatch=O.Style==8; break;
            case EBogRaceFeature::Ramp: bMatch=O.Pin==0 && O.Motion==0 && O.Style!=7 && Slope>.13 && Slope<.96; break;
            case EBogRaceFeature::Gate: bMatch=O.Pin==0 && O.Style!=7 && (O.Style==11 || (O.L<135. && Slope>.25)); break;
        }
        if(!bMatch) continue;
        const auto PoseNow=Pose(O,RaceArmTime(I));
        const FVector2D Axis=PoseNow.AxisInBoardUnits(),Center=CourseVector(PoseNow.C);
        const double Along=O.Pin?0.:FMath::Clamp((Pos-Center).Dot(Axis)/Axis.SizeSquared(),-O.L*.5,O.L*.5);
        const FVector2D Closest=Center+Axis*Along;
        const double D=(Closest-Pos).SizeSquared();
        if(D>=Best) continue;
        Best=D; Id=I; Point=RacePoint(Closest.X/WidthScale,Closest.Y,Clearance*.53);
    }
    return Id!=INDEX_NONE;
}
bool APachinkoMachine::SkillWind(const FVector& World,double Margin,int32& Id,FVector& Point,FVector& Wind) const
{
    Id=INDEX_NONE;
    for(int I=0;I<UE_ARRAY_COUNT(LongRun::Winds);++I){
        const auto& W=LongRun::Winds[I];
        const FBogWindField Field=BoardWind({W.X,W.Y},FMath::RadiansToDegrees(W.A),Clearance*.5);
        if(!Field.Contains(World,Margin)) continue;
        Id=I;Point=Field.Origin;Wind=Field.Direction;return true;
    }
    return false;
}
bool APachinkoMachine::SkillOverloadPoint(const FVector& World,double Radius,int32& Id,FVector& Point) const
{
    const FVector P=Coordinate(World);
    Id=INDEX_NONE; double Best=FMath::Square(Radius);
    for(int I=0;I<CourseParts().Num();++I){
        const auto& O=CourseParts()[I]; if((!O.Motion && O.Kick<=0.) || FMath::Abs(O.Y-P.Y)>Radius/Unit+O.L+FMath::Abs(O.AY)+30.) continue;
        const auto PoseNow=Pose(O,RaceArmTime(I));
        const FVector2D Axis=PoseNow.AxisInBoardUnits(),D=CourseVector(FVector2D(P.X,P.Y)-PoseNow.C);
        const auto Near=CourseVector(PoseNow.C)+Axis*FMath::Clamp(D.Dot(Axis)/Axis.SizeSquared(),-O.L*.5,O.L*.5);
        const FVector Q=RacePoint(Near.X/WidthScale,Near.Y,Clearance*.5);
        const double Dist=FVector::DistSquared(Q,World);
        if(Dist<Best){Best=Dist;Id=I;Point=Q;}
    }
    return Id!=INDEX_NONE;
}
bool APachinkoMachine::SkillFork(const FVector& World,FVector& Left,FVector& Right) const
{
    const FVector P=Coordinate(World);
    // The braided river has two open lanes around the centre bank.
    const double Entry=LongRun::BraidedRiverStart+55.;
    if(P.Y<Entry-190. || P.Y>LongRun::BraidedRiverEnd-125. || FMath::Abs(P.X-300.)>255.) return false;
    const double Y=FMath::Clamp(P.Y+70.,Entry,LongRun::BraidedRiverEnd-45.);
    Left=RacePoint(155.,Y,Clearance*.5); Right=RacePoint(445.,Y,Clearance*.5);return true;
}
FVector APachinkoMachine::SkillFixturePoint(int32 Card) const
{
    if(Card==6) return RacePoint(205.,LongRun::GoalY-230.,Clearance*.5);
    if(Card==7 || Card==22) return RacePoint(LongRun::Winds[0].X,LongRun::Winds[0].Y,Clearance*.5);
    if(Card==18 || Card==19 || Card==25 || Card==27) return RacePoint(155.,LongRun::BraidedRiverStart+60.,Clearance*.5);
    if(Card==26 || Card==30) return RacePort(2,false)+FVector::UpVector*30.;
    if(Card==28) for(int I=0;I<CourseParts().Num();++I){
        const auto& O=CourseParts()[I];
        if(O.Motion) {const auto N=Pose(O,RaceArmTime(I));return RacePoint(N.C.X,N.C.Y-60.,Clearance*.5);}
    }
    return RacePoint(300.,660.,Clearance*.5);
}
void APachinkoMachine::SetSkillWind(int32 Id,double Seconds){SkillVent=Id;SkillVentUntil=MotorTime+Seconds;}
void APachinkoMachine::SetSkillOverload(int32 Id,double Seconds){SkillMechanism=Id;SkillOverloadUntil=MotorTime+Seconds;}
void APachinkoMachine::SetSkillDiskSlow(int32 Layer,double Seconds){SkillDisk=Layer;SkillDiskUntil=MotorTime+Seconds;}
void APachinkoMachine::SetSkillRoute(int32 Side,double Seconds){SkillRoute=Side;SkillRouteUntil=MotorTime+Seconds;}
void APachinkoMachine::ClearSkillMechanisms(){SkillVent=SkillMechanism=SkillDisk=INDEX_NONE;SkillVentUntil=SkillOverloadUntil=SkillDiskUntil=SkillRouteUntil=0.;SkillRoute=0;}
void APachinkoMachine::SlowRaceDisk(double Seconds){RogueDiskUntil=MotorTime+Seconds;}
void APachinkoMachine::BoostRaceArm(int32 Id,double Seconds){RogueArm=Id;RogueArmUntil=MotorTime+Seconds;}
double APachinkoMachine::RaceArmTime(int32 Id) const
{
    return MotorTime+RogueArmLag.FindRef(Id)+SkillArmOffset.FindRef(Id);
}
void APachinkoMachine::MakeBoard()
{
    const double h=LongRun::Crux-24;
    for(int i=0;i<2;++i){
        auto* wall=MakeMachineComponent<UBoxComponent>(*this,nullptr,Board(300,h*.5,i?Clearance+1.5:-1.5),PanelQ);
        wall->SetBoxExtent({1.5,AcrossUnit*326,Unit*(h*.5+30)});Collider(wall,Contacts[4]);
    }
    // Keep the authored rail faces and cover the whole cassette with two solid walls.
    constexpr double FirstRailY=-18.;
    const double LastRailY=LongRun::Crux;
    for(double X:{LongRun::FinishLeft,LongRun::FinishRight}){
        auto* Rail=MakeMachineComponent<UBoxComponent>(*this,nullptr,
            Board(X,(FirstRailY+LastRailY)*.5,Clearance*.5),PanelQ);
        Rail->SetBoxExtent({Clearance*.5+.6,6.*Unit,(LastRailY-FirstRailY)*Unit*.5});
        Collider(Rail,Contacts[2]);
    }
    auto panel=[&](double x,double y,double z,double thick,double width,double height,FLinearColor col,UMaterialInterface* mat){
        return Box(*this,Board(x,y,z),{thick,width*AcrossUnit,height*Unit},col,mat,false,PanelQ);};
    bBench=FParse::Param(FCommandLine::Get(),TEXT("SlopeBench"));FloorBins.SetNum(int(LongRun::H/256)+2); TMap<FIntPoint,UPhysicalMaterial*> mats;
    // Collision and rendering share the course coordinates for the full cabinet.
    for(int i=0;i<CourseParts().Num();++i)
    {
        const auto& o=CourseParts()[i];
        if(o.Style==7 && (o.X==LongRun::FinishLeft || o.X==LongRun::FinishRight)) continue;
        auto pose=Pose(o,0); auto* u=o.Pin?
            MakePin(pose.C.X,pose.C.Y,o.R,Gold,(o.Style==1||o.Style==13)?1:0,(o.Style==1||o.Style==13)):
            MakeBlade(pose.C.X,pose.C.Y,o.L*pose.LengthScale,o.R,pose.A,Brass,o.Style==9?5:o.Style==10?3:o.Style==3||o.Style==5?0:2);
        if(o.Style!=7){
            FIntPoint key(FMath::RoundToInt(o.E*1000),FMath::RoundToInt(o.Fr*1000));
            UPhysicalMaterial*& pm=mats.FindOrAdd(key);if(!pm){pm=NewObject<UPhysicalMaterial>(this);pm->Friction=FMath::Clamp(o.Fr*.19,0.,.85);pm->Restitution=o.E;
                pm->bOverrideRestitutionCombineMode=true;pm->RestitutionCombineMode=EFrictionCombineMode::Multiply;
                if(o.Fr==0){pm->bOverrideFrictionCombineMode=true;pm->FrictionCombineMode=EFrictionCombineMode::Min;}
                Contacts.Add(pm);}
            TArray<USceneComponent*> kids;u->GetChildrenComponents(true,kids);
            for(auto* k:kids)if(auto* c=Cast<UPrimitiveComponent>(k)){
                RefIDs.Add(c,i);
                c->SetPhysMaterialOverride(pm);
                if(o.Kind==EdgeGuideKind) c->ComponentTags.Insert(TEXT("EdgeGuide"),0);
            }
        }
        if(!o.Motion&&!o.Pin&&o.Style!=7){int lo=FMath::Clamp(int((o.Y-o.L*.5-28)/256),0,FloorBins.Num()-1),hi=FMath::Clamp(int((o.Y+o.L*.5+28)/256),0,FloorBins.Num()-1);
            for(int bin=lo;bin<=hi;bin++)FloorBins[bin].Add(i);}
        if(o.Style==11){for(int lid=0;lid<2;lid++)if(i==LongRun::Returns[lid].Id){Lids[lid]=u;EnableLid(lid,false);}}
        if(o.Style==8)BeltIds.Add(i);if(o.Style==11)LidPivot=u;if(o.Style==12)RatPivot=u;
        if(o.Style==13){TArray<USceneComponent*> kids;u->GetChildrenComponents(true,kids);for(auto* k:kids)k->ComponentTags.Insert(TEXT("CopperDrum"),0);}
        if(o.Motion)Movers.Add({u,i,bool(o.Pin)});
    }
    if(RatPivot){TArray<USceneComponent*> kids;RatPivot->GetChildrenComponents(true,kids);for(auto* k:kids)k->ComponentTags.Insert(TEXT("PawlTongue"),0);}
    BuildCrux();BuildCrownRunout();UpdateSwitches();
    StartGate=MakeBlade(300,60.0+BallRadius/Unit+4,520,2.,0,Ivory,2);
    const auto slot=[&](double y,double x,int mask,const TCHAR* label){
        const int32 cell=CellAt(y);
        int best=0;double largest=-1;
        // Select an install pocket clear of fixed surfaces, rather than stacking a prop over a peg.
        for(int dx=-2;dx<=2;++dx){double testX=FMath::Clamp(x+dx*27.,46.,554.);double score=1.e8;
            for(const auto& o:CourseParts()){if(FMath::Abs(o.Y-y)>500 || o.Style>=6)continue;
                auto pose=Pose(o,0);FVector2D v(FMath::Cos(pose.A),FMath::Sin(pose.A)),diff=FVector2D(testX,y)-pose.C;
                double len=o.Pin?0:FMath::Clamp(FVector2D::DotProduct(diff,v),-o.L*pose.LengthScale*.5,o.L*pose.LengthScale*.5);
                score=FMath::Min(score,(diff-v*len).Size()-o.R);}
            if(!ClearsCourseWalls({testX,y},{testX,y},27.)) continue;
            if(score>largest){largest=score;best=dx;}}
        if(mask!=194)x=FMath::Clamp(x+best*27.,46.,554.);
        FBogSlot s;s.Center=Board(x,y,Clearance*.5);s.Forward=Down;s.Right=Across;s.Stage=LongRun::Cells[cell].Act;s.Key=Slots.Num();s.Mask=mask;s.Label=label;
        Slots.Add(s);SlotCoords.Add({x,y});Props.Add(nullptr);Kinds.Add(EBogProp::Empty);Angles.Add(0);LastStroke.Add(-100);NextAllowed.Add(0);
        SlotMarkers.Add(panel(x,y,-.15,.65,30,18,Teal,Lamps));
    };
    using LongRun::CourseY;
    slot(CourseY(FMath::Lerp(523.2002032362,1062.047235232,.32)),280,316,TEXT("ORBIT CORE"));
    slot(CourseY(FMath::Lerp(2890.861221094,3250.861221094,.64)),300,194,TEXT("FIRST CUP"));
    slot(CourseY(FMath::Lerp(7087.641886272,7447.641886272,.69)),300,194,TEXT("BAMBOO CUP"));
    slot(FMath::Lerp(LongRun::BraidedRiverStart,LongRun::BraidedRiverEnd,.21),354,318,TEXT("BRAIDED FORK"));
    slot(CourseY(FMath::Lerp(8686.148534393,9891.108624463,.56)),307,318,TEXT("WINDMILL"));
    slot(CourseY(FMath::Lerp(10341.10862446,10892.58090622,.51)),290,194,TEXT("THUNDER ORBIT"));
    slot(CourseY(FMath::Lerp(10892.58090622,12090.81617605,.55)),290,318,TEXT("CANYON BANK"));
    slot(CourseY(FMath::Lerp(3250.861221094,3982.603356196,.53)),306,510,TEXT("BELT YARD"));
    slot(CourseY(6765.),292,318,TEXT("RETURN BELTS"));
    slot(LongRun::SpringGardenStart+432.,173,316,TEXT("SPRING GARDEN"));
    slot(LongRun::WindTerracesStart+446.,404,318,TEXT("WIND TERRACES"));
    slot(LongRun::CascadeStart+616.,212,316,TEXT("ICE TERRACES"));
    slot(LongRun::ApproachStart+540.,368,318,TEXT("CROWN APPROACH"));
    slot(LongRun::FinishCourse+790.,265,316,TEXT("FINAL SWITCHBACKS"));
    const TCHAR* shapes[]={TEXT("Cylinder"),TEXT("Cylinder"),TEXT("Cylinder"),TEXT("Cube"),TEXT("Cube"),TEXT("Cube"),TEXT("Cube"),TEXT("Cube"),TEXT("Cube"),TEXT("Cube"),TEXT("Cube"),TEXT("Cube"),TEXT("Cube"),TEXT("Cube")};
    const FLinearColor colors[]={Gold,Mint,Teal,FLinearColor(.58f,.33f,.09f),Ruby,Signals[4],Ivory,Enamels[1],Enamels[2],Enamels[3],Enamels[4],Dark,Gold,Signals[2]};
    for(int i=0;i<UE_ARRAY_COUNT(shapes)+7;++i){
        auto* m=MakeMachineComponent<UInstancedStaticMeshComponent>(*this,nullptr,FVector::ZeroVector);
        m->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*(FString(TEXT("/Engine/BasicShapes/"))+(i<14?shapes[i]:TEXT("Cube"))+TEXT(".")+(i<14?shapes[i]:TEXT("Cube")))));
        const FLinearColor shades[]={FLinearColor(.27,.32,.36),FLinearColor(.20,.66,.84),FLinearColor(.40,.27,.11),FLinearColor(.72,.53,.24),FLinearColor(.10,.38,.55),FLinearColor(.61,.21,.48),FLinearColor(.32,.30,.45)};
        m->SetMaterial(0,Tint(m,(i==1||i==4||i==5||i==6||i==12||i==13)?Lamps.Get():Metal.Get(),i<14?colors[i]:shades[i-14]));
        m->SetCollisionEnabled(ECollisionEnabled::NoCollision);m->SetGenerateOverlapEvents(false);
        m->SetCastShadow(i<7);Gfx.Add(m);
    }
    const FLinearColor CourseColors[]={RailSteel,Nickel,AgedBronze,Gunmetal,BeltRubber,BeltTread,
        FLinearColor(.012f,.026f,.051f),FLinearColor(.047f,.024f,.028f)};
    static_assert(UE_ARRAY_COUNT(CourseColors)==CourseDrawCount-RailTubes);
    for(int32 Group=RailTubes;Group<CourseDrawCount;++Group){
        auto* Mesh=MakeMachineComponent<UInstancedStaticMeshComponent>(*this,nullptr,FVector::ZeroVector);
        const TCHAR* Path=Group<RailBrackets?TEXT("/Engine/BasicShapes/Cylinder.Cylinder"):TEXT("/Engine/BasicShapes/Cube.Cube");
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Path));
        Mesh->SetMaterial(0,Tint(Mesh,Metal,CourseColors[Group-RailTubes]));
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(Group==RailTubes || Group==BeltSurface);
        Gfx.Add(Mesh);
    }
    BuildLand();
    for(const auto& Wind:LongRun::Winds)
        AttachBoardWindRange(*this,*GetRootComponent(),BoardWind({Wind.X,Wind.Y},FMath::RadiansToDegrees(Wind.A),1.6));
    DriveDisks();
    StaticInstanceCounts.SetNum(Gfx.Num());
    UpdateCourseVisuals(true);
    UpdateCourseVisuals(false);
}

void APachinkoMachine::UpdateCourseVisuals(bool bBuildStatic)
{
    if(Gfx.IsEmpty()||GUsingNullRHI)return;
    TArray<FTransform> list[CourseDrawCount];
    const FQuat pinQ=FRotationMatrix::MakeFromZ(Face).ToQuat();
    auto tr=[&](int group,FVector loc,FQuat q,FVector scale){list[group].Emplace(q,loc,scale);};
    auto point=[](const FVector2D& p,double d){return Board(p.X,p.Y,d);};
    auto blade=[&](FVector2D c,double len,double r,double a,int g,double d=Clearance*.5)
    {
        const FQuat rot=BladeAngle(a);
        const double l=len*Unit*BladeVector(a).Size();
        tr(g,point(c,d),rot,{(Clearance+.6)/100,2*r*Unit/100,l/100});
        if(g<14)tr(6,point(c,Clearance+1.0),rot,{.009,.43*r*Unit/100,l*.94/100});
        if(g==15 || g==20)
            tr(6,point(c,Clearance+.75),rot,{.008,.32*r*Unit/100,l*.96/100});
    };
    const auto tube=[&](int32 Group,FVector2D A,FVector2D B,double Depth,double Radius){
        const FVector Start=point(A,Depth),End=point(B,Depth);
        const FVector Axis=End-Start;
        tr(Group,(Start+End)*.5,FRotationMatrix::MakeFromZ(Axis).ToQuat(),{Radius*.02,Radius*.02,Axis.Size()*.01});
    };
    const auto hub=[&](FVector2D Center,double Radius,double Depth,double Length,int32 Group){
        tr(Group,point(Center,Depth),pinQ,{Radius*.02,Radius*.02,Length*.01});
    };
    const auto finishPart=[&](const LongRun::Obstacle& Part,const FEndPose& PoseAt){
        const FVector2D Center=PoseAt.C, Axis(FMath::Cos(PoseAt.A),FMath::Sin(PoseAt.A));
        const double Half=Part.L*PoseAt.LengthScale*.5;
        const FVector2D A=Center-Axis*Half,B=Center+Axis*Half;
        if(Part.Pin){
            hub(Center,Part.R*Unit,8.,18.,RailTubes);
            hub(Center,Part.R*Unit*.92,17.5,3.1,RailFittings);
            hub(Center,Part.R*Unit*.56,19.45,1.9,RailBushings);
            return;
        }
        if(Part.Style==8){
            const double BeltDepth=Clearance*.5;
            blade(Center,Part.L,Part.R,PoseAt.A,BeltSurface,BeltDepth);
            for(double Depth:{2.3,17.}){
                tube(RailTubes,A,B,Depth,Part.R*Unit*.72);
                tube(RailFittings,A+Axis*9.,B-Axis*9.,Depth+1.9,.55);
            }
            const auto Id=int32(&Part-CourseParts().GetData());
            const double Pitch=22., Shift=FMath::Fmod(MotorTime*BeltSpeed(Id)/Unit,Pitch);
            for(double H=-Half+Pitch+Shift;H<Half-7.;H+=Pitch)
                blade(Center+Axis*H,3.4,Part.R+.45,PoseAt.A,BeltCleats,BeltDepth);
            for(const FVector2D& End:{A,B}){
                hub(End,Part.R*Unit*1.18,9.5,20.,RailBushings);
                hub(End,2.65,21.0,3.0,RailFittings);
            }
            return;
        }
        const double Radius=Part.R*Unit;
        for(double Depth:{4.5,14.7}){
            tube(RailTubes,A,B,Depth,Radius);
            for(double Side:{-1.,1.}){
                const double End=Side*(Half-4.);
                tube(RailFittings,Center+Axis*(End-4.),Center+Axis*(End+4.),Depth,Radius+.7);
            }
        }
        if(!Part.Motion){
            for(double H=-Half+22.;H<Half-10.;H+=125.){
                const FVector2D Mount=Center+Axis*H;
                tr(RailBrackets,point(Mount,2.),BladeAngle(PoseAt.A),{.08,.085,.095});
                hub(Mount,Radius+.25,7.7,18.,RailBushings);
                hub(Mount,1.55,17.6,2.1,RailFittings);
            }
        }
    };
    auto pin=[&](FVector2D c,double r,bool big){
        tr(big?2:0,point(c,Clearance*.5),pinQ,{r*Unit*.02,r*Unit*.02,(Clearance+1.)*.01});
        tr(big?1:0,point(c,Clearance+.88),pinQ,{r*Unit*.018,r*Unit*.018,.009});
        tr(big?2:6,point(c,Clearance+1.48),pinQ,{r*Unit*.010,r*Unit*.010,.008});
    };
    if(bBuildStatic){
        for(int32 I=0;I<CellCount();++I){
            const double Lo=CellStart(I),Hi=CellStart(I+1);
            const bool bCrownBay=Lo>=LongRun::Crux && Lo<LongRun::Runout;
            const double Depth=Lo>=LongRun::FinishCourse?-5.:bCrownBay?-260.:-1.;
            const auto& Cell=LongRun::Cells[I];
            const int32 Backdrop=Cell.Surf==1?IceBacking:Cell.Surf==6?GravelBacking:7+(I%4);
            tr(Backdrop,Board(300.,(Lo+Hi)*.5,Depth),PanelQ,{.009,596*AcrossUnit*.01,(Hi-Lo)*Unit*.01});
            if(bCrownBay)continue;
            if(Cell.bExtended){
                for(int32 Side:{-1,1}){
                    const double X=300.+Side*273.;
                    tr(11,Board(X,(Lo+Hi)*.5,-.44),PanelQ,{.006,.14,(Hi-Lo-55.)*Unit*.01});
                    for(double Y=Lo+113.;Y<Hi-45.;Y+=147.){
                        tr(12,Board(X,Y,-.37),PanelQ,{.008,.10,.085});
                        tr(12,Board(X-Side*11.,Y+12.,-.37),PanelQ,{.008,.035,.048});
                    }
                }
            }
            tr(12,Board(300.,Lo,-.43),PanelQ,{.006,590*AcrossUnit*.01,.008});
            const double X=I%2?469.:130.;
            const FString Caption=FString::Printf(TEXT("%02d   /   %s"),I+1,CellName(I));
            Label(*this,Board(X,Lo+24.,.2),*Caption,3.7,FColor(240,213,156));
            tr(11,Board(X,Lo+24.,-.39),PanelQ,{.006,.73,.071});
            for(int32 J=0;J<4;++J)
                for(int32 Side:{-1,1})
                    tr(12,Board(300.+Side*278.,Lo+14.+J*8.,-.42),PanelQ,{.01,J%2?.04:.07,.007});
        }
        for(int32 Side:{-1,1})
            blade({300.+Side*296.,LongRun::Crux*.5},LongRun::Crux,4.,UE_HALF_PI,3);
        for(double X:{LongRun::FinishLeft,LongRun::FinishRight}){
            tube(RailTubes,{X,LongRun::FinishCourse},{X,LongRun::H},12.5,2.4);
            for(double Y=LongRun::FinishCourse;Y+5.<=LongRun::H;Y+=177.){
                tube(RailFittings,{X,Y-5.},{X,Y+5.},12.5,3.15);
                hub({X,Y},2.4,5.,14.,RailBushings);
            }
        }
        for(const auto& Part:CourseParts()){
            if(!HasFixedBladePivot(Part)) continue;
            const FVector2D Pivot(Part.PX,Part.PY);
            hub(Pivot,8.,2.5,6.,RailBushings);
            hub(Pivot,4.3,10.,20.,RailTubes);
            hub(Pivot,5.4,20.2,3.2,RailFittings);
        }
    }
    for(const auto& o:CourseParts()){
        const bool bAnimated=o.Motion || o.Style==8 || o.Style==11 || o.Style==12;
        if(o.Style==7 || bAnimated==bBuildStatic)continue;
        const auto pose=Pose(o,RaceArmTime(int32(&o-CourseParts().GetData())));
        if(o.Y>=LongRun::FinishCourse){
            finishPart(o,pose);
        }else if(o.Style==8){
            blade(pose.C,o.L,o.R+2,pose.A,3);FVector2D v(FMath::Cos(pose.A),FMath::Sin(pose.A));
            double speed=BeltSpeed(int(&o-CourseParts().GetData()));double shift=FMath::Fmod(MotorTime*speed/Unit,30.);
            if(shift<0)shift+=30.;for(double h=-o.L*.5+shift;h<o.L*.5-4;h+=30.)blade(pose.C+v*h,8.,1.9,pose.A-.60,4,Clearance+.8);
            for(int side:{-1,1})pin(pose.C+v*(side*(o.L*.5-4)),7,true);
        }else if(o.Style==11){if(Closed[LongRun::Returns[0].Id==int(&o-CourseParts().GetData())?0:1])blade(pose.C,o.L,5,pose.A,12);else{pin(pose.C+FVector2D(30,7),4,true);}}
        else if(o.Style==12){blade(pose.C,o.L,o.R+1,RatSign*.40,5);pin(pose.C,6,true);}
        else if(o.Style==9||o.Style==10)blade(pose.C,o.L,o.R,pose.A,o.Style==9?4:13);
        else if(o.Pin)pin(pose.C,o.R,o.Style==1||o.Style==13);
        else if(o.Surf || o.Kind==2||o.Kind==3||o.Kind==5||o.Kind==4)blade(pose.C,o.L*pose.LengthScale,o.R,pose.A,14+o.Surf);
        else blade(pose.C,o.L*pose.LengthScale,o.R,pose.A,o.Style==6?6:o.Style==5||o.Style==4?5:o.Style==3?4:3);
    }
    if(!bBuildStatic)for(int i=0;i<Props.Num();++i){
        if(!Props[i])continue;
        const auto pos=SlotCoords[i];
        const auto k=Kinds[i];
        const double a=FMath::DegreesToRadians(double(Angles[i]));
        if(k==EBogProp::Brake||k==EBogProp::Hop)pin(pos,k==EBogProp::Hop?22:20,k==EBogProp::Hop);
        if(k==EBogProp::Guide)blade(pos,92,5,a,13);
        if(k==EBogProp::Bumper||k==EBogProp::Cushion){int n=k==EBogProp::Bumper?3:4;double start=a+(n==3?-UE_HALF_PI:UE_PI/4);for(int j=0;j<n;++j){
            double b=start+UE_TWO_PI*j/n,e=b+UE_TWO_PI/n;FVector2D u(FMath::Cos(b),FMath::Sin(b)),v(FMath::Cos(e),FMath::Sin(e)),edge=(v-u)*26.;blade(pos+(u+v)*13.,edge.Size(),4,FMath::Atan2(edge.Y,edge.X),13);}}
        if((k==EBogProp::Phase||k==EBogProp::Trigger)&&!(UsedItems&(1<<i))){pin(pos,14,true);blade(pos,23,2.,k==EBogProp::Phase?-.8:.8,13,Clearance+2.);}
    }
    if(!bBuildStatic && !bRunning)
        blade({300.,60.0+BallRadius/Unit+4.},520.,2.,0.,6);
    for(int32 I=0;I<Gfx.Num();++I){
        auto* Mesh=Gfx[I].Get();
        if(bBuildStatic){
            StaticInstanceCounts[I]=list[I].Num();
            Mesh->AddInstances(list[I],false,false,false);
            continue;
        }
        const int32 First=StaticInstanceCounts[I];
        const int32 Count=Mesh->GetInstanceCount()-First;
        const int32 Used=list[I].Num();
        if(Used>Count){
            TArray<FTransform> Added;
            Added.Append(list[I].GetData()+Count,Used-Count);
            Mesh->AddInstances(Added,false,false,false);
        }
        // Reuse instance slots when a gate, belt cleat or single-use prop disappears.
        while(list[I].Num()<Count)
            list[I].Emplace(FQuat::Identity,Board(300.,0.,-180.),FVector(.00001));
        if(Count>0)
            Mesh->BatchUpdateInstancesTransforms(First,MakeArrayView(list[I].GetData(),Count),false,true,true);
    }
}

void APachinkoMachine::Tick(float dt)
{
    Super::Tick(dt); if(!bRunning)return;
    RogueDiskLag+=FMath::Clamp(RogueDiskUntil-MotorTime,0.,double(dt))*.60;
    if(RogueArm!=INDEX_NONE && MotorTime<RogueArmUntil)
        RogueArmLag.FindOrAdd(RogueArm)+=FMath::Clamp(RogueArmUntil-MotorTime,0.,double(dt))*3.6;
    if(SkillMechanism!=INDEX_NONE && MotorTime<SkillOverloadUntil)
        SkillArmOffset.FindOrAdd(SkillMechanism)+=FMath::Min(SkillOverloadUntil-MotorTime,double(dt))*.5;
    if(SkillDisk>=0 && SkillDisk<4 && MotorTime<SkillDiskUntil)
        SkillDiskLag[SkillDisk]+=FMath::Min(SkillDiskUntil-MotorTime,double(dt))*
            (SkillDisk==2 && MotorTime<RogueDiskUntil?.26:.65);
    MotorTime+=dt;UpdateSwitches();DriveDisks();DriveCrownRunout();Animate();
    UpdateCourseVisuals(false);
}
void APachinkoMachine::Animate()
{
    const FRotator WindRotation(0.,0.,FMath::Fmod(MotorTime*660.,360.));
    for(const auto& Pair:PropWindRotors)
        Pair.Value->SetRelativeRotation(WindRotation);

    for(auto& m:Movers){
        const auto pose=Pose(CourseParts()[m.Id],RaceArmTime(m.Id));
        FVector here=Board(pose.C.X,pose.C.Y,Clearance*.5);
        if(m.Pin)m.Pivot->SetRelativeLocation(here);
        else m.Pivot->SetRelativeLocationAndRotation(here,BladeAngle(pose.A));
    }
}
#if WITH_DEV_AUTOMATION_TESTS
bool APachinkoMachine::AuditArmGeometry() const
{
    int32 Checked=0;
    bool bPassed=true;
    for(const auto& Mover:Movers)
    {
        const auto& Part=CourseParts()[Mover.Id];
        if(!HasFixedBladePivot(Part)) continue;

        ++Checked;
        const FEndPose Rest=Pose(Part,0.);
        const double HalfLength=Part.L*Unit*Rest.AxisInBoardUnits().Size()*.5;
        TArray<USceneComponent*> Pieces;
        Mover.Pivot->GetChildrenComponents(false,Pieces);
        const UBoxComponent* Core=nullptr;
        for(auto* Piece:Pieces)
            if((Core=Cast<UBoxComponent>(Piece))) break;
        bPassed&=Core && FMath::IsNearlyEqual(Core->GetScaledBoxExtent().Z,HalfLength,.002) &&
            Mover.Pivot->GetForwardVector().Dot(Face)>.99999;
        for(double Time:{.17,.48,1.1,2.4})
        {
            const FEndPose Frame=Pose(Part,Time);
            const FQuat Rotation=BladeAngle(Frame.A);
            bPassed&=Frame.C.Equals(Rest.C,UE_SMALL_NUMBER) &&
                FMath::IsNearlyEqual(Part.L*Unit*Frame.AxisInBoardUnits().Size()*.5,HalfLength,.002) &&
                Rotation.GetAxisX().Dot(Face)>.99999 && FMath::Abs(Rotation.GetAxisZ().Dot(Face))<.00001;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("BOARD ARM AUDIT %s pivots=%d"),bPassed && Checked>0?TEXT("PASS"):TEXT("FAIL"),Checked);
    return bPassed && Checked>0;
}
#endif

void APachinkoMachine::SetStartingGate(bool open)
{
    if(!StartGate)return;
    TArray<USceneComponent*> parts; StartGate->GetChildrenComponents(true,parts);
    for(auto* c:parts)if(auto* primitive=Cast<UPrimitiveComponent>(c))
    {if(!Cast<UStaticMeshComponent>(c))primitive->SetCollisionEnabled(open?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryAndPhysics);}
    StartGate->SetVisibility(!open,true);
    if(open&&bBench&&!BenchBalls[0])StartBench();
    if(!open){ClearSkillMechanisms();SkillArmOffset.Reset();for(double& Lag:SkillDiskLag)Lag=0.;MotorTime=0;RogueDiskLag=RogueDiskUntil=RogueArmUntil=0;RogueArm=INDEX_NONE;RogueArmLag.Reset();UsedItems=0;for(auto& z:ZoneTo)z=0;for(int i=0;i<BogRunnerCount;++i){FieldHits[i]=0;CourseWindHits[i].Init(false,Props.Num()-Slots.Num());JetTo[i]=JetAt[i]=GlueTo[i]=0;}for(int k=0;k<2;++k){Closed[k]=false;EnableLid(k,false);}for(int k=0;k<BogRunnerCount;++k){Idle[k]=0;Landed[k]=-5;PrevVel[k]=FVector::ZeroVector;}TriggerAt=-1;LidClosed=Kinds.IsValidIndex(3)&&Kinds[3]==EBogProp::Phase;RatTouch=RatMask=RatPending=0;RatSign=Kinds.IsValidIndex(4)&&Kinds[4]==EBogProp::Trigger?-1:1;
        for(int i=0;i<BogRunnerCount;++i){DrivenMask[i]=0;Locations[i]=FVector::ZeroVector;LastDrum[i]=-20;}ResetCrownRunout();UpdateSwitches();DriveDisks();for(auto& t:LastStroke)t=-100;for(auto& t:NextAllowed)t=0;Animate();}
    bRunning=open;
    SetSlotCursor(ActiveSocket,ShowSockets);
    UpdateCourseVisuals(false);
}
namespace {FVector Tangent2(FVector2D v);}
void APachinkoMachine::FieldItems(UPrimitiveComponent* body,int who,FVector p,double dt)
{
    const double mass=body->GetMass(),rad=RunnerRadius(who)/Unit;
    double slow=GlueTo[who]>MotorTime?.8:0.;
    const FVector World=Board(p.X,p.Y,p.Z);
    // The rotated field can project part of its width onto the downhill axis.
    constexpr double WindSearchDistance=BogWindReach+BogWindHalfWidth*WidthScale;
    for(int i=0;i<Kinds.Num();++i){
        const EBogProp k=Kinds[i];
        const FVector2D d=FVector2D(p.X,p.Y)-SlotCoords[i];
        if(k==EBogProp::Empty || FMath::Abs(d.Y)>(k==EBogProp::Boost?WindSearchDistance:110.))continue;
        if(k==EBogProp::Boost){const FBogWindField Field=BoardWind(SlotCoords[i],Angles[i],Clearance*.5,PropWindFanHalfSize);
            if(Field.Contains(World)){
                body->AddForce(Field.Direction*RunnerStats(who).WindAcceleration()*mass);
                if(i<Slots.Num()){
                    if(!(FieldHits[who]&(1<<i))){FieldHits[who]|=1<<i;UE_LOG(LogTemp,Display,TEXT("REF FIELD runner=%d slot=%d kind=WIND t=%.3f"),who,i,MotorTime);}
                }else if(!CourseWindHits[who][i-Slots.Num()]){
                    CourseWindHits[who][i-Slots.Num()]=true;
                    UE_LOG(LogTemp,Display,TEXT("COURSE WIND runner=%d slot=%d t=%.3f"),who+1,i,MotorTime);
                }
            }}
        if(k==EBogProp::Phase||k==EBogProp::Trigger){
            if(!(UsedItems&(1<<i)) && d.Size()<=rad+18.){UsedItems|=1<<i;FieldHits[who]|=1<<i;
                if(k==EBogProp::Phase)JetAt[who]=MotorTime+.2;
                else{body->AddImpulse(-.8*mass*body->GetPhysicsLinearVelocity());GlueTo[who]=MotorTime+2.;ZoneTo[i]=MotorTime+3.5;}
                UE_LOG(LogTemp,Display,TEXT("REF FIELD runner=%d slot=%d kind=%s t=%.3f"),who,i,k==EBogProp::Phase?TEXT("JET"):TEXT("GLUE"),MotorTime);}
            if(k==EBogProp::Trigger&&MotorTime<ZoneTo[i]&&d.Size()<85.+rad*.3)slow=FMath::Max(slow,.4);}
    }
    if(JetAt[who]>0 && MotorTime>=JetAt[who]){auto v=body->GetPhysicsLinearVelocity();FVector2D dir(FVector::DotProduct(v,Across),FMath::Max(0.,FVector::DotProduct(v,Down)));
        if(v.Size()<40.*Unit||!dir.Normalize())dir={0,1};body->AddImpulse(Tangent2(dir)*(300.*Unit*mass));JetAt[who]=0;JetTo[who]=MotorTime+1.5;}
    if(JetTo[who]>MotorTime)body->AddForce(Down*(-GetWorld()->GetGravityZ()*.35*mass));
    if(slow>0)body->AddForce((-body->GetPhysicsLinearVelocity()*(1.-FMath::Exp(-5.*slow*dt))/dt+Down*(GetWorld()->GetGravityZ()*slow))*mass);
}
void APachinkoMachine::SetCourseProps(int32 Seed)
{
    if(!StartGate || (CoursePropSeed.IsSet() && CoursePropSeed.GetValue()==Seed)) return;
    CoursePropSeed=Seed;
    const int32 FirstSlot=Slots.Num();
    for(int32 Slot=FirstSlot;Slot<Props.Num();++Slot)
        SetPropInSlot(Slot,EBogProp::Empty,0);

    TArray<FObstacleClearance> Blockers;
    for(const auto& Part:CourseParts())
        if(Part.Style!=7) Blockers.Add(ClearanceFor(Part));
    for(int32 I=0;I<FirstSlot;++I){
        const auto Position=SlotCoords[I];
        const FVector Center(Position.X*AcrossUnit,Position.Y*Unit,0.);
        Blockers.Add({Center,Center,92.*AcrossUnit*.5+5.*Unit});
    }

    FRandomStream Picker(Seed^0x542A613);
    constexpr EBogProp SolidKinds[]={EBogProp::Bumper,EBogProp::Cushion,EBogProp::Guide,EBogProp::Hop,EBogProp::Brake};
    TArray<EBogProp,TInlineAllocator<6>> MissingKinds;
    MissingKinds.Append(SolidKinds,UE_ARRAY_COUNT(SolidKinds));
    MissingKinds.Add(EBogProp::Boost);
    constexpr int32 WindAngles[]={45,90,135};
    constexpr int32 GuideAngles[]={45,60,120,135};
    int32 Placed=0,PerAct[UE_ARRAY_COUNT(LongRun::Names)]={};
    for(size_t I=0;I+1<LongRun::Cells.size();++I){
        const auto& Cell=LongRun::Cells[I];
        // The crown discs, runout and portal are enclosed mechanisms with their own clearances.
        if((Cell.Start>=LongRun::Crux && Cell.Start<LongRun::FinishCourse) || Cell.Start>=LongRun::SpringPortalSection) continue;
        const double Start=FMath::Max(Cell.Start,230.),End=LongRun::Cells[I+1].Start;
        const double Span=End-Start;
        if(Span<100.) continue;
        const int32 Count=Cell.Start==LongRun::SpringGardenStart?3:FMath::Clamp(FMath::CeilToInt(Span/500.),1,4);
        const int32 WindRow=Count>=2?Picker.RandRange(0,Count-1):(Picker.RandRange(0,3)==0?0:INDEX_NONE);
        for(int32 Row=0;Row<Count;++Row){
            const double Band=Span/Count;
            const double Margin=FMath::Min(47.,Band*.24);
            const double Low=Start+Row*Band+Margin,High=Start+(Row+1)*Band-Margin;
            const EBogProp Choice=Row==WindRow?EBogProp::Boost:SolidKinds[Picker.RandRange(0,UE_ARRAY_COUNT(SolidKinds)-1)];
            TArray<EBogProp,TInlineAllocator<6>> Candidates=MissingKinds;
            Candidates.AddUnique(Choice);
            Candidates.AddUnique(EBogProp::Brake);
            Candidates.AddUnique(EBogProp::Boost);
            for(EBogProp Kind:Candidates){
                bool bPlaced=false;
                for(int32 Attempt=0;Attempt<72;++Attempt){
                    const double X=Picker.FRandRange(100.,500.),Y=Picker.FRandRange(Low,High);
                    const int32 Angle=Kind==EBogProp::Guide?GuideAngles[Picker.RandRange(0,UE_ARRAY_COUNT(GuideAngles)-1)]:
                        Kind==EBogProp::Boost?WindAngles[Picker.RandRange(0,UE_ARRAY_COUNT(WindAngles)-1)]:0;
                    LongRun::Obstacle Footprint{};
                    Footprint.X=X;
                    Footprint.Y=Y;
                    Footprint.R=Kind==EBogProp::Hop?22.:Kind==EBogProp::Brake?20.:5.;
                    if(Kind==EBogProp::Boost) Footprint.R=PropWindFanHalfSize/Unit;
                    Footprint.L=Kind==EBogProp::Guide?92.:0.;
                    Footprint.A=FMath::DegreesToRadians(double(Angle));
                    // Polygon props extend 26 map units from their anchor, including the wider lateral axis.
                    if(Kind==EBogProp::Bumper || Kind==EBogProp::Cushion) Footprint.R=26.*WidthScale+4.;
                    const auto Shape=ClearanceFor(Footprint);
                    const double PassageWidth=Kind==EBogProp::Boost?12.:28.;
                    auto Visual=Shape;
                    if(Kind==EBogProp::Boost)
                    {
                        const FBogWindField Field=BoardWind({X,Y},Angle,0.,PropWindFanHalfSize);
                        const FVector Tip=Coordinate(FMath::Lerp(Field.Outlet(),Field.End(),.80));
                        Visual.End=CoursePlane({Tip.X,Tip.Y});
                    }
                    if(!ClearsReliefWalls(Visual) || !HasCoursePassage(Shape,Blockers,PassageWidth)) continue;
                    const int32 Slot=FirstSlot+Placed;
                    if(Slot==Props.Num()){
                        Props.Add(nullptr);
                        SlotCoords.Add(FVector2D::ZeroVector);
                        Kinds.Add(EBogProp::Empty);
                        Angles.Add(0);
                        LastStroke.Add(-100.);
                        NextAllowed.Add(0.);
                    }
                    SlotCoords[Slot]={X,Y};
                    SetPropInSlot(Slot,Kind,Angle);
                    Blockers.Add(Shape);
                    MissingKinds.RemoveSingle(Kind);
                    UE_LOG(LogTemp,Verbose,TEXT("COURSE PROP seed=%d act=%d cell=%d kind=%s x=%.1f y=%.1f angle=%d"),
                        Seed,Cell.Act+1,int32(I)+1,BogPropName(Kind),X,Y,Angle);
                    bPlaced=true;
                    ++PerAct[Cell.Act];
                    ++Placed;
                    break;
                }
                if(bPlaced) break;
            }
        }
    }
    for(auto& Hits:CourseWindHits) Hits.Init(false,Props.Num()-FirstSlot);
    int32 CourseWindFanCount=0;
    for(const auto& Pair:PropWindRotors)
        if(Pair.Key>=FirstSlot) ++CourseWindFanCount;
    UE_LOG(LogTemp,Display,TEXT("COURSE PROP LAYOUT seed=%d props=%d acts=%d,%d,%d,%d,%d,%d,%d windFans=%d kinds=%d"),
        Seed,Placed,PerAct[0],PerAct[1],PerAct[2],PerAct[3],PerAct[4],PerAct[5],PerAct[6],CourseWindFanCount,
        int32(UE_ARRAY_COUNT(SolidKinds))+1-MissingKinds.Num());
    for(EBogProp Kind:MissingKinds)
        UE_LOG(LogTemp,Error,TEXT("COURSE PROP MISSING seed=%d kind=%s"),Seed,BogPropName(Kind));
    UpdateCourseVisuals(false);
}

bool APachinkoMachine::ClearsCourseWalls(FVector2D From,FVector2D To,double Radius)
{
    return ClearsReliefWalls({CoursePlane(From),CoursePlane(To),Radius});
}

bool APachinkoMachine::HasOpenPickupApproach(FVector2D Map)
{
    static const TArray<FObstacleClearance> Solid=[]
    {
        TArray<FObstacleClearance> Result;
        for(const auto& Part:CourseParts())
            if(Part.Style!=7 && Part.Style!=11 && !Part.Motion) Result.Add(ClearanceFor(Part));
        return Result;
    }();

    constexpr double MarbleClearance=8.;
    constexpr double ApproachLength=175.,ExitLength=48.;
    const FVector Target=CoursePlane(Map);
    // A pickup must admit a descending approach. A loose pocket under a belt can be empty but unreachable.
    for(double Lateral:{0.,-32.,32.,-52.,52.})
    {
        const FObstacleClearance In{CoursePlane(Map+FVector2D(Lateral,-ApproachLength)),Target,MarbleClearance};
        if(!ClearsReliefWalls(In) || !HasCoursePassage(In,Solid,0.)) continue;
        const FObstacleClearance Out{Target,CoursePlane(Map+FVector2D(-Lateral*ExitLength/ApproachLength,ExitLength)),MarbleClearance};
        if(ClearsReliefWalls(Out) && HasCoursePassage(Out,Solid,0.)) return true;
    }
    return false;
}

bool APachinkoMachine::HasNearbyPropSocket(FVector2D Map,double Distance) const
{
    const FVector2D Scale(AcrossUnit,Unit);
    const double DistanceSquared=FMath::Square(Distance);
    for(int32 I=0;I<SlotCoords.Num();++I)
    {
        if(I>=Slots.Num() && Kinds[I]==EBogProp::Empty) continue;
        if(((SlotCoords[I]-Map)*Scale).SizeSquared()<DistanceSquared) return true;
    }
    return false;
}

void APachinkoMachine::SetProp(int slot,EBogProp k,int angle)
{
    if(!Slots.IsValidIndex(slot))return;
    SetPropInSlot(slot,k,angle);
    if(!bRunning) UpdateCourseVisuals(false);
}

void APachinkoMachine::SetPropInSlot(int32 slot,EBogProp k,int32 angle)
{
    PropWindRotors.Remove(slot);
    if(Props[slot]){TArray<USceneComponent*> kids;Props[slot]->GetChildrenComponents(true,kids);
        for(auto* n:kids){if(auto* p=Cast<UPrimitiveComponent>(n))PropParts.Remove(p);n->DestroyComponent();}Props[slot]->DestroyComponent();Props[slot]=nullptr;}
    Kinds[slot]=k;Angles[slot]=angle;
    if(k==EBogProp::Empty) return;
    auto pos=SlotCoords[slot];auto c=ToolColor[int(k)];double a=FMath::DegreesToRadians(double(angle));
    auto* anchor=MakeMachineComponent<USceneComponent>(*this,nullptr,Board(pos.X,pos.Y,Clearance*.5));Props[slot]=anchor;
    if(k==EBogProp::Boost){
        const FBogWindField Field=BoardWind(pos,angle,1.6,PropWindFanHalfSize);
        const FQuat Mount=FRotationMatrix::MakeFromXZ(Field.Direction,Face).ToQuat();
        anchor->SetRelativeLocationAndRotation(Board(pos.X,pos.Y,Clearance+1.),Mount);
        AttachBoardWindRange(*this,*anchor,Field);
        auto* Housing=AttachTripoItemModel(*this,*anchor,TEXT("WindHousing"),PropWindFanHalfSize,FQuat::Identity,TEXT("Wind"));
        auto* Rotor=AttachTripoItemModel(*this,*anchor,TEXT("WindRotor"),PropWindFanHalfSize,FQuat::Identity);
        if(Housing && Rotor) PropWindRotors.Add(slot,Rotor);
        else UE_LOG(LogTemp,Warning,TEXT("Wind fan model incomplete in prop slot %d"),slot);
        return;
    }
    auto attach=[&](USceneComponent* comp){comp->AttachToComponent(anchor,FAttachmentTransformRules::KeepWorldTransform);
        TArray<USceneComponent*> kids;comp->GetChildrenComponents(true,kids);for(auto* v:kids)if(auto* p=Cast<UPrimitiveComponent>(v)){
            p->SetNotifyRigidBodyCollision(true);PropParts.Add(p,slot);}};
    if(k==EBogProp::Brake||k==EBogProp::Hop)attach(MakePin(pos.X,pos.Y,k==EBogProp::Hop?22:20,c,k==EBogProp::Hop?1:0,k==EBogProp::Hop));
    if(k==EBogProp::Guide)attach(MakeBlade(pos.X,pos.Y,92,5,a,c,2));
    if(k==EBogProp::Bumper||k==EBogProp::Cushion){int n=k==EBogProp::Bumper?3:4;double start=a+(n==3?-UE_HALF_PI:UE_PI/4);
        for(int j=0;j<n;++j){double b=start+UE_TWO_PI*j/n,e=b+UE_TWO_PI/n;FVector2D u(FMath::Cos(b),FMath::Sin(b)),v(FMath::Cos(e),FMath::Sin(e));
            auto mid=pos+(u+v)*13.,edge=(v-u)*26.;attach(MakeBlade(mid.X,mid.Y,edge.Size(),4,FMath::Atan2(edge.Y,edge.X),c,2));}}
}

bool APachinkoMachine::IsProp(UPrimitiveComponent* c,int32& at)const
{
    const int32* Slot=PropParts.Find(c);
    if(!Slot || !Slots.IsValidIndex(*Slot)) return false;
    at=*Slot;
    return true;
}
void APachinkoMachine::Contact(UPrimitiveComponent* c,int runner)
{
    int i;if(!IsProp(c,i)||MotorTime<NextAllowed[i])return;
    if(Kinds[i]==EBogProp::Hop||Kinds[i]==EBogProp::Trigger){LastStroke[i]=MotorTime;NextAllowed[i]=MotorTime+.85;}
}
void APachinkoMachine::SetSlotCursor(int32 active,bool visible)
{
    ActiveSocket=active;
    ShowSockets=visible;
    for(int i=0;i<SlotMarkers.Num();++i){auto* m=SlotMarkers[i].Get();m->SetVisibility(visible&&!bRunning);
        if(auto* mat=Cast<UMaterialInstanceDynamic>(m->GetMaterial(0)))mat->SetVectorParameterValue(TEXT("Tint"),i==active?Ivory:Teal);}
}

void APachinkoMachine::SetGlassVisible(bool bVisible)
{
    if (GlassPanel) GlassPanel->SetVisibility(bVisible,true);
}

namespace
{
FVector CrownDeckPoint(double Radius,double Angle,double InnerRadius,double Slope,double CenterOffset)
{
    const double Bias=CenterOffset*FMath::Clamp((CrownSlotInner-Radius)/(CrownSlotInner-InnerRadius),0.,1.);
    return {Radius*FMath::Cos(Angle)+Bias,Radius*FMath::Sin(Angle),
        (Radius-InnerRadius)*Slope+(Radius>CrownRadius*.99?10.:0.)};
}

// Model each baffle with the same wedge for the render mesh and its Chaos contact.
void AddCrownBaffle(FSurface& Surface,TArray<TArray<FVector>>& Hulls,
    const FVector& From,const FVector& To,const FVector2D& HalfWidths,
    const FVector2D& Heights,const FLinearColor& Color)
{
    const FVector Side=FVector::CrossProduct(FVector::UpVector,To-From).GetSafeNormal();
    const FVector Foot=FVector::DownVector*10.;
    const FVector A=From-Side*HalfWidths.X,B=From+Side*HalfWidths.X;
    const FVector C=To+Side*HalfWidths.Y,D=To-Side*HalfWidths.Y;
    const FVector RiseA=FVector::UpVector*Heights.X,RiseB=FVector::UpVector*Heights.Y;
    const FVector TopA=A+RiseA,TopB=B+RiseA,TopC=C+RiseB,TopD=D+RiseB;
    Surface.Quad(TopA,TopD,TopC,TopB,Color);
    Surface.Quad(A+Foot,TopA,TopB,B+Foot,Color*.55f);
    Surface.Quad(B+Foot,TopB,TopC,C+Foot,Color*.66f);
    Surface.Quad(C+Foot,TopC,TopD,D+Foot,Color*.55f);
    Surface.Quad(D+Foot,TopD,TopA,A+Foot,Color*.66f);
    Hulls.Add({A+Foot,B+Foot,C+Foot,D+Foot,TopA,TopB,TopC,TopD});
}

struct FCrownBaffleSpan
{
    double OuterRadius,OuterSector,InnerRadius,InnerSector;
};

void BuildCrownBaffles(int32 Tier,FSurface& Surface,TArray<TArray<FVector>>& Hulls)
{
    const auto Deck=[](double Radius,double Sector){
        return CrownDeckPoint(Radius,Sector*CrownSectorAngle,CrownCenterRadius,CrownSlope,CrownCenterOffset);
    };
    if(Tier==0){
        // Spiral ramps raise the inward end so the same spin can send balls toward different exits.
        const FCrownBaffleSpan Ramps[]={
            {62.,1.,27.,2.7}, {66.,10.,29.,11.7}, {64.,16.5,26.,18.2},
            {62.,20.2,28.,21.7}, {66.,30.,29.,31.7}, {60.,36.,27.,37.7},
        };
        for(const auto& Ramp:Ramps)
            AddCrownBaffle(Surface,Hulls,Deck(Ramp.OuterRadius,Ramp.OuterSector),
                Deck(Ramp.InnerRadius,Ramp.InnerSector),{7.,4.5},{1.5,5.},FLinearColor(.91f,.28f,.095f));
    }else if(Tier==CrownChoiceDisk){
        // The rails funnel into the open sectors. Stop the bars outside the slot polygons.
        const FCrownBaffleSpan Rails[]={
            {63.,2.,29.,1.7}, {63.,6.9,33.,8.2}, {61.,22.1,31.,20.8}, {62.,26.9,28.,28.2},
        };
        for(int32 I=0;I<UE_ARRAY_COUNT(Rails);++I){
            const auto& Rail=Rails[I];
            AddCrownBaffle(Surface,Hulls,Deck(Rail.OuterRadius,Rail.OuterSector),
                Deck(Rail.InnerRadius,Rail.InnerSector),{2.7,4.},{8.,6.},
                I<2?FLinearColor(.02f,.60f,1.f):FLinearColor(1.f,.58f,.075f));
        }
    }else{
        // These pieces share an eccentric pivot with the center opening and swing across its approach.
        for(int32 I=0;I<3;++I){
            const double Angle=(I+.30)*UE_TWO_PI/3.;
            const FVector Radial(FMath::Cos(Angle),FMath::Sin(Angle),0.);
            const FVector Tangent(-Radial.Y,Radial.X,0.);
            AddCrownBaffle(Surface,Hulls,Radial*49.+Tangent*10.+FVector::UpVector*12.,
                Radial*21.+FVector::UpVector*4.,{3.4,3.},{10.,11.},FLinearColor(.43f,.16f,.66f));
        }
    }
}
}

// Same triangulated steel sectors are used for the visible deck and Chaos convex collision.
void APachinkoMachine::BuildCrux()
{
    const double Y[]={182,365,536,LongRun::Runout-LongRun::Crux-21.};
    const auto basis=FRotationMatrix::MakeFromXZ(Across,-Down).ToQuat();
    for(int j=0;j<UE_ARRAY_COUNT(Y);++j){
        const bool bFixed=j>=3;
        const auto Rotation=bFixed?basis*FQuat(FVector::UpVector,.75*j):basis;
        const FVector pos=RacePoint(300.,LongRun::Crux+Y[j],26.);
        auto* hub=MakeMachineComponent<UProceduralMeshComponent>(*this,nullptr,pos,Rotation);
        // Scale both radial axes so the decks and their openings stay round as they rotate.
        hub->SetRelativeScale3D({WidthScale,WidthScale,1.});
        auto* skin=MakeMachineComponent<UProceduralMeshComponent>(*this,hub,FVector::ZeroVector);
        hub->bUseComplexAsSimpleCollision=false;skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        hub->SetVisibility(false);hub->SetGenerateOverlapEvents(false);hub->SetNotifyRigidBodyCollision(true);
        hub->ComponentTags.Add(FName(*FString::Printf(TEXT("Crux%d"),j+1)));
        FSurface s; TArray<TArray<FVector>> hulls;
        const double R=CrownRadius, ri=bFixed?10.5:CrownCenterRadius,slope=bFixed?.60:CrownSlope;
        const double rr[]={ri,CrownSlotInner,CrownSlotOuter,R*.94,R};
        // Distinct deck and opening colors for CROWN I / II / III.
        const FLinearColor paint[]={FLinearColor(.025,.58,.69),FLinearColor(.18,.21,.88),FLinearColor(.88,.19,.055),
            FLinearColor(.27,.16,.075),FLinearColor(.32,.20,.09)};
        const FLinearColor portGlow[]={FLinearColor(.12,1.,.86),FLinearColor(.49,.62,1.),FLinearColor(1.,.72,.16),Gold};
        // CROWN II: the blue safe opening is the first slot (k=3), the gold risk opening is the opposite one (k=23).
        auto PortTint=[&](int j,int k){return j==CrownChoiceDisk?(k<CrownSectors/2?FLinearColor(.08f,.42f,1.f):FLinearColor(1.f,.65f,.10f)):portGlow[j];};
        auto vertex=[&](double r,double a){
            return CrownDeckPoint(r,a,ri,slope,bFixed?0.:CrownCenterOffset);
        };
        for(int k=0;k<CrownSectors;++k){
            const double a=k*CrownSectorAngle,b=(k+1)*CrownSectorAngle;
            const int32 HalfSector=k%(CrownSectors/2);
            const bool bPortSector=j<3 && HalfSector>=BlueSlot && HalfSector<BlueSlot+CrownSlotWidth;
            for(int n=0;n<4;++n){
                const bool slot=bPortSector && n==1;
                if(slot)continue;
                auto A=vertex(rr[n],a),B=vertex(rr[n+1],a),C=vertex(rr[n+1],b),E=vertex(rr[n],b);
                auto material=n==3?(j<3?(k%4==0?Ivory:(j==1?PortTint(j,k):portGlow[j])*.72f):(k%4==0?Ivory:Brass)):paint[j]*(k%5==0?1.25f:1.f);
                s.Quad(A,B,C,E,material);FVector thick(0,0,2.);
                s.Quad(E,E-thick,A-thick,A,n==0?Gold:Brass*.6f);
                if(n==3)s.Quad(B,B-thick,C-thick,C,Brass);
                TArray<FVector> h={A,B,C,E,A-thick,B-thick,C-thick,E-thick};hulls.Add(MoveTemp(h));
                if(n==0){auto U=vertex(ri+1.8,a),V=vertex(ri+1.8,b);FVector e(0,0,.12);s.Quad(A+e,U+e,V+e,E+e,Gold*1.8f);}
                if(bPortSector && (n==0||n==2)){
                    double edge=n==0?rr[1]-3.:rr[2]-1.5;FVector e(0,0,.20);
                    const FLinearColor Glow=PortTint(j,k);
                    s.Quad(vertex(edge,a)+e,vertex(edge+3.,a)+e,vertex(edge+3.,b)+e,vertex(edge,b)+e,Glow);
                    s.Quad(vertex(edge-1.,a)+e*.7,vertex(edge,a)+e*.7,vertex(edge,b)+e*.7,vertex(edge-1.,b)+e*.7,Glow*.55f);
                }
            }
            if(bPortSector && (HalfSector==BlueSlot || HalfSector==BlueSlot+CrownSlotWidth-1)){
                const double edge=HalfSector==BlueSlot?a:b,w=.010;FVector e(0,0,.24);
                s.Quad(vertex(rr[1],edge-w)+e,vertex(rr[2],edge-w)+e,vertex(rr[2],edge+w)+e,vertex(rr[1],edge+w)+e,PortTint(j,k));
            }
        }
        if(j<3)for(int port:{BlueSlot,GoldSlot})for(int tooth=0;tooth<CrownSlotWidth;++tooth){
            double a=(port+tooth)*CrownSectorAngle,b=a+CrownSectorAngle;
            auto tray=[&](double r,double a,double z){return FVector(r*FMath::Cos(a),r*FMath::Sin(a),z);};
            for(int band=0;band<2;++band){
                double rs[]={R*.40,R*.59,R*.73},zs[]={-5.,-13.,-21.};
                FVector A=tray(rs[band],a,zs[band]),B=tray(rs[band+1],a,zs[band+1]),C=tray(rs[band+1],b,zs[band+1]),E=tray(rs[band],b,zs[band]);
                s.Quad(A,B,C,E,j==1?PortTint(j,port)*.62f:paint[j]*.62f);FVector h(0,0,1.8);
                hulls.Add({A,B,C,E,A-h,B-h,C-h,E-h});
                if(tooth==0||tooth==2){auto p=tooth==0?A:E,q=tooth==0?B:C;s.Quad(p,q,q+2*h,p+2*h,PortTint(j,port));}
            }
        }
        s.Apply(*skin,0,false);skin->SetMaterial(0,Metal);skin->SetCastShadow(true);
        hub->SetCollisionConvexMeshes(hulls);Collider(hub,Contacts[2]);
        CruxBodies.Add(hub);

        if(j<UE_ARRAY_COUNT(CrownObstacles)){
            const bool bSweeper=j==2;
            const FVector Pivot(bSweeper?CrownCenterOffset:0.,0.,0.);
            auto* Obstacle=MakeMachineComponent<UProceduralMeshComponent>(*this,hub,Pivot);
            auto* ObstacleSkin=MakeMachineComponent<UProceduralMeshComponent>(*this,Obstacle,FVector::ZeroVector);
            const FName ObstacleNames[]={TEXT("CrownRamp"),TEXT("CrownRail"),TEXT("CrownSweeper")};
            Obstacle->ComponentTags.Add(ObstacleNames[j]);
            if(j==0) Obstacle->ComponentTags.Add(TEXT("Crux1"));
            Obstacle->ComponentTags.Add(TEXT("Bumper"));
            Obstacle->SetVisibility(false);
            Obstacle->SetNotifyRigidBodyCollision(true);
            Obstacle->bUseComplexAsSimpleCollision=false;
            ObstacleSkin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            FSurface Shape;
            TArray<TArray<FVector>> BaffleHulls;
            BuildCrownBaffles(j,Shape,BaffleHulls);
            Shape.Apply(*ObstacleSkin,0,false);
            ObstacleSkin->SetMaterial(0,Metal);
            Obstacle->SetCollisionConvexMeshes(BaffleHulls);
            Collider(Obstacle,Contacts[0]);
            CrownObstacles[j]=Obstacle;
        }
    }
    // The crown sleeve hands off to the rectangular frame of the runout.
    {const int N=56;double R=125.3*WidthScale;const double End=LongRun::Runout-8.;double yc=(LongRun::Crux+End)*.5;
    for(int i=0;i<N;++i){double a=i*UE_TWO_PI/N;FVector radial=Across*FMath::Cos(a)+Face*FMath::Sin(a);
        auto* wall=MakeMachineComponent<UBoxComponent>(*this,nullptr,Board(300,yc,26)+radial*(R+3.),
            FRotationMatrix::MakeFromXZ(radial,-Down).ToQuat());wall->SetBoxExtent({3.,R*FMath::Tan(UE_PI/N)+1.,(End-LongRun::Crux)*.5*Unit+12.});Collider(wall,Contacts[4]);}}
}

namespace
{
constexpr double TreadleY=142., ForkY=433., JumpY=652., LandingY=812.;
constexpr double FinishCourseY=LongRun::FinishCourse-LongRun::Runout;

const FLinearColor FastRail(.115f,.30f,.245f), PressureRail(.47f,.26f,.075f), DetourRail(.34f,.108f,.078f);
const FLinearColor SpringLamp(.12f,.39f,.46f);
}

void APachinkoMachine::BuildCrownRunout()
{
    const FQuat Frame=FRotationMatrix::MakeFromXZ(Across,Face).ToQuat();
    auto* Physics=MakeMachineComponent<USceneComponent>(*this,nullptr,RacePoint(300.,LongRun::Runout,26.),Frame);
    auto* RunoutSkin=MakeMachineComponent<USceneComponent>(*this,Physics,FVector::ZeroVector);
    const auto Local=[](double X,double Y,double Depth=26.){
        return FVector((X-300.)*AcrossUnit,Y*Unit,Depth-26.);
    };
    auto* Acrylic=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_CrownRunoutPlastic.M_CrownRunoutPlastic"));
    const auto Plastic=[&](const FLinearColor& Color,float Opacity){
        auto* Material=UMaterialInstanceDynamic::Create(Acrylic?Acrylic:Glass.Get(),RunoutSkin);
        Material->SetVectorParameterValue(TEXT("Glaze"),Color);
        if(Acrylic) Material->SetScalarParameterValue(TEXT("SurfaceOpacity"),Opacity);
        return Material;
    };
    auto* ShellMaterial=Plastic(FLinearColor(.10f,.25f,.31f),.023f);
    auto* CouplerMaterial=Plastic(FLinearColor(.18f,.36f,.41f),.055f);
    auto* DetourMaterial=Plastic(FLinearColor(.40f,.275f,.18f),.052f);
    FSurface CouplerAsset;
    const bool bGeneratedCoupler=ReadTripoSurface(
        FPaths::ProjectContentDir()/TEXT("Tripo3D")/TEXT("ClearPipeCoupler"),1.,CouplerAsset);
    if(bGeneratedCoupler) UE_LOG(LogTemp,Display,TEXT("CLEAR PIPE imported LightAI coupling mesh"));
    const auto Collar=[&](const FVector& At,const FVector& Axis,double Radius,UMaterialInterface* Material){
        if(bGeneratedCoupler){
            const FQuat Rotation=FRotationMatrix::MakeFromZX(Axis,FVector::UpVector).ToQuat();
            auto* Fitting=MakeMachineComponent<UProceduralMeshComponent>(*this,RunoutSkin,At,Rotation);
            CouplerAsset.Apply(*Fitting,0,false);
            Fitting->SetRelativeScale3D({Radius*1.19,Radius*1.19,Radius*.44});
            Fitting->SetMaterial(0,Material);
            Fitting->TranslucencySortPriority=1;
            Fitting->MarkRenderStateDirty();
            Fitting->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Fitting->SetCastShadow(false);
            return;
        }
        const FVector Rings[]={At-Axis*6.,At-Axis*4.,At+Axis*4.,At+Axis*6.};
        const double Profile[]={Radius,Radius+2.1,Radius+2.1,Radius};
        ClearTube(*this,RunoutSkin,Rings,Profile,Material,FVector::UpVector,1);
    };
    const auto Pipe=[&](const TArray<FVector>& Path,double Radius,UMaterialInterface* Fittings){
        TArray<double> Profile;
        Profile.Init(Radius,Path.Num());
        ClearTube(*this,RunoutSkin,Path,Profile,ShellMaterial,FVector::UpVector);
        Collar(Path[0],(Path[1]-Path[0]).GetSafeNormal(),Radius,Fittings);
        Collar(Path.Last(),(Path.Last()-Path[Path.Num()-2]).GetSafeNormal(),Radius,Fittings);
    };
    const auto SolidBox=[&](const FVector& P,const FVector& Half,const FQuat& Q){
        auto* Collision=MakeMachineComponent<UBoxComponent>(*this,Physics,P,Q);
        Collision->SetBoxExtent(Half);
        Collider(Collision,Contacts[4]);
    };
    const auto Lamp=[&](USceneComponent* Parent,const FVector& P,const FVector& Size,const FLinearColor& Color){
        return Cast<UMaterialInstanceDynamic>(Box(*this,P,Size,Color,Lamps,false,FQuat::Identity,Parent)->GetMaterial(0));
    };

    // The shell is fitted around the playable line. The approach and jump use the existing course bodies.
    for(double X:{53.,547.}){
        SolidBox(Local(X,458.),{2.4,236.,72.},FQuat::Identity);
        for(double Y:{135.,346.,557.,768.}){
            Box(*this,Local(X,Y,9.),{9.,22.,16.},Gunmetal,Metal,false,FQuat::Identity,RunoutSkin);
        }
    }
    constexpr double ShellCenterY=426., ShellHalfLength=218.;
    constexpr double RearShellDepth=-23., FrontShellDepth=77.;
    for(double Depth:{RearShellDepth,FrontShellDepth})
        SolidBox(Local(300.,ShellCenterY,Depth),{123.*WidthScale,ShellHalfLength,3.},FQuat::Identity);

    Pipe({Local(278.,21.),Local(244.,65.),Local(207.,132.),Local(196.,225.),Local(197.,ForkY-12.)},17.5,CouplerMaterial);
    Pipe({Local(323.,22.),Local(365.,69.),Local(403.,141.),Local(416.,235.),
        Local(415.,407.),Local(453.,497.),Local(471.,JumpY-8.)},17.5,CouplerMaterial);
    Pipe({Local(193.,ForkY+4.),Local(159.,475.),Local(133.,538.),Local(129.,JumpY-8.)},17.,CouplerMaterial);
    Pipe({Local(180.,ForkY+9.),Local(118.,482.),Local(94.,535.),Local(98.,563.),
        Local(112.,600.),Local(125.,JumpY-8.)},16.5,DetourMaterial);

    Box(*this,Local(414.,TreadleY,10.),{53.*WidthScale,13.,8.},Gunmetal,Metal,false,FQuat::Identity,RunoutSkin);
    Box(*this,Local(414.,TreadleY,14.),{44.*WidthScale,9.,2.},RailSteel,Metal,false,FQuat::Identity,RunoutSkin);
    for(int32 I=-3;I<=3;++I)
        Box(*this,Local(414.+I*10.,TreadleY,15.3),{1.45,7.7,1.1},BeltTread,Metal,false,FQuat::Identity,RunoutSkin);
    Lamp(RunoutSkin,Local(350.,TreadleY,15.),{4.6,4.6,2.},PressureRail);
    MetalRod(*this,RunoutSkin,Local(414.,TreadleY,5.),Local(463.,TreadleY+32.,5.),1.7,AgedBronze,Metal);
    MetalRod(*this,RunoutSkin,Local(463.,TreadleY+32.,5.),Local(463.,ForkY-25.,5.),1.7,AgedBronze,Metal);
    MetalRod(*this,RunoutSkin,Local(463.,ForkY-25.,5.),Local(197.,ForkY-25.,5.),1.7,AgedBronze,Metal);
    ChaseTongue=MakeMachineComponent<USceneComponent>(*this,RunoutSkin,Local(197.,ForkY-19.,36.));
    MetalRod(*this,ChaseTongue.Get(),{0.,0.,-4.},{0.,0.,7.},8.,Gunmetal,Metal);
    MetalRod(*this,ChaseTongue.Get(),{0.,0.,6.5},{0.,0.,9.},5.5,Nickel,Metal);
    Box(*this,{0.,22.,2.},{8.,41.,5.},RailSteel,Metal,false,FQuat::Identity,ChaseTongue.Get());
    ChaseLamp=Lamp(ChaseTongue.Get(),{0.,42.,4.6},{5.5,4.5,1.5},FastRail);

    for(int32 Lane=0;Lane<2;++Lane){
        const double Sign=Lane==0?-1.:1.;
        const double SpringX=300.+Sign*172.;
        auto* Pad=MakeMachineComponent<USceneComponent>(*this,RunoutSkin,Local(SpringX,JumpY,16.));
        JumpPads[Lane]=Pad;
        Box(*this,{0.,1.9,-2.},{61.*WidthScale,12.,15.},Gunmetal,Metal,false,FQuat::Identity,Pad);
        MetalRod(*this,Pad,{-30.*WidthScale,-3.3,0.},{30.*WidthScale,-3.3,0.},4.4,RailSteel,Metal);
        MetalRod(*this,Pad,{-30.*WidthScale,-3.3,7.5},{30.*WidthScale,-3.3,7.5},1.8,Nickel,Metal);
        for(double X:{-20.,20.}){
            MetalRod(*this,Pad,{X*WidthScale,2.8,5.3},{X*WidthScale,2.8,9.9},2.65,AgedBronze,Metal);
            CoilSpring(*this,RunoutSkin,Local(SpringX+X/Unit,JumpY+11.,13.),Metal);
            Box(*this,Local(SpringX+X/Unit,JumpY+49.,12.),{14.,5.,18.},Gunmetal,Metal,false,FQuat::Identity,RunoutSkin);
        }
        JumpLamps[Lane]=Lamp(Pad,{Sign*24.*WidthScale,2.8,9.8},{5.6,5.6,1.5},SpringLamp);
    }

    // Close the depth of the chute gradually at the mouth of the shared course.
    const double End=LongRun::H-LongRun::Runout;
    const double HalfWidth=(LongRun::FinishRight-300.)*AcrossUnit+5.;
    // Begin inside the straight shell so there is no opening before the taper.
    const double GuideStartY=ShellCenterY+ShellHalfLength/Unit-5.;
    const auto Guide=[&](double StartDepth,double EndDepth){
        const FVector A=Local(300.,GuideStartY,StartDepth),B=Local(300.,FinishCourseY+4.,EndDepth);
        const FVector Delta=B-A;
        const FQuat Q=FRotationMatrix::MakeFromXZ(FVector::XAxisVector,FVector(0.,-Delta.Z,Delta.Y)).ToQuat();
        SolidBox((A+B)*.5,{HalfWidth,Delta.Size()*.5,2.},Q);
    };
    Guide(RearShellDepth+1.,-2.);
    Guide(FrontShellDepth-1.,Clearance+2.);
    const double Mid=(FinishCourseY+End)*.5;
    const double HalfLength=(End-FinishCourseY)*Unit*.5;
    for(double Z:{-2.,Clearance+2.})
        SolidBox(Local(300.,Mid,Z),{HalfWidth,HalfLength,2.},FQuat::Identity);
    for(double X:{LongRun::FinishLeft,LongRun::FinishRight})
        SolidBox(Local(X,(End+904.)*.5,22.),{2.8,(End-904.)*Unit*.5,52.},FQuat::Identity);

    const double LineY=LongRun::GoalY-LongRun::Runout;
    constexpr int32 Tiles=20;
    const double TileWidth=(LongRun::FinishRight-LongRun::FinishLeft)/Tiles;
    for(int32 Column=0;Column<Tiles;++Column)
        for(int32 Row=0;Row<2;++Row){
            const double X=LongRun::FinishLeft+(Column+.5)*TileWidth;
            Box(*this,Local(X,LineY+(Row==0?-8.:8.),1.2),{TileWidth*AcrossUnit,8.1,1.1},
                (Column+Row)%2?FLinearColor(.90f,.93f,.90f):Dark,Metal,false,FQuat::Identity,RunoutSkin);
        }
    SolidBox(Local(300.,End-14.,Clearance*.5),{HalfWidth,4.,14.},FQuat::Identity);
    ResetCrownRunout();
}

void APachinkoMachine::ResetCrownRunout()
{
    for(auto& Ball:RunoutBalls) Ball={};
    RunoutEntries=0;
    SwitchStartedAt=-1.;
    SwitchDuration=0.;
    bSwitchDiverted=false;
    SpringLandedAt=SpringFiredAt[0]=SpringFiredAt[1]=-10.;
    DriveCrownRunout();
}

double APachinkoMachine::ChaseSwitchRemaining() const
{
    return SwitchStartedAt<0.?0.:FMath::Max(0.,SwitchStartedAt+SwitchDuration-MotorTime);
}

bool APachinkoMachine::SpringFlightActive() const
{
    for(const auto& State:RunoutBalls)
        if(State.Jump==EJumpPhase::Flight) return true;
    return false;
}

void APachinkoMachine::DriveCrownRunout()
{
    if(!ChaseTongue.IsValid()) return;
    const double Travel=SwitchStartedAt<0.?0.:1.-ChaseSwitchRemaining()/SwitchDuration;
    const double Ease=Travel*Travel*(3.-2.*Travel);
    ChaseTongue->SetRelativeRotation(FQuat(FVector::UpVector,FMath::Lerp(.20,1.02,Ease)));
    if(Travel>=1. && !bSwitchDiverted){
        bSwitchDiverted=true;
        UE_LOG(LogTemp,Display,TEXT("CHASE SWITCH LATCH t=%.3f"),MotorTime);
    }
    if(ChaseLamp.IsValid()){
        const auto Tint=Travel==0.?FastRail:Travel>=1.?DetourRail:
            FLinearColor::LerpUsingHSV(PressureRail,Ivory,.5+.45*FMath::Sin(MotorTime*26.));
        ChaseLamp->SetVectorParameterValue(TEXT("Tint"),Tint);
    }
    for(int32 Lane=0;Lane<2;++Lane){
        if(!JumpPads[Lane].IsValid() || !JumpLamps[Lane].IsValid()) continue;
        const double Fired=FMath::Clamp((MotorTime-SpringFiredAt[Lane])/.32,0.,1.);
        const double Kick=FMath::Sin(Fired*PI)*(1.-Fired);
        const double Sign=Lane==0?1.:-1.;
        JumpPads[Lane]->SetRelativeRotation(FQuat(FVector::UpVector,Sign*Kick));
        JumpLamps[Lane]->SetVectorParameterValue(TEXT("Tint"),FLinearColor::LerpUsingHSV(SpringLamp,Ivory,Kick));
    }
}

void APachinkoMachine::StepCrownRunout(UPrimitiveComponent& Ball,int32 Runner,const FVector& Map,const FVector& Velocity)
{
    auto& State=RunoutBalls[Runner];
    const double Y=Map.Y-LongRun::Runout;
    if(State.Jump==EJumpPhase::Landed) return;
    if(Y>=LandingY){
        if(State.Jump==EJumpPhase::Flight){
            SpringLandedAt=MotorTime;
            UE_LOG(LogTemp,Display,TEXT("SPRING LAND runner=%d x=%.1f t=%.3f"),Runner+1,Map.X,MotorTime);
        }
        State.Jump=EJumpPhase::Landed;
        return;
    }
    const double DownSpeed=Velocity.Dot(Down);
    const FVector Gravity(0.,0.,GetWorld()->GetGravityZ());
    if(State.Lane<0){
        State.Lane=RunoutEntries++%2;
        State.EntrySpeed=FMath::Clamp(DownSpeed,0.,520.);
        UE_LOG(LogTemp,Display,TEXT("CHASE ENTER runner=%d lane=%d approach=%.1f t=%.3f"),Runner+1,State.Lane,State.EntrySpeed,MotorTime);
    }

    const double Side=State.Lane==0?-1.:1.;
    if(Y>=TreadleY && State.Lane==1 && SwitchStartedAt<0. && FMath::Abs(Map.X-414.)<78.){
        const double Mass=Ball.GetMass();
        SwitchStartedAt=MotorTime;
        SwitchDuration=FMath::Clamp(1.44-.31*Mass,.53,1.11);
        UE_LOG(LogTemp,Display,TEXT("CHASE SWITCH PRESS runner=%d mass=%.2f delay=%.3f t=%.3f"),
            Runner+1,Mass,SwitchDuration,MotorTime);
    }
    if(Y>=ForkY && State.Chase==EChaseRoute::Approaching){
        State.Chase=State.Lane==1?EChaseRoute::Pressure:bSwitchDiverted?EChaseRoute::Detour:EChaseRoute::Direct;
        const TCHAR* Route=State.Chase==EChaseRoute::Pressure?TEXT("PRESSURE"):
            State.Chase==EChaseRoute::Detour?TEXT("DETOUR"):TEXT("DIRECT");
        UE_LOG(LogTemp,Display,TEXT("CHASE FORK runner=%d route=%s t=%.3f"),Runner+1,Route,MotorTime);
    }
    if(Y>=JumpY && State.Jump==EJumpPhase::Approaching){
        State.Jump=EJumpPhase::Flight;
        SpringFiredAt[State.Lane]=MotorTime;
        const double Rebound=RunnerStats(Runner).Restitution();
        const double Kick=FMath::Clamp(32.+DownSpeed*.55+(Rebound-.40)*265.,68.,203.);
        const double DropSpeed=FMath::Clamp(DownSpeed*.36,48.,104.);
        Ball.AddImpulse(Across*(-Side*Kick*WidthScale-Velocity.Dot(Across))+Down*(DropSpeed-DownSpeed),NAME_None,true);
        UE_LOG(LogTemp,Display,TEXT("SPRING FIRE runner=%d approach=%.1f kick=%.1f rebound=%.3f x=%.1f t=%.3f"),
            Runner+1,DownSpeed,Kick,Rebound,Map.X,MotorTime);
        return;
    }
    const auto Steer=[](double Error,double Speed,double MaxSpeed){
        return FMath::Clamp((FMath::Clamp(Error*6.,-MaxSpeed,MaxSpeed)-Speed)*9.,-2000.,2000.);
    };
    double TargetX=State.Lane==0?197.:414.;
    double TargetSpeed=97.+State.EntrySpeed*.052;
    double Lateral=0.;
    double Forward=0.;
    if(State.Jump==EJumpPhase::Flight){
        // A lateral throw followed by free flight across the opening, with a modest outward draft.
        Lateral=Side*65.*WidthScale;
        Forward=210.-Gravity.Dot(Down);
    }else{
        if(Y>=ForkY){
            const bool bDetour=State.Chase==EChaseRoute::Detour;
            TargetX=300.+Side*(bDetour && Y<551.?205.:172.);
            TargetSpeed=bDetour && Y<551.?101.:State.Chase==EChaseRoute::Pressure?167.:202.;
            TargetSpeed+=(State.EntrySpeed-250.)*.055;
        }
        Lateral=Steer((TargetX-Map.X)*AcrossUnit,Velocity.Dot(Across),205.*WidthScale);
        Forward=FMath::Clamp((TargetSpeed-DownSpeed)*8.-Gravity.Dot(Down),-6400.,2200.);
    }
    const double Normal=Steer(26.-Map.Z,Velocity.Dot(Face),190.)-Gravity.Dot(Face);
    Ball.AddForce((Across*Lateral+Down*Forward+Face*Normal)*Ball.GetMass());
}


void APachinkoMachine::DriveDisks()
{
    const auto basis=FRotationMatrix::MakeFromXZ(Across,-Down).ToQuat();
    for(int k=0;k<FMath::Min(CruxBodies.Num(),3);++k){
        if(k==CrownChoiceDisk) PreviousCrownDisk=CruxBodies[k]->GetComponentTransform();
        const double DiskTime=MotorTime-(k==2?RogueDiskLag:0.)-SkillDiskLag[k];
        auto rot=basis*FQuat(FVector::UpVector,DiskTime*CrownRates[k]+.75*k);
        CruxBodies[k]->SetRelativeRotation(rot);
        if(k==2 && CrownObstacles[k])
            CrownObstacles[k]->SetRelativeRotation(FQuat(FVector::UpVector,FMath::Sin(DiskTime*2.2)*.68));
    }
}
namespace{
FVector Tangent2(FVector2D v){return Across*v.X+Down*v.Y;}
}
double APachinkoMachine::BeltSpeed(int id)const{
    const auto& o=CourseParts()[id];double s=o.Drive*Unit;

    return s;
}
void APachinkoMachine::ReleaseStalledCrownBall(UPrimitiveComponent& Body,int32 Runner,const FVector& Velocity,double Dt)
{
    const FVector World=Body.GetComponentLocation();
    const FVector Map=Coordinate(World);
    const int32 Tier=RaceLayer(World);
    const bool bRunout=Map.Y>=LongRun::Runout && Map.Y<LongRun::Runout+LandingY &&
        RunoutBalls[Runner].Jump!=EJumpPhase::Landed;
    if((Tier==INDEX_NONE && !bRunout) || FMath::Abs(Velocity.Dot(Down))>20. || Velocity.SizeSquared()>FMath::Square(80.)){
        Idle[Runner]=0.;
        return;
    }

    Idle[Runner]+=Dt;
    if(Idle[Runner]<(bRunout?2.15:1.8)) return;
    Idle[Runner]=0.;
    if(bRunout){
        const FVector Impulse=Down*100.+Face*FMath::Clamp((26.-Map.Z)*2.,-70.,70.);
        Body.AddImpulse(Impulse,NAME_None,true);
        UE_LOG(LogTemp,Display,TEXT("RUNOUT RELEASE runner=%d y=%.1f t=%.3f"),Runner+1,Map.Y,MotorTime);
        return;
    }
    // Clear a stopped ball with the same physical impulse for every runner.
    const FVector TowardExit=FVector::VectorPlaneProject(RacePort(Tier,false)-World,Down).GetSafeNormal();
    Body.AddImpulse(TowardExit*82.-Down*113.,NAME_None,true);
    UE_LOG(LogTemp,Display,TEXT("CROWN RELEASE runner=%d tier=%d t=%.3f"),Runner+1,Tier+1,MotorTime);
}

void APachinkoMachine::CoinStep(UPrimitiveComponent* body,int runner,FVector prev,FVector now,double dt){
    if(bBench && runner==0)StepBench(dt);
    FVector vel=body->GetPhysicsLinearVelocity();
    FieldItems(body,runner,now,dt);
    if(now.Y>=LongRun::Crux && now.Y<LongRun::FinishCourse){
        if(prev.Y<LongRun::Crux) Idle[runner]=0.;
        if(now.Y>=LongRun::Runout) StepCrownRunout(*body,runner,now,vel);
        ReleaseStalledCrownBall(*body,runner,vel,dt);
        PrevVel[runner]=vel;Locations[runner]=now;return;
    }
    body->AddForce(RunnerStats(runner).Drag(vel-Face*FVector::DotProduct(vel,Face))*body->GetMass()*(runner==RogueGlider?.20:1.));
    for(int i=0;i<UE_ARRAY_COUNT(LongRun::Returns);++i){
        const auto& h=LongRun::Returns[i];if(Closed[i])continue;
        if(now.X>=h.X1 && now.X<=h.X2 && now.Y>=h.Y1 && now.Y<=h.Y2){
            Closed[i]=true;EnableLid(i,true);double xp=150.+FMath::Fmod(97.*runner+41.*i+now.X*.71,300.);
            body->SetWorldLocation(Board(xp,h.ResetY,Clearance*.5),false,nullptr,ETeleportType::TeleportPhysics);
            body->SetPhysicsLinearVelocity(FVector::ZeroVector);body->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
            PrevVel[runner]=FVector::ZeroVector;Locations[runner]=Coordinate(body->GetComponentLocation());
            UE_LOG(LogTemp,Display,TEXT("REF RETURN runner=%d hole=%d from=%.2f to=%.2f t=%.3f"),runner,i,now.Y,h.ResetY,MotorTime);return;
        }
    }
    double rr=RunnerRadius(runner)/Unit,best=2.0;int floor=-1;FVector2D tangent(0,0);
    int idx=FMath::Clamp(int(now.Y/256),0,FloorBins.Num()-1);
    for(int id:FloorBins[idx]){
        const auto& o=CourseParts()[id];
        if(o.Style==11){int hole=LongRun::Returns[0].Id==id?0:1;if(!Closed[hole])continue;}
        const FVector2D Axis=BladeVector(o.A);
        const FVector2D v=Axis.GetSafeNormal();
        FVector2D n(v.Y,-v.X);if(n.Y>0)n=-n;
        const FVector2D d=CourseVector({now.X-o.X,now.Y-o.Y});
        const double x=FVector2D::DotProduct(v,d),alt=FVector2D::DotProduct(n,d);
        if(FMath::Abs(x)>o.L*Axis.Size()*.5+.3||alt<o.R+rr-2.0)continue;
        double sep=FMath::Abs(alt-o.R-rr);
        if(sep<best && FVector::DotProduct(vel,Tangent2(n))<17.){best=sep;floor=id;tangent=v;}
    }
    if(floor>=0){
        const auto& o=CourseParts()[floor];FVector tan=Tangent2(tangent);double u=FVector::DotProduct(vel,tan),acc=0;
        if(o.Style==8){
            acc=FMath::Clamp((BeltSpeed(floor)-u)*15.,-780.,780.);
        }else{
            if(tangent.Y<0){tan=-tan;u=-u;tangent=-tangent;}
            if(tangent.Y>.05 && tangent.Y<.94){
                double g=-GetWorld()->GetGravityZ()*(-Down.Z)*tangent.Y;
                acc=RunnerStats(runner).Slope(g,o.Surf);
            }
            if(runner!=RogueGlider) acc-=RunnerStats(runner).TerrainDrag(o.Surf)*u;
        }
        body->AddForce(tan*acc*body->GetMass());
    }
    int32 VentId; FVector VentPoint,Wind;
    if(SkillWind(body->GetComponentLocation(),0.,VentId,VentPoint,Wind))
        body->AddForce(Wind*body->GetMass()*RunnerStats(runner).WindAcceleration()*(VentId==SkillVent && MotorTime<SkillVentUntil?-1.:1.));
    if(SkillRoute && MotorTime<SkillRouteUntil && now.Y>=LongRun::BraidedRiverStart-120. && now.Y<LongRun::BraidedRiverStart+145.){
        const double X=SkillRoute>0?445.:155.;
        body->AddForce(Across*FMath::Clamp((X-now.X)*.55,-115.,115.)*body->GetMass());
    }
    // Passive steel can balance exactly on polygon corners; the source racer also chooses a side.
    // Steering is bounded lateral force only; no reset, timed arrival, or catch-up by rank.
    if(FMath::Abs(vel.Z)<22. && vel.Size()<39.)Idle[runner]+=dt;else Idle[runner]=0;
    if(now.Y<170. && Idle[runner]>1.25)
    {
        // A marble settled on a launch cap takes the same open side as that lane's deflector.
        const double LanePosition=(now.X-(300.-EntryOffset))*(BogRunnerCount-1)/(2.*EntryOffset);
        const int32 Lane=FMath::Clamp(FMath::RoundToInt(LanePosition),0,BogRunnerCount-1);
        const double Side=Lane%2==0?1.:-1.;
        Idle[runner]=0.;
        body->AddImpulse(Across*(Side*115.)-Down*90.,NAME_None,true);
        UE_LOG(LogTemp,Display,TEXT("LAUNCH RELEASE runner=%d y=%.1f t=%.3f"),runner+1,now.Y,MotorTime);
    }else if(Idle[runner]>4. && FMath::Abs(now.X-300.)>203.){
        Idle[runner]=0.;
        body->AddImpulse(Across*(FMath::Sign(300.-now.X)*95.)-Down*165.,NAME_None,true);
    }else if(Idle[runner]>.75){
        double sign=FMath::Sin(2.5*Idle[runner]+runner*1.23)>0?1.:-1.;
        body->AddForce(Across*(sign*Unit*230.)*body->GetMass());
    }
    PrevVel[runner]=vel;Locations[runner]=now;
}
void APachinkoMachine::Drum(UPrimitiveComponent* body,UPrimitiveComponent* part,int runner){
    if(const int32* Slot=PropParts.Find(part);Slot&&Kinds[*Slot]==EBogProp::Hop&&MotorTime-LastDrum[runner]>.07){
        auto pos=Coordinate(body->GetComponentLocation());FVector2D v(pos.X-SlotCoords[*Slot].X,pos.Y-SlotCoords[*Slot].Y);
        v.Normalize();auto n=Tangent2(v);double dv=360.*Unit-FVector::DotProduct(n,body->GetPhysicsLinearVelocity());if(dv>0)body->AddImpulse(n*dv*body->GetMass());LastDrum[runner]=MotorTime;return;}
    auto* id=RefIDs.Find(part);if(!id)return;auto& o=CourseParts()[*id];if(o.Kick<=0||MotorTime-LastDrum[runner]<.07)return;
    auto pp=Pose(o,RaceArmTime(*id));auto pos=Coordinate(body->GetComponentLocation());FVector2D d(pos.X-pp.C.X,pos.Y-pp.C.Y);d.Normalize();
    FVector norm=Tangent2(d);double v=FVector::DotProduct(body->GetPhysicsLinearVelocity(),norm);
    double kick=o.Kick*Unit*(*id==SkillMechanism && MotorTime<SkillOverloadUntil?1.5:1.);
    if(v<kick){body->AddImpulse(norm*(kick-v)*body->GetMass());LastDrum[runner]=MotorTime;
        UE_LOG(LogTemp,Display,TEXT("REF SPRING runner=%d src=%d normal=%.1f target=%.1f t=%.3f"),runner,*id,v,kick,MotorTime);}
}
void APachinkoMachine::Landing(UPrimitiveComponent* body,UPrimitiveComponent* part,int who,const FVector& normal){
    int* id=RefIDs.Find(part);if(!id)return;const auto& o=CourseParts()[*id];if(o.Pin||o.Kick||o.Style==7||o.Style==8||o.Motion)return;
    double nx=FVector::DotProduct(normal,Across),ny=FVector::DotProduct(normal,Down);
    if(ny>=-.2||MotorTime-Landed[who]<.095)return;
    double incoming=-FVector::DotProduct(PrevVel[who],normal);if(incoming<=60.*Unit)return;
    FVector2D tv(-ny,nx);if(tv.Y<0)tv=-tv;if(tv.Y<.03)return;
    double dv=RunnerStats(who).Landing(incoming,tv.Y);
    if(o.Surf==5&&incoming>120*Unit)dv+=FMath::Min(220.*Unit,.28*incoming);
    FVector t=Tangent2(tv);if(dv<0)dv=-FMath::Min(-dv,FMath::Max(0.,FVector::DotProduct(body->GetPhysicsLinearVelocity(),t)));
    body->AddImpulse(t*dv*body->GetMass());Landed[who]=MotorTime;
}
void APachinkoMachine::EnableLid(int index,bool solid){
    if(!Lids[index])return;TArray<USceneComponent*> children;Lids[index]->GetChildrenComponents(true,children);
    for(auto* c:children)if(auto* p=Cast<UPrimitiveComponent>(c))p->SetCollisionEnabled(solid?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
}
void APachinkoMachine::UpdateSwitches(){}

void APachinkoMachine::StartBench(){
    if(!bBench)return;
    const FVector2D v=FVector2D(180.547-596.,325.18-200.).GetSafeNormal();BenchTan=Tangent2(v);
    BenchNorm=Tangent2(FVector2D(v.Y,-v.X));if(FVector::DotProduct(BenchNorm,Down)>0)BenchNorm=-BenchNorm;
    auto* ballmat=NewObject<UPhysicalMaterial>(this);ballmat->Friction=.27;ballmat->Restitution=.40;ballmat->bOverrideRestitutionCombineMode=true;ballmat->RestitutionCombineMode=EFrictionCombineMode::Average;
    for(int i=0;i<2;++i){
        FVector origin(1200.,-1400.-i*650.,500.);
        auto* beam=MakeMachineComponent<UBoxComponent>(*this,nullptr,origin+BenchTan*80.-BenchNorm*3.,FRotationMatrix::MakeFromXZ(Face,BenchTan).ToQuat());
        beam->SetBoxExtent({12,3,145});Collider(beam,Contacts[2]);
        auto* back=MakeMachineComponent<UBoxComponent>(*this,nullptr,origin+BenchTan*80.-Face*3.,FRotationMatrix::MakeFromXZ(Face,BenchTan).ToQuat());back->SetBoxExtent({3,90,145});Collider(back,Contacts[4]);
        auto* actor=GetWorld()->SpawnActor<AActor>();auto* sph=NewObject<USphereComponent>(actor);actor->SetRootComponent(sph);
        double radius=i?RunnerRadius(0):3.05;auto* testBall=ballmat;
        if(i){testBall=NewObject<UPhysicalMaterial>(this);testBall->Friction=.068;testBall->Restitution=.35;testBall->bOverrideRestitutionCombineMode=true;testBall->RestitutionCombineMode=EFrictionCombineMode::Multiply;
            auto* ramp=NewObject<UPhysicalMaterial>(this);ramp->Friction=.19;ramp->Restitution=.85;ramp->bOverrideRestitutionCombineMode=true;ramp->RestitutionCombineMode=EFrictionCombineMode::Multiply;beam->SetPhysMaterialOverride(ramp);}
        BenchOrigin[i]=origin+BenchNorm*(radius+.04)+Face*(radius+.03);sph->SetSphereRadius(radius);sph->SetWorldLocation(BenchOrigin[i]);sph->SetCollisionProfileName(TEXT("PhysicsActor"));sph->SetPhysMaterialOverride(testBall);
        sph->SetLinearDamping(.008);sph->SetAngularDamping(.045);sph->BodyInstance.bUseCCD=true;sph->RegisterComponent();sph->SetSimulatePhysics(true);sph->SetMassOverrideInKg(NAME_None,i?RunnerMass(0):.927,true);BenchBalls[i]=sph;
    }
}
void APachinkoMachine::StepBench(double dt){
    if(!BenchBalls[0]||BenchAge>1.01)return;BenchAge+=dt;
    for(int i=0;i<2;++i){auto* s=BenchBalls[i];double v=FVector::DotProduct(s->GetPhysicsLinearVelocity(),BenchTan);auto dif=s->GetComponentLocation()-BenchOrigin[i];
        bool on=FMath::Abs(FVector::DotProduct(dif,BenchNorm))<.65;
        if(i && on)s->AddForce(BenchTan*(FBogMarbleStats::Classic(0).Slope(FMath::Abs(FVector::DotProduct(BenchTan,FVector(0,0,-980))),0)*s->GetMass()));
        if(i){auto vel=s->GetPhysicsLinearVelocity();s->AddForce(FBogMarbleStats::Classic(0).Drag(vel-Face*FVector::DotProduct(vel,Face))*s->GetMass());}
        if(FMath::Abs(BenchAge-.25)<.008||FMath::Abs(BenchAge-.5)<.008||FMath::Abs(BenchAge-.75)<.008||FMath::Abs(BenchAge-1.)<.008)
            UE_LOG(LogTemp,Display,TEXT("REF BENCH mode=%d t=%.3f v=%.3f d=%.3f touching=%d"),i,BenchAge,v,FVector::DotProduct(dif,BenchTan),on);
    }
}

void APachinkoMachine::BuildLand()
{
    if(GUsingNullRHI)return;
    FSurface faces;
    const FLinearColor base[]={FLinearColor(.105,.16,.235),FLinearColor(.36,.22,.081),FLinearColor(.08,.23,.14)};
    for(const auto& q:LongRun::Land){
        if(FMath::Max(q.R0-q.L0,q.R1-q.L1)<.02)continue;
        FLinearColor cc=base[q.Kind];double elev=q.Kind==0?3.8:q.Kind==1?2.7:2.3;
        const double Lo=LongRun::CourseY(q.Lo),Hi=LongRun::CourseY(q.Hi);
        auto A=Board(q.L0,Lo,elev),B=Board(q.R0,Lo,elev),C=Board(q.R1,Hi,elev),E=Board(q.L1,Hi,elev);
        auto c1=cc*(.94f+.08f*FMath::Sin(float(q.Poly)*1.13f));faces.Quad(A,B,C,E,c1);
        faces.Quad(A,A-Face*elev,E-Face*elev,E,cc*.53f);faces.Quad(B,C,C-Face*elev,B-Face*elev,cc*.46f);
        // The relief decorates the playable surface above the backing plate.
        auto mid=(A+B+C+E)*.25+Face*.045;
        auto u=FMath::Lerp(A,B,.17)+Face*.04,v=FMath::Lerp(E,C,.64)+Face*.04;
        faces.Tri(u,v,mid,cc*.86f);
    }
    auto* Mesh=MakeMachineComponent<UProceduralMeshComponent>(*this,nullptr,FVector::ZeroVector);
    Mesh->SetMaterial(0,Metal);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    faces.Apply(*Mesh,0,false);
}

double APachinkoMachine::PlacedWindFanHalfSize()
{
    return BogItem(EBogItem::Wind).Radius*Unit*.40*BogWindModelScale;
}

FBogWindField APachinkoMachine::BoardWind(FVector2D Map,double Degrees,double Depth,double FanHalfSize)
{
    const FVector2D Axis=BogItemAngleAxis(Degrees);
    const FVector Step=Across*(Axis.X*AcrossUnit)+Down*(Axis.Y*Unit);
    const double FlowUnit=Step.Size();
    const FVector Direction=Step/FlowUnit;
    // WindHousing.kmesh has its front face at +.45665 along the fan's local axis.
    constexpr double OutletDepth=.457;
    return {Board(Map.X,Map.Y,Depth),Direction,Face.Cross(Direction),
        FanHalfSize*OutletDepth,BogWindReach*FlowUnit,BogWindHalfWidth*AcrossUnit*Unit/FlowUnit};
}

void APachinkoMachine::AttachWindRange(AActor& Owner,USceneComponent& Parent,
    const FVector& Center,const FVector& HalfFlow,const FVector& HalfSide,bool bShowDirection)
{
    if(GUsingNullRHI) return;
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_BogFeedback.M_BogFeedback"));
    if(!Material) return;

    const FTransform Frame=Parent.GetComponentTransform();
    const FVector Corners[]={Center-HalfFlow-HalfSide,Center+HalfFlow-HalfSide,
        Center+HalfFlow+HalfSide,Center-HalfFlow+HalfSide};
    FSurface Surface;
    const auto Local=[&](const FVector& World){return Frame.InverseTransformPosition(World);};
    const FLinearColor Fill(.11f,.46f,.57f,.017f),Edge(.15f,.68f,.86f,.24f),Tick(.29f,.84f,1.f,.50f);
    Surface.Quad(Local(Corners[0]),Local(Corners[1]),Local(Corners[2]),Local(Corners[3]),Fill);
    for(int32 I=0;I<4;++I)
    {
        const FVector A=Corners[I],B=Corners[(I+1)%4];
        const FVector In=(Corners[(I+3)%4]-A).GetSafeNormal();
        const auto Strip=[&](const FVector& From,const FVector& To,double Width,FLinearColor Color)
        {
            Surface.Quad(Local(From),Local(To),Local(To+In*Width),Local(From+In*Width),Color);
        };
        const FVector Along=(B-A).GetSafeNormal();
        const double Length=FVector::Distance(A,B);
        for(double Mark=13.;Mark+5.<Length-9.;Mark+=10.)
            Strip(A+Along*Mark,A+Along*(Mark+5.),1.,Edge);
        Strip(A,A+Along*8.,1.7,Tick);
        Strip(B-Along*8.,B,1.7,Tick);
    }

    if(bShowDirection)
    {
        const FVector Direction=HalfFlow.GetSafeNormal(),Side=HalfSide.GetSafeNormal();
        const FVector Above=BoardNormal()*.18;
        const FLinearColor Orange(.99f,.29f,.045f,.76f);
        for(double Progress:{.24,.52,.80})
        {
            const FVector Tip=Center+HalfFlow*(2.*Progress-1.)+Above;
            const FVector Rear=Tip-Direction*8.;
            Surface.Tri(Local(Tip),Local(Rear+Side*5.),Local(Rear-Side*5.),Orange);
        }
    }

    auto* Overlay=NewObject<UProceduralMeshComponent>(&Owner,NAME_None,RF_Transient | RF_DuplicateTransient);
    Owner.AddInstanceComponent(Overlay);
    Overlay->SetupAttachment(&Parent);
    Overlay->SetMobility(EComponentMobility::Movable);
    Overlay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Overlay->SetGenerateOverlapEvents(false);
    Overlay->SetCastShadow(false);
    Overlay->SetMaterial(0,Material);
    Surface.Apply(*Overlay,0,false);
    Overlay->RegisterComponent();
}

void APachinkoMachine::AttachBoardWindRange(AActor& Owner,USceneComponent& Parent,const FBogWindField& Field)
{
    const FVector Outlet=Field.Outlet(),End=Field.End();
    AttachWindRange(Owner,Parent,(Outlet+End)*.5,(End-Outlet)*.5,Field.Side*Field.HalfWidth,true);
}

UProceduralMeshComponent* APachinkoMachine::AttachTripoItemModel(AActor& ItemActor,USceneComponent& Parent,
    FName Asset,double HalfSize,const FQuat& Rotation,FName TextureAsset,const TCHAR* Subdirectory)
{
    const FString Directory=FPaths::ProjectContentDir()/TEXT("Tripo3D")/Subdirectory;
    FSurface Surface;
    if(!ReadTripoSurface(Directory/Asset.ToString(),HalfSize,Surface)) return nullptr;

    auto* Visual=NewObject<UProceduralMeshComponent>(&ItemActor);
    ItemActor.AddInstanceComponent(Visual);
    Visual->SetupAttachment(&Parent);
    Visual->SetRelativeRotation(Rotation);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetGenerateOverlapEvents(false);
    Visual->SetCastShadow(false);
    Visual->ComponentTags.Add(TEXT("InfiniteItemModel"));
    Surface.Apply(*Visual,0,false);

    const FString TextureName=(TextureAsset.IsNone()?Asset:TextureAsset).ToString();
    const FName MaterialKey(*(FString(Subdirectory)/Asset.ToString()/TextureName));
    auto& Material=TripoItemMaterials.FindOrAdd(MaterialKey);
    if(!Material)
    {
        auto* BaseMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_PachinkoTripo.M_PachinkoTripo"));
        if(BaseMaterial)
        {
            Material=UMaterialInstanceDynamic::Create(BaseMaterial,this);
            const FString TexturePath=Directory/(TextureName+TEXT("_tex0.png"));
            if(FPaths::FileExists(TexturePath))
            {
                if(auto* Texture=FImageUtils::ImportFileAsTexture2D(TexturePath))
                {
                    Material->SetTextureParameterValue(TEXT("Albedo"),Texture);
                    Material->SetScalarParameterValue(TEXT("UseTexture"),1.f);
                }
            }
        }
    }
    if(Material) Visual->SetMaterial(0,Material);
    Visual->RegisterComponent();
    return Visual;
}

bool APachinkoMachine::AddSculpture(const FString& Name, FVector Location, double HalfSize)
{
    const FString Base = FPaths::ProjectContentDir() / TEXT("Tripo3D") / Name;
    FSurface Asset;
    if(!ReadTripoSurface(Base,HalfSize,Asset)) return false;
    auto* Figure = MakeMachineComponent<UProceduralMeshComponent>(*this, nullptr, Location,FQuat(FVector::UpVector,-UE_HALF_PI));
    Asset.Apply(*Figure,0,false);
    Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    auto* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PachinkoMaterials/M_PachinkoTripo.M_PachinkoTripo"));
    if (BaseMat)
    {
        auto* OrnamentFinish = UMaterialInstanceDynamic::Create(BaseMat, Figure);
        if (UTexture2D* Texture = FImageUtils::ImportFileAsTexture2D(Base + TEXT("_tex0.png")))
        {
            TripoTextures.Add(Texture);
            OrnamentFinish->SetTextureParameterValue(TEXT("Albedo"), Texture);
            OrnamentFinish->SetScalarParameterValue(TEXT("UseTexture"), 1);
        }
        Figure->SetMaterial(0,OrnamentFinish);
    }
    return true;
}

