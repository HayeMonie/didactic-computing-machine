#include "SpringPortalCourse.h"

#include "PachinkoMachine.h"
#include "SpringPortalCourseDefinition.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double RailRadius=190.;
constexpr double RailTop=245.;
constexpr double MarbleRadius=8.;
constexpr double SpringLength=30.;
constexpr double SpringCapHalfWidth=10.;
constexpr int32 ArcSpringSegments=22, WallSpringsPerSide=8;
constexpr double WallSpringSpacing=RailTop/(WallSpringsPerSide+1);
constexpr int32 SpringCount=ArcSpringSegments+1+2*WallSpringsPerSide;
constexpr double StepSeconds=1./240.;
constexpr double MaxSpeed=1100.;
constexpr double IntakeLeadIn=36., IntakeTime=.15;
constexpr double PortalLightReferenceSize=30.;
constexpr double FanHalfSize=15.;
constexpr double FanHeight=191.;
constexpr double WindTop=176.;
constexpr double WindBottom=28.;
constexpr double WindHalfWidth=34.;
const FQuat FanFacing=FRotationMatrix::MakeFromXZ(-FVector::UpVector,-FVector::ForwardVector).ToQuat();
const FLinearColor EntryColor(.08f,.92f,1.f), ExitColor(.57f,.24f,1.f);

bool SweepsPortal(const FVector2D& From,const FVector2D& To,const FVector2D& Entrance,double Radius)
{
    const FVector2D Path=To-From;
    const double LengthSquared=Path.SizeSquared();
    const double Fraction=LengthSquared>UE_SMALL_NUMBER
        ? FMath::Clamp(FVector2D::DotProduct(Entrance-From,Path)/LengthSquared,0.,1.) : 0.;
    return FVector2D::DistSquared(From+Path*Fraction,Entrance)<=FMath::Square(Radius);
}
}

ASpringPortalCourse::ASpringPortalCourse()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Course")));
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Overview"));
    Camera->SetupAttachment(GetRootComponent());
    Camera->SetRelativeLocation({-750.,0.,-38.});
    Camera->SetProjectionMode(ECameraProjectionMode::Orthographic);
    Camera->SetOrthoWidth(980.f);
    Camera->SetAutoCalculateOrthoPlanes(false);
    Camera->SetUpdateOrthoPlanes(false);
    Camera->SetOrthoNearClipPlane(1.f);
    Camera->SetOrthoFarClipPlane(1400.f);
    Camera->bConstrainAspectRatio=false;
    Camera->bOverrideAspectRatioAxisConstraint=true;
    Camera->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);

    Marble=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Marble"));
    Marble->SetupAttachment(GetRootComponent());
    Marble->SetAbsolute(false,false,true);
    Marble->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Marble->SetCastShadow(false);
}

FVector ASpringPortalCourse::ToWorld(const FVector2D& Point) const
{
    return GetActorTransform().TransformPosition({0.,Point.X,Point.Y});
}

FVector ASpringPortalCourse::PortalLocation(bool bExit) const
{
    return ToWorld(bExit?Definition->Exit:Definition->Entrance);
}

double ASpringPortalCourse::GetPortalHalfSize() const
{
    return Definition->PortalHalfSize;
}

void ASpringPortalCourse::WindGuide(int32 FanIndex, FVector& Top, FVector& Bottom) const
{
    const double X=Definition->FanPositions[FanIndex];
    Top=ToWorld({X,WindTop});
    Bottom=ToWorld({X,WindBottom});
}

const USpringPortalCourseDefinition* ASpringPortalCourse::LoadDefinition()
{
    return LoadObject<USpringPortalCourseDefinition>(nullptr,
        TEXT("/Game/CourseModules/Finale/DA_CrownFinale_DowndraftSpringPortal.DA_CrownFinale_DowndraftSpringPortal"));
}

bool ASpringPortalCourse::Build(APachinkoMachine& Models,const USpringPortalCourseDefinition& Setup,bool bPreview)
{
    Definition=&Setup;
    auto Attach=[&](FName Asset, double Size, FVector Location, FQuat Rotation, FName Texture=NAME_None)
    {
        auto* Model=Models.AttachTripoItemModel(*this,*GetRootComponent(),Asset,Size,Rotation,Texture,TEXT("SpringPortal"));
        if(Model) Model->SetRelativeLocation(Location);
        return Model;
    };

    auto* Rail=Attach(TEXT("Rail"),1.,FVector::ZeroVector,FQuat::Identity);
    const FQuat PortalFacing(FVector::UpVector,UE_PI);
    const FVector2D Entrance=Setup.Entrance, Exit=Setup.Exit;
    auto* Entry=Attach(TEXT("Portal"),Setup.PortalHalfSize,{7.,Entrance.X,Entrance.Y},PortalFacing);
    auto* Receiver=Attach(TEXT("Portal"),Setup.PortalHalfSize,{7.,Exit.X,Exit.Y},PortalFacing,TEXT("PortalExit"));
    if(!Rail || !Entry || !Receiver) return false;

    const FVector RailSize=Rail->CalcBounds(FTransform::Identity).BoxExtent*2.*GetActorScale3D();
    UE_LOG(LogTemp,Display,TEXT("SPRING PORTAL GEOMETRY preview=%d length_cm=%.2f width_cm=%.2f aspect=%.3f"),
        bPreview,RailSize.Z,RailSize.Y,RailSize.Z/RailSize.Y);

    for(double FanX:Setup.FanPositions)
    {
        auto* Housing=Models.AttachTripoItemModel(*this,*GetRootComponent(),TEXT("WindHousing"),FanHalfSize,FanFacing,TEXT("Wind"));
        auto* Rotor=Models.AttachTripoItemModel(*this,*GetRootComponent(),TEXT("WindRotor"),FanHalfSize,FanFacing);
        if(!Housing || !Rotor) return false;
        const FVector Mount(14.,FanX,FanHeight);
        Housing->SetRelativeLocation(Mount);
        Rotor->SetRelativeLocation(Mount);
        WindRotors.Add(Rotor);
    }

    TArray<double> FanCenters=Setup.FanPositions;
    FanCenters.Sort();
    // Adjacent fans overlap. Draw the union so the outline only marks actual entry and exit edges.
    for(int32 I=0;I<FanCenters.Num();)
    {
        const double Left=FanCenters[I]-WindHalfWidth;
        double Right=FanCenters[I++]+WindHalfWidth;
        while(I<FanCenters.Num() && FanCenters[I]-WindHalfWidth<=Right)
            Right=FanCenters[I++]+WindHalfWidth;

        const FVector2D Middle((Left+Right)*.5,(WindTop+WindBottom)*.5);
        const FVector Center=ToWorld(Middle);
        const FVector Front=GetActorTransform().TransformVector({-1.8,0.,0.});
        Models.AttachWindRange(*this,*GetRootComponent(),Center+Front,
            ToWorld({Middle.X,WindBottom})-Center,ToWorld({Right,Middle.Y})-Center);
    }

    auto MountSpring=[&](const FVector2D& Base, const FVector2D& Inward)
    {
        const FVector2D Center=Base+Inward*(SpringLength*.5);
        const FQuat Rotation=FRotationMatrix::MakeFromXZ(FVector::ForwardVector,{0.,Inward.X,Inward.Y}).ToQuat();
        auto* Model=Attach(TEXT("StrongSpring"),SpringLength*.5,{0.,Center.X,Center.Y},Rotation);
        if(!Model) return false;
        // Leave a gap between adjacent caps on the inside of the tighter arc.
        Model->SetRelativeScale3D({1.,.82,1.});
        Springs.Add({Base+Inward*SpringLength,Inward});
        return true;
    };

    for(int32 Index=0;Index<=ArcSpringSegments;++Index)
    {
        const double Angle=UE_PI*(1.+double(Index)/ArcSpringSegments);
        const FVector2D Outward(FMath::Cos(Angle),FMath::Sin(Angle));
        if(!MountSpring(Outward*RailRadius,-Outward)) return false;
    }
    for(int32 Row=1;Row<=WallSpringsPerSide;++Row)
        for(double Side:{-1.,1.})
            if(!MountSpring({Side*RailRadius,Row*WallSpringSpacing},{-Side,0.})) return false;
    UE_LOG(LogTemp,Display,TEXT("SPRING PORTAL SPRINGS preview=%d total=%d arc=%d per_wall=%d"),
        bPreview,Springs.Num(),ArcSpringSegments+1,WallSpringsPerSide);

    auto AddLight=[&](FVector Location, FLinearColor Color, float Radius, float Intensity)
    {
        auto* Light=NewObject<UPointLightComponent>(this);
        AddInstanceComponent(Light);
        Light->SetupAttachment(GetRootComponent());
        Light->SetRelativeLocation(Location);
        Light->SetLightColor(Color);
        Light->SetAttenuationRadius(Radius);
        Light->SetIntensity(Intensity);
        Light->SetCastShadows(false);
        Light->RegisterComponent();
        return Light;
    };
    if(bPreview)
    {
        AddLight({-290.,-120.,75.},FLinearColor(1.f,.85f,.72f),690.f,25000.f);
        AddLight({-240.,210.,-140.},FLinearColor(.53f,.68f,1.f),640.f,19000.f);
    }
    const double LightScale=Setup.PortalHalfSize/PortalLightReferenceSize;
    EntranceLight=AddLight({-38.*LightScale,Entrance.X,Entrance.Y},EntryColor,float(137.*LightScale),0.f);
    ExitLight=AddLight({-38.*LightScale,Exit.X,Exit.Y},ExitColor,float(118.*LightScale),0.f);
    AnimateCourse(0.);

    if(!bPreview) return true;

    Camera->SetRelativeLocation({-750.,0.,(RailTop+Setup.Exit.Y)*.5});
    auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if(!Sphere) return false;
    Marble->SetStaticMesh(Sphere);
    if(auto* Finish=UMaterialInstanceDynamic::Create(Models.RacerMaterial(),Marble))
    {
        Finish->SetScalarParameterValue(TEXT("UseTint"),1.f);
        Finish->SetVectorParameterValue(TEXT("Tint"),FLinearColor(1.f,.80f,.35f));
        Marble->SetMaterial(0,Finish);
    }
    Reset();
    return true;
}

void ASpringPortalCourse::Reset()
{
    Phase=EPhase::Ready;
    Preview=FMarbleMotion{};
    Preview.Position={-73.,52.};
    ExitFlashUntil=0.;
    UpdatePreviewMarble();
}

void ASpringPortalCourse::Launch()
{
    Preview.Velocity={34.,0.};
    Phase=EPhase::Rolling;
}

void ASpringPortalCourse::Frame(APlayerController& Player, double DeltaSeconds, bool bRecordDemo)
{
    int32 Width=0, Height=0;
    Player.GetViewportSize(Width,Height);
    if(Width>0 && Height>0)
        Camera->SetOrthoWidth(float(FMath::Max(480.*GetActorScale3D().Y,GetRaceViewHeight()*double(Width)/Height)));

    const double Steering=bRecordDemo?0.:double(Player.IsInputKeyDown(EKeys::Right) || Player.IsInputKeyDown(EKeys::D))
        -double(Player.IsInputKeyDown(EKeys::Left) || Player.IsInputKeyDown(EKeys::A));
    if(!bRecordDemo && Player.WasInputKeyJustPressed(EKeys::R)) Reset();
    if(Phase==EPhase::Ready)
    {
        if(bRecordDemo)
        {
            Preview.Position.X=73.;
            if(LightClock>=1.) Launch();
        }
        else
        {
            Preview.Position.X=FMath::Clamp(Preview.Position.X+Steering*135.*DeltaSeconds,-126.,126.);
            if(Player.WasInputKeyJustPressed(EKeys::Enter) || Player.WasInputKeyJustPressed(EKeys::SpaceBar)) Launch();
        }
    }
    if(Phase==EPhase::Rolling)
    {
        Advance(Preview,DeltaSeconds,Steering);
        if(Preview.bThroughPortal)
        {
            Phase=EPhase::Cleared;
            UpdatePreviewMarble();
        }
    }
    AnimateCourse(DeltaSeconds);
    UpdatePreviewMarble();
}

void ASpringPortalCourse::Advance(FMarbleMotion& Motion,double DeltaSeconds,double Steering) const
{
    Motion.Accumulator+=FMath::Min(DeltaSeconds,.10);
    while(Motion.Accumulator>=StepSeconds && !Motion.bThroughPortal)
    {
        Motion.Accumulator-=StepSeconds;
        // Free long-running orbits without overriding player input or skipping portal contact.
        const double Recovery=FMath::SmoothStep(8.,14.,Motion.Elapsed);
        const double Guidance=Recovery*FMath::Clamp((Definition->Entrance.X-Motion.Position.X)/50.-Motion.Velocity.X/420.,-1.,1.);
        Step(Motion,Steering==0.?Guidance:Steering);
    }
}

double ASpringPortalCourse::DownwardWind(const FVector2D& Point) const
{
    if(Point.Y<=WindBottom || Point.Y>=WindTop) return 0.;
    double Lateral=WindHalfWidth;
    for(double FanX:Definition->FanPositions) Lateral=FMath::Min(Lateral,FMath::Abs(Point.X-FanX));
    const double Across=1.-FMath::SmoothStep(.41,1.,Lateral/WindHalfWidth);
    const double Along=FMath::SmoothStep(WindBottom,WindBottom+27.,Point.Y)
        *(1.-FMath::SmoothStep(WindTop-32.,WindTop,Point.Y));
    return Definition->WindStrength*Across*Along;
}

void ASpringPortalCourse::Step(FMarbleMotion& Motion,double Steering) const
{
    FVector2D& Position=Motion.Position;
    FVector2D& Velocity=Motion.Velocity;
    Motion.Elapsed+=StepSeconds;
    const FVector2D Previous=Position;
    Velocity+=FVector2D(Steering*550.-Velocity.X*.13,-980.-DownwardWind(Position))*StepSeconds;
    Velocity=Velocity.GetClampedToMaxSize(MaxSpeed);
    Position+=Velocity*StepSeconds;

    const double SpringContactRadius=Motion.Radius+4.;
    for(const FSpring& Spring:Springs)
    {
        const FVector2D Tangent(-Spring.Inward.Y,Spring.Inward.X);
        const double Across=FMath::Clamp(FVector2D::DotProduct(Position-Spring.Center,Tangent),
            -SpringCapHalfWidth,SpringCapHalfWidth);
        const FVector2D Offset=Position-(Spring.Center+Tangent*Across);
        const double Approach=FVector2D::DotProduct(Velocity,Spring.Inward);
        if(Approach>=0. || Offset.SizeSquared()>=FMath::Square(SpringContactRadius)) continue;

        Position+=Spring.Inward*(SpringContactRadius-FVector2D::DotProduct(Offset,Spring.Inward));
        // A small change in the spring's kick breaks repeating paths after prolonged bouncing.
        const double Deflection=.14*FMath::SmoothStep(8.,14.,Motion.Elapsed)*FMath::Sin(Motion.Hits*2.4);
        const FVector2D Rebound=(Spring.Inward+Tangent*Deflection).GetSafeNormal();
        Velocity+=Rebound*(Definition->SpringBoost-1.72*Approach);
        Velocity=Velocity.GetClampedToMaxSize(MaxSpeed);
        ++Motion.Hits;
    }

    // Keep the center in the U's inset contour, including the mouth above the entrance.
    const double SideLimit=RailRadius-10.-Motion.Radius;
    const double Ceiling=RailTop-Motion.Radius-4.;
    const FVector2D Radial(Position.X,FMath::Min(0.,Position.Y));
    if(Radial.SizeSquared()>FMath::Square(SideLimit))
    {
        const FVector2D Outward=Radial.GetSafeNormal();
        Position-=Outward*(Radial.Size()-SideLimit);
        Velocity-=Outward*(1.38*FMath::Max(0.,FVector2D::DotProduct(Velocity,Outward)));
    }
    if(Position.Y>Ceiling)
    {
        Position.Y=Ceiling;
        Velocity.Y=FMath::Min(Velocity.Y,Velocity.Y*-.48);
    }

    if(SweepsPortal(Previous,Position,Definition->Entrance,Definition->PortalHalfSize*.575+Motion.Radius))
    {
        Position=Definition->Exit;
        Velocity=FVector2D::ZeroVector;
        Motion.bThroughPortal=true;
    }
}

void ASpringPortalCourse::AnimateCourse(double DeltaSeconds)
{
    LightClock+=DeltaSeconds;
    const bool bFinished=Phase==EPhase::Cleared || LightClock<ExitFlashUntil;
    const double Pulse=.5+.5*FMath::Sin(LightClock*5.);
    const double LightPower=FMath::Square(Definition->PortalHalfSize/PortalLightReferenceSize);
    EntranceLight->SetIntensity(float((bFinished?450.:720.+280.*Pulse)*LightPower));
    ExitLight->SetIntensity(float((bFinished?1320.+420.*Pulse:450.+150.*Pulse)*LightPower));
    const FQuat FanRotation=FanFacing*FQuat(FVector::ForwardVector,LightClock*UE_TWO_PI*2.2);
    for(const auto& Rotor:WindRotors) Rotor->SetRelativeRotation(FanRotation);
}

void ASpringPortalCourse::UpdatePreviewMarble()
{
    Marble->SetRelativeLocation({Phase==EPhase::Cleared?-8.:0.,Preview.Position.X,Preview.Position.Y});
    Marble->SetRelativeScale3D(FVector(MarbleRadius/50.));
}

void ASpringPortalCourse::ResetRace()
{
    for(auto& Ball:RaceBalls) Ball=FRaceTransit{};
    ExitFlashUntil=0.;
}

bool ASpringPortalCourse::HasRaceBall(int32 Runner) const
{
    return RaceBalls[Runner].State==ERaceTransit::InChamber;
}

bool ASpringPortalCourse::HasReleasedRaceBall(int32 Runner) const
{
    return RaceBalls[Runner].State==ERaceTransit::Released;
}

FVector ASpringPortalCourse::RaceViewAnchor() const
{
    return ToWorld({0.,(RailTop+Definition->Exit.Y-24.)*.5});
}

double ASpringPortalCourse::GetRaceViewHeight() const
{
    // Include the exit ring and the apron below it in the vertical frame.
    return (RailTop-Definition->Exit.Y+78.)*GetActorScale3D().Z;
}

bool ASpringPortalCourse::MoveRaceBall(int32 Runner,UPrimitiveComponent& Body,const FVector& Previous,double DeltaSeconds,double BallRadius)
{
    FRaceTransit& Ball=RaceBalls[Runner];
    if(Ball.State==ERaceTransit::Released) return false;
    FMarbleMotion& Motion=Ball.Motion;
    if(Ball.State==ERaceTransit::Approaching)
    {
        const FTransform Frame=GetActorTransform();
        const FVector To=Frame.InverseTransformPosition(Body.GetComponentLocation());
        const double FeedHeight=Definition->IntakeHeight+IntakeLeadIn;
        if(To.Z>FeedHeight) return false;
        const FVector From=Frame.InverseTransformPosition(Previous);
        const double Fraction=From.Z>FeedHeight?FMath::Clamp((From.Z-FeedHeight)/(From.Z-To.Z),0.,1.):0.;
        const double X=FMath::Lerp(From.Y,To.Y,Fraction);
        const double CenterX=X-Definition->Entrance.X;
        const double LaneSide=CenterX<0.?-1.:1.;
        Ball.FeedFrom={X,FeedHeight};
        Ball.FeedTo={LaneSide*FMath::Clamp(FMath::Abs(X),49.,139.),Definition->IntakeHeight};
        const FVector Speed=Frame.InverseTransformVector(Body.GetPhysicsLinearVelocity());
        Motion.Velocity={FMath::Clamp(Speed.Y,-185.,185.),FMath::Clamp(Speed.Z,-625.,-235.)};
        // The chamber solver uses a circle in local space. Keep it large enough on the narrower axis.
        Motion.Radius=BallRadius/FMath::Min(Frame.GetScale3D().Y,Frame.GetScale3D().Z);
        Ball.Collision=Body.GetCollisionEnabled();
        Body.SetSimulatePhysics(false);
        Body.SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Ball.State=ERaceTransit::InChamber;
        DeltaSeconds*=1.-Fraction;
        UE_LOG(LogTemp,Display,TEXT("SPRING PORTAL RACE IN runner=%d x=%.1f"),Runner+1,X);
    }

    const double FeedStep=FMath::Min(DeltaSeconds,IntakeTime-Ball.FeedTime);
    Ball.FeedTime+=FeedStep;
    DeltaSeconds-=FeedStep;
    if(FeedStep>0. || FMath::IsNearlyZero(Motion.Elapsed))
    {
        const double T=FMath::Clamp(Ball.FeedTime/IntakeTime,0.,1.);
        Motion.Position=FMath::Lerp(Ball.FeedFrom,Ball.FeedTo,FMath::SmoothStep(0.,1.,T));
    }
    Advance(Motion,DeltaSeconds,0.);
    Body.SetWorldLocation(ToWorld(Motion.Position),false,nullptr,ETeleportType::TeleportPhysics);
    if(Motion.bThroughPortal)
    {
        Ball.State=ERaceTransit::Released;
        Body.SetCollisionEnabled(Ball.Collision);
        Body.SetSimulatePhysics(true);
        Body.SetPhysicsLinearVelocity(GetActorTransform().TransformVectorNoScale({0.,0.,-270.}));
        ExitFlashUntil=LightClock+.85;
        UE_LOG(LogTemp,Display,TEXT("SPRING PORTAL RACE OUT runner=%d time=%.2f hits=%d"),Runner+1,Motion.Elapsed,Motion.Hits);
    }
    return true;
}

#if WITH_DEV_AUTOMATION_TESTS
bool ASpringPortalCourse::RunAudit()
{
    bool bPassed=Springs.Num()==SpringCount && WindRotors.Num()==Definition->FanPositions.Num() && GetFanCount()>0;
    const FVector2D Entrance=Definition->Entrance, Exit=Definition->Exit;
    const double SideLimit=RailRadius-10.-MarbleRadius, Ceiling=RailTop-MarbleRadius-4.;
    for(const FSpring& Spring:Springs)
    {
        const FVector2D Base=Spring.Center-Spring.Inward*SpringLength;
        const FVector2D Radial(Base.X,FMath::Min(0.,Base.Y));
        bPassed&=FVector2D::DotProduct(Spring.Inward,Radial.GetSafeNormal())<-.999;
    }

    Reset();
    Preview.Position={-40.,Entrance.Y};
    Preview.Velocity={MaxSpeed,0.};
    for(int32 I=0;I<8 && !Preview.bThroughPortal;++I) Step(Preview,0.);
    bPassed&=Preview.bThroughPortal && Preview.Position==Exit && Preview.Hits==0;

    Reset();
    Preview.Position={100.,Ceiling-.1};
    Preview.Velocity={0.,MaxSpeed};
    Step(Preview,0.);
    bPassed&=!Preview.bThroughPortal && Preview.Position.Y==Ceiling && Preview.Velocity.Y<0.;

    const double FanX=Definition->FanPositions[0];
    Preview.Position={FanX,104.};
    Preview.Velocity={0.,300.};
    Step(Preview,0.);
    bPassed&=FMath::IsNearlyEqual(Preview.Velocity.Y,300.-(980.+Definition->WindStrength)*StepSeconds);
    bPassed&=DownwardWind({0.,104.})==0. && DownwardWind({FanX,WindTop+1.})==0.
        && DownwardWind({FanX,WindBottom-1.})==0.;

    for(double Drop:{-126.,-73.,0.,73.,126.})
    {
        Reset();
        Preview.Position.X=Drop;
        Launch();
        while(!Preview.bThroughPortal && Preview.Elapsed<30.)
        {
            Advance(Preview,StepSeconds,0.);
            if(Preview.bThroughPortal) break;
            const FVector2D Radial(Preview.Position.X,FMath::Min(0.,Preview.Position.Y));
            bPassed&=Radial.Size()<=SideLimit+UE_KINDA_SMALL_NUMBER && Preview.Position.Y<=Ceiling;
        }
        bPassed&=Preview.bThroughPortal && Preview.Position==Exit && Preview.Hits>0;
        UE_LOG(LogTemp,Display,TEXT("SPRING PORTAL drop=%g time=%.2f hits=%d cleared=%d"),
            Drop,Preview.Elapsed,Preview.Hits,Preview.bThroughPortal);
    }
    Reset();
    return bPassed;
}
#endif
