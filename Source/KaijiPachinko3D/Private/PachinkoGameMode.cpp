#include "PachinkoGameMode.h"
#include "BogCourseEditorScene.h"
#include "BogEnduranceCourse.h"
#include "BogHudRightRail.h"
#include "SBogMarbleWorkshop.h"
#include "SBogCourseEditor.h"
#include "SpringPortalCourse.h"
#include "SpringPortalCourseDefinition.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/PointLightComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Misc/FileHelper.h"

#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "UnrealClient.h"

namespace
{
const FLinearColor Honey(.98f,.71f,.31f), Aqua(.12f,.90f,.75f), Danger(.96f,.26f,.23f);
const FKey RunnerKeys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,
    EKeys::Seven,EKeys::Eight,EKeys::Nine,EKeys::Zero};
const FKey ToolKeys[]={EKeys::Q,EKeys::W,EKeys::E,EKeys::A,EKeys::S,EKeys::D,EKeys::F,EKeys::H};
constexpr double TimeLimit=360.;
const FVector WorkshopStudioCenter(3820,-10800,1650);

#if WITH_DEV_AUTOMATION_TESTS
constexpr double TrailPreviewTime=1.24;
constexpr int32 TrailPreviewFrames=3;
bool IsTrailPreviewAudit()
{
    static const bool bEnabled=FParse::Param(FCommandLine::Get(),TEXT("BogTrailPreviewAudit"));
    return bEnabled;
}
#endif

UProceduralMeshComponent* MakeFeedbackMesh(AActor& Owner)
{
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_BogFeedback.M_BogFeedback"));
    if(!Material)return nullptr;
    auto* Mesh=NewObject<UProceduralMeshComponent>(&Owner);
    Owner.AddInstanceComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCastShadow(false);
    Mesh->TranslucencySortPriority=3;
    Mesh->SetMaterial(0,Material);
    Mesh->RegisterComponent();
    return Mesh;
}
}

APachinkoGameMode::APachinkoGameMode()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
    DefaultPawnClass=nullptr;
    HUDClass=APachinkoHUD::StaticClass();
}

void APachinkoGameMode::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<APachinkoMachine> It(GetWorld()); It; ++It) { Machine=*It; break; }
    if (!Machine) Machine=GetWorld()->SpawnActor<APachinkoMachine>();
    Machine->Build();
    Machine->SetGlassVisible(bGlass);
    InstallFinaleSpringPortalCourse();
    Camera=GetWorld()->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->SetFieldOfView(51);
    Camera->GetCameraComponent()->bConstrainAspectRatio=false;
    Camera->GetCameraComponent()->bOverrideAspectRatioAxisConstraint=true;
    Camera->GetCameraComponent()->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
    Runners={{TEXT("RUBY"),FLinearColor(1,.044f,.082f)},{TEXT("JADE"),FLinearColor(.075f,.89f,.39f)},
        {TEXT("COBALT"),FLinearColor(.105f,.36f,1)},{TEXT("AMBER"),FLinearColor(1,.61f,.049f)},
        {TEXT("ORCHID"),FLinearColor(.77f,.17f,.98f)},{TEXT("FROST"),FLinearColor(.12f,.88f,1)},
        {TEXT("CORAL"),FLinearColor(1,.32f,.25f)},{TEXT("LIME"),FLinearColor(.64f,.93f,.11f)},
        {TEXT("INDIGO"),FLinearColor(.29f,.21f,.88f)},{TEXT("HONEY"),FLinearColor(.98f,.80f,.20f)},
        {TEXT("ROSE"),FLinearColor(.96f,.30f,.56f)},{TEXT("TEAL"),FLinearColor(.06f,.59f,.55f)},
        {TEXT("COPPER"),FLinearColor(.67f,.31f,.14f)},{TEXT("PEARL"),FLinearColor(.89f,.88f,.79f)},
        {TEXT("SLATE"),FLinearColor(.38f,.49f,.68f)}};
    check(Runners.Num()==BogRunnerCount);
    for (int32 I=0;I<Runners.Num();++I)
    {
        auto* M=UMaterialInstanceDynamic::Create(Machine->RacerMaterial(),this);
        if (M)
        {
            M->SetScalarParameterValue(TEXT("UseTint"),1);
            M->SetVectorParameterValue(TEXT("Tint"),Runners[I].Color*.72f);
        }
        BallMaterials[I]=M;
    }
    BallContact=NewObject<UPhysicalMaterial>(this);
    BallContact->Friction=.27f;
    BallContact->Restitution=.40f;BallContact->Density=7.8f;BallContact->bOverrideRestitutionCombineMode=true;BallContact->RestitutionCombineMode=EFrictionCombineMode::Average;
    bProbe=FParse::Param(FCommandLine::Get(),TEXT("BoardProbe"));
    Props.SetNum(Machine->Slots.Num());
    FParse::Value(FCommandLine::Get(),TEXT("BogSeed="),Seed);
    FParse::Value(FCommandLine::Get(),TEXT("BogSmoke="),SmokeCount);
    FParse::Value(FCommandLine::Get(),TEXT("BogScenario="),Scenario);
    bAB=FParse::Param(FCommandLine::Get(),TEXT("BogAB"));
    bVideo=FParse::Value(FCommandLine::Get(),TEXT("BogVideo="),VideoDir);
    if (bAB) SmokeCount=2;
    bCrownNudgeAudit=SmokeCount>0 && FParse::Param(FCommandLine::Get(),TEXT("BogCrownNudgeAudit"));
    InitRogue();
    InitSkill();
    Items.bEnabled=FParse::Param(FCommandLine::Get(),TEXT("BogInfiniteItems"));
#if WITH_DEV_AUTOMATION_TESTS
    const bool bItemAudit=FParse::Param(FCommandLine::Get(),TEXT("BogInfiniteItemsAudit"));
    Items.bEnabled|=bItemAudit;
#endif
    if (bVideo)
    {
        Selected=5; int32 watch=0; if(FParse::Value(FCommandLine::Get(),TEXT("BogWatch="),watch) && watch>=1 && watch<=Runners.Num()){Selected=watch-1;CameraMode=3;}
        VideoDir=FPaths::ConvertRelativePathToFull(VideoDir);
        IFileManager::Get().MakeDirectory(*VideoDir,true);
        CaptureHandle=UGameViewportClient::OnScreenshotCaptured().AddUObject(this,&APachinkoGameMode::CaptureFrame);
    }
    if (auto* PC=GetWorld()->GetFirstPlayerController())
    {
        PC->bShowMouseCursor=SmokeCount<=0 && !bVideo;
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(Mode);
        PC->SetViewTarget(Camera);
    }
    if(!GUsingNullRHI && !bVideo){
        CoinStream=NewObject<USoundWaveProcedural>(this);CoinStream->SetSampleRate(32000);CoinStream->NumChannels=2;CoinStream->Duration=INDEFINITELY_LOOPING_DURATION;
        CoinSpeaker=UGameplayStatics::SpawnSound2D(this,CoinStream);
    }
    for(int I=0;I<Runners.Num();++I)DefaultColors[I]=Runners[I].Color;
    InitWorkshop();
    WorkshopPersistenceTest();
    SetupFeedback();
    BuildReady(false);
    if(Items.bEnabled)
    {
        bShowWorkshopOnLaunch=false;
        ResetItemRound(false);
    }
#if WITH_DEV_AUTOMATION_TESTS
    if(FParse::Param(FCommandLine::Get(),TEXT("SpringPortalAudit")))
    {
        const bool bPassed=OpenSpringPortalCourse() && SpringPortalCourse->RunAudit();
        UE_LOG(LogTemp,Display,TEXT("SPRING PORTAL AUDIT %s"),bPassed?TEXT("PASS"):TEXT("FAIL"));
        FPlatformMisc::RequestExitWithStatus(false,bPassed?0:1);
        return;
    }
    if(bItemAudit)
    {
        FPlatformMisc::RequestExitWithStatus(false,RunItemAudit()?0:1);
        return;
    }
#endif
    if(FParse::Param(FCommandLine::Get(),TEXT("BogCourseEditor")) && OpenCourseEditor()) return;
    if(FParse::Param(FCommandLine::Get(),TEXT("SpringPortal")) && OpenSpringPortalCourse()) return;
    if (SmokeCount>0)
    {
        ApplyScenario(bAB?0:Scenario);
        StartCountdown(false);
    }
}

void APachinkoGameMode::InstallFinaleSpringPortalCourse()
{
    const auto* Definition=ASpringPortalCourse::LoadDefinition();
    if(Definition)
    {
        const FVector Origin=Machine->RacePoint(300.,LongRun::SpringPortalOrigin,9.6);
        const FVector Up=(Origin-Machine->RacePoint(300.,LongRun::SpringPortalOrigin+100.,9.6)).GetSafeNormal();
        const FQuat Mount=FRotationMatrix::MakeFromXZ(-Machine->BoardNormal(),Up).ToQuat();
        FActorSpawnParameters Spawn;
        Spawn.Name=TEXT("CrownFinale_DowndraftSpringPortal");
        const double Scale=Definition->RaceScale;
        const FTransform Placement(Mount,Origin,{Scale,Scale*Machine->WidthScale,Scale*LongRun::SpringPortalLengthScale});
        auto* Course=GetWorld()->SpawnActor<ASpringPortalCourse>(ASpringPortalCourse::StaticClass(),Placement,Spawn);
        if(Course && Course->Build(*Machine,*Definition,false))
        {
#if WITH_EDITOR
            Course->SetActorLabel(Definition->DisplayName.ToString());
#endif
            FinaleSpringPortalCourse=Course;
            UE_LOG(LogTemp,Display,TEXT("SPRING PORTAL MODULE installed %s lengthScale=%.2f"),
                *Definition->ModuleId.ToString(),LongRun::SpringPortalLengthScale);
            return;
        }
        if(Course) Course->Destroy();
    }
    UE_LOG(LogTemp,Error,TEXT("Spring Portal finale module could not load its definition or models"));
}

bool APachinkoGameMode::OpenSpringPortalCourse()
{
    const auto* Definition=ASpringPortalCourse::LoadDefinition();
    const FTransform Placement(FQuat::Identity,{30000.,0.,0.},{1.,1.,LongRun::SpringPortalPreviewLengthScale});
    auto* Course=GetWorld()->SpawnActor<ASpringPortalCourse>(ASpringPortalCourse::StaticClass(),Placement);
    if(!Definition || !Course || !Course->Build(*Machine,*Definition,true))
    {
        if(Course) Course->Destroy();
        UE_LOG(LogTemp,Error,TEXT("Spring Portal Course could not load its models"));
        SetStatus(TEXT("弹簧传送关缺少模型资源"),false);
        return false;
    }
    SpringPortalCourse=Course;
    bShowWorkshopOnLaunch=false;
    return true;
}

bool APachinkoGameMode::IsInFinaleSpringPortal(int32 Runner) const
{
    return FinaleSpringPortalCourse && Runners.IsValidIndex(Runner) && FinaleSpringPortalCourse->HasRaceBall(Runner);
}

void APachinkoGameMode::TickSpringPortalCourse(float DeltaSeconds)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC) return;
    if(!bVideo && (PC->WasInputKeyJustPressed(EKeys::F5) || PC->WasInputKeyJustPressed(EKeys::Escape)))
    {
        PC->SetViewTarget(Camera);
        PC->bShowMouseCursor=true;
        SpringPortalCourse->Destroy();
        SpringPortalCourse=nullptr;
        return;
    }
    PC->bShowMouseCursor=false;
    if(PC->GetViewTarget()!=SpringPortalCourse) PC->SetViewTarget(SpringPortalCourse);
    if(!bVideo)
    {
        SpringPortalCourse->Frame(*PC,DeltaSeconds);
        return;
    }

    // Advance at the output frame rate so the recording preserves gameplay speed.
    if(FScreenshotRequest::IsScreenshotRequested()) return;
    constexpr double FrameSeconds=1./30.;
    Clock+=FrameSeconds;
    SpringPortalCourse->Frame(*PC,FrameSeconds,true);
    if(SpringPortalCourse->GetPhase()==ASpringPortalCourse::EPhase::Cleared && ResultsAt==0.) ResultsAt=Clock;
    if((ResultsAt>0. && Clock>=ResultsAt+2.) || Clock>=25.)
    {
        const bool bComplete=ResultsAt>0. && FrameNumber>0;
        UE_LOG(LogTemp,Display,TEXT("SPRING PORTAL VIDEO %s frames=%d time=%.2f hits=%d"),
            bComplete?TEXT("PASS"):TEXT("FAIL"),FrameNumber,SpringPortalCourse->GetElapsed(),SpringPortalCourse->GetHits());
        FPlatformMisc::RequestExitWithStatus(false,bComplete?0:1);
        return;
    }
    if(Clock>=.15) FScreenshotRequest::RequestScreenshot(FString(),false,false);
}

void APachinkoGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
    CloseCourseEditor(false);
    RetiringCourseEditor.Reset();
    if (CaptureHandle.IsValid()) UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHandle);
    if(WorkshopScreen&&GEngine&&GEngine->GameViewport)GEngine->GameViewport->RemoveViewportWidgetContent(WorkshopScreen.ToSharedRef());
    WorkshopScreen.Reset();RetiringWorkshop.Reset();
    ClearSkillCard();
    Super::EndPlay(Reason);
}

int32 APachinkoGameMode::UseBudget() const
{
    int32 Sum=0;
    for (const auto& P:Props) Sum+=BogPropCost(P.Kind);
    return Sum;
}

int32 APachinkoGameMode::CountPlaced() const
{
    int32 N=0;
    for (const auto& P:Props) N+=P.Kind!=EBogProp::Empty;
    return N;
}

void APachinkoGameMode::SetStatus(const FString& Text,bool bValid)
{
    Status=Text;
    StatusColor=bValid?Aqua:Danger;
}

bool APachinkoGameMode::Place(int32 At,EBogProp Kind,int32 Angle)
{
    if (Phase!=EBogRacePhase::Build || !Props.IsValidIndex(At)) return false;
    const auto& S=Machine->Slots[At];
    if (Kind!=EBogProp::Empty && (!(S.Mask & (1<<int(Kind)))))
    {
        SetStatus(TEXT("THIS SOCKET DOES NOT SUPPORT THAT PROP"),false);
        return false;
    }
    const int32 Budget=UseBudget()-BogPropCost(Props[At].Kind)+BogPropCost(Kind);
    const int32 Number=CountPlaced()-(Props[At].Kind!=EBogProp::Empty)+(Kind!=EBogProp::Empty);
    if (Budget>6 || Number>3)
    {
        SetStatus(TEXT("LIMIT: 6 POINTS AND 3 PROPS"),false); return false;
    }
    if (Kind!=EBogProp::Empty)
        for (int32 I=0;I<Props.Num();++I)
            if (I!=At && Props[I].Kind!=EBogProp::Empty && Machine->Slots[I].Stage==S.Stage &&
                FVector::DistSquared(Machine->Slots[I].Center,S.Center)<FMath::Square(19.0))
            {
                SetStatus(TEXT("SOCKETS OVERLAP - MOVE ONE PROP"),false); return false;
            }
    int step=Kind==EBogProp::Boost?45:15;int deg=FMath::RoundToInt(double(Angle)/step)*step;Props[At]={Kind,(deg%360+360)%360};
    Machine->SetProp(At,Kind,Props[At].Angle);
    Slot=At;
    SetStatus(Kind==EBogProp::Empty?TEXT("PROP REMOVED - POINTS RETURNED"):
        FString::Printf(TEXT("%s FITTED IN SOCKET %02d"),BogPropName(Kind),At+1));
    UE_LOG(LogTemp,Display,TEXT("BOG BUILD socket=%02d prop=%s angle=%d budget=%d"),At+1,BogPropName(Kind),Props[At].Angle,Budget);
    return true;
}

void APachinkoGameMode::ApplyScenario(int32 Layout)
{
    for (int32 I=0;I<Props.Num();++I) if (Props[I].Kind!=EBogProp::Empty) Place(I,EBogProp::Empty);
    if(Layout){Place(1,EBogProp::Boost,15);Place(0,EBogProp::Hop,0);Place(2,EBogProp::Phase,0);}

}
void APachinkoGameMode::BuildReady(bool bNewSeed)
{
    ClearSkillCard();
    ClearRogueCard();
    if (bNewSeed) ++Round;
    Phase=EBogRacePhase::Build;
    RaceTime=0;DiskSeen=0;BayAcquired=false;CameraTop=CameraTravelVelocity=FilteredSpeed=0;CameraTrace.Reset(); Countdown=0; Winner=INDEX_NONE; Leader=INDEX_NONE; ResultsAt=0; WinPulseUntil=0;
    CrownRunner=INDEX_NONE;
    bCrownNudgeUsed=false;
    CrownSkillNoticeUntil=0.;
    WinnerAt=-1; LastOvertakeAt=-1; LastContactAt=-1; PendingLeader=INDEX_NONE; PendingSince=0;
    Overtakes=Contacts=PropHits=Passes=0; bTrial=false; MoveSource=INDEX_NONE;
    Events.Reset(); Finishers.Reset(); PairCooldown.Reset(); PairPositions.Reset();
    if(FinaleSpringPortalCourse) FinaleSpringPortalCourse->ResetRace();
    for (const auto& Ball:Balls) if (IsValid(Ball.Body)) Ball.Body->GetOwner()->Destroy();
    Balls.Reset();
    RaceComponents.Reset();
    if(!Items.bEnabled) ResetItemRound(false);
    ResolveWorkshopRoster();
    for (auto& R:Runners) { R.Progress=0; R.FinishTime=-1; R.Stage=R.Rank=R.Fork=R.Contacts=0; R.bDNF=false; }
    Machine->SetStartingGate(false);
    Machine->SetSlotCursor(Slot,!Items.bEnabled);
    LastMarker=Slot;
    SetStatus(Items.bEnabled?TEXT("选道具后点击赛道。右键已放道具可撤回。"):
        TEXT("CHOOSE A PROP AND SOCKET. ENTER LOCKS THE COURSE."));
    ActiveSeed=Seed+(bAB?0:(Items.bEnabled?Items.Round-1:Round)*311);
    Machine->SetCourseProps(ActiveSeed);
    if(!Items.bEnabled) BuildCoursePickups();
    Random.Initialize(ActiveSeed);
    FX.Reset(ActiveSeed);CountdownCue=0;
    TArray<int32> Order;
    for(int32 I=0;I<Runners.Num();++I) Order.Add(I);
    for (int32 I=Order.Num()-1;I>0;--I) Order.Swap(I,Random.RandRange(0,I));
    auto* SphereMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    for (int32 I=0;I<Runners.Num();++I)
    {
        const int32 Lane=Order[I];
        const double Offset=FMath::Lerp(-1.23,1.23,double(Lane)/(Order.Num()-1));
        const int32 Start=2;
        const FVector P=Machine->Entry(Offset,Random.FRandRange(-2.5f,2.5f));
        auto* A=GetWorld()->SpawnActor<AActor>();
        auto* Body=NewObject<USphereComponent>(A);
        A->SetRootComponent(Body);
        A->AddInstanceComponent(Body);
        Body->SetMobility(EComponentMobility::Movable);
        Body->SetSphereRadius(Machine->RunnerRadius(I));
        Body->SetWorldLocation(P);
        Body->SetCollisionProfileName(TEXT("PhysicsActor"));
        Body->SetCollisionObjectType(BogMarbleChannel);
        Body->SetGenerateOverlapEvents(false);
        const auto& Stats=Machine->RunnerStats(I);
        auto* mat=NewObject<UPhysicalMaterial>(Body);mat->Restitution=Stats.Restitution();mat->Friction=Stats.Friction();
        mat->bOverrideRestitutionCombineMode=true;mat->RestitutionCombineMode=EFrictionCombineMode::Multiply;Body->SetPhysMaterialOverride(mat);
        Body->SetLinearDamping(.008f);
        Body->SetAngularDamping(.045f);
        Body->BodyInstance.bUseCCD=true;
        Body->SetNotifyRigidBodyCollision(true);
        Body->OnComponentHit.AddDynamic(this,&APachinkoGameMode::OnBallHit);
        Body->RegisterComponent();
        RaceComponents.Add(Body);

        auto* display=NewObject<USceneComponent>(A);
        A->AddInstanceComponent(display);
        display->SetupAttachment(Body);
        display->RegisterComponent();
        auto* V=NewObject<UStaticMeshComponent>(A);
        A->AddInstanceComponent(V);
        V->SetupAttachment(display);
        V->SetStaticMesh(SphereMesh);
        V->SetRelativeScale3D(FVector(Machine->RunnerRadius(I)/50.0));
        const bool bPainted=Runners[I].Spec.Id.IsValid()&&!GUsingNullRHI;
        V->SetMaterial(0,BallMaterials[I]);
        if(bPainted&&BogMarblePaint::Material()){
            auto* Paint=UMaterialInstanceDynamic::Create(BogMarblePaint::Material(),V);
            BogMarblePaint::Apply(Paint,BogMarblePaint::Bake(Runners[I].Spec));
            V->SetMaterial(0,Paint);
        }
        V->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        V->SetGenerateOverlapEvents(false);
        V->SetCastShadow(false);
        V->RegisterComponent();
        RaceComponents.Add(display);RaceComponents.Add(V);
        // Narrow asymmetric enamel stripes rotate with the body; the solid sphere is the only ball collider.
        if(!bPainted){
        auto* rings=NewObject<UProceduralMeshComponent>(A);rings->SetupAttachment(display);
        A->AddInstanceComponent(rings);
        rings->SetRelativeRotation(FRotator(35+I*7,12*I,18));rings->SetCollisionEnabled(ECollisionEnabled::NoCollision);rings->SetCastShadow(false);
        rings->RegisterComponent();
        RaceComponents.Add(rings);
        TArray<FVector> verts,norms;TArray<int32> indices;TArray<FVector2D> uv;TArray<FLinearColor> cols;
        for(int band=0;band<2;++band)for(int j=0;j<32;++j){
            int k=verts.Num();double a=j*UE_TWO_PI/32.,c=(j+1)*UE_TWO_PI/32.;
            for(int q=0;q<4;++q){
                double ang=q==1||q==2?c:a;double lat=(band?.33:-.15)+(q>=2?(band?.06:.16):0.);
                FVector normal(FMath::Cos(ang)*FMath::Cos(lat),FMath::Sin(ang)*FMath::Cos(lat),FMath::Sin(lat));
                norms.Add(normal);verts.Add(normal*(Machine->RunnerRadius(I)+.035));uv.Add(FVector2D::ZeroVector);
                cols.Add(j>3&&j<7?FLinearColor(.12f,.11f,.09f):FLinearColor(.98f,.88f,.61f));
            }
            indices.Append({k,k+2,k+1,k,k+3,k+2});
        }
        rings->CreateMeshSection_LinearColor(0,verts,indices,norms,uv,cols,{},false,true);
        rings->SetMaterial(0,Machine->BandMaterial());
        }
        Balls.Add({Body,I,Start,0,0,0,P});Balls.Last().Visual=display;Balls.Last().Sphere=Body;Balls.Last().Skin=V;
    }
    EyeVelocity=FocusVelocity=FVector::ZeroVector;
    if(Camera)UpdateCamera(0);
}

void APachinkoGameMode::StartCountdown(bool bTest)
{
    if (Phase!=EBogRacePhase::Build || WorkshopScreen) return;
    bTrial=bTest;
    Phase=EBogRacePhase::Countdown;
    Countdown=SmokeCount>0?.22:3.0;
    Items.bPreview=false;
    Machine->SetSlotCursor(INDEX_NONE,false);
    SetStatus(TEXT("COURSE LOCKED - STAND BY"));
}

void APachinkoGameMode::Release()
{
    Phase=EBogRacePhase::Racing;ReleaseClock=Clock;CoinSound(440.,.22,0.,.14);CoinSound(660.,.10,0.,.22);
    if(!bVideo || CameraMode!=3) CameraMode=0;
    FollowYaw=FollowPitch=0.f;
#if WITH_DEV_AUTOMATION_TESTS
    if(bVideo)
    {
        FParse::Value(FCommandLine::Get(),TEXT("BogCaptureYaw="),FollowYaw);
        FParse::Value(FCommandLine::Get(),TEXT("BogCapturePitch="),FollowPitch);
        FollowYaw=FMath::Clamp(FollowYaw,-32.f,32.f);
        FollowPitch=FMath::Clamp(FollowPitch,-30.f,36.f);
    }
#endif
    FollowZoom=1.;
    Machine->SetStartingGate(true);
    FeedbackCue(EBogCue::Start,FVector::ZeroVector,Aqua);
    for(auto& b:Balls){
        if(!IsValid(b.Body)){Runners[b.Runner].bDNF=true;continue;}
        b.Previous=b.Body->GetComponentLocation();b.Body->SetSimulatePhysics(true);
        b.Body->SetMassOverrideInKg(NAME_None,Machine->RunnerMass(b.Runner),true); b.Body->WakeAllRigidBodies();
    }
    StartItemRace();
    if(!Items.bEnabled)
    {
        ReleaseRogueCard(bTrial);
        ReleaseSkillCard();
    }
    CrownRunner=Skill.Card?Skill.Owner:Selected;
    if(bCrownNudgeAudit && TryCrownNudge()) ++SmokeFails;
    if(bProbe)StartProbe();
    BeginWorkshopBench();
    PushEvent(TEXT("GATE RELEASED"),TEXT("Six marbles / gravity start"),Aqua);
    UE_LOG(LogTemp,Display,TEXT("BOG RELEASE seed=%d balls=%d props=%d g=%.2f"),ActiveSeed,Balls.Num(),CountPlaced(),GetWorld()->GetGravityZ());
}
void APachinkoGameMode::OnBallHit(UPrimitiveComponent* Self,AActor*,UPrimitiveComponent* Other,FVector impulse,const FHitResult& hit)
{
    if(Phase!=EBogRacePhase::Racing||!Other)return;
    auto* a=Balls.FindByPredicate([&](const auto& b){return b.Body==Self;});if(!a||Runners[a->Runner].Rank)return;
    if(!(DiskSeen&(1<<a->Runner)) && Other->ComponentHasTag(TEXT("Crux1"))){
        DiskSeen|=1<<a->Runner;UE_LOG(LogTemp,Display,TEXT("SPRINT DISK1 ball=%s t=%.5f"),Runners[a->Runner].Name,RaceTime);}
    double impact=impulse.Size();
    if(impact>1.){
        if(!a->bHitCourseObstacle && Machine->RaceFeatureId(Other)!=INDEX_NONE)
        {
            a->bHitCourseObstacle=true;
            UE_LOG(LogTemp,Display,TEXT("COURSE FIRST OBSTACLE runner=%d t=%.3f y=%.1f"),
                a->Runner+1,RaceTime,Machine->Coordinate(Self->GetComponentLocation()).Y);
        }
        const int32 Tier=Machine->CrownObstacleTier(Other);
        if(Tier!=INDEX_NONE && !(a->CrownObstacleHits&(1u<<Tier))){
            a->CrownObstacleHits|=1u<<Tier;
            UE_LOG(LogTemp,Display,TEXT("CROWN OBSTACLE seed=%d ball=%s tier=%d kind=%s t=%.3f"),
                ActiveSeed,Runners[a->Runner].Name,Tier+1,*Other->ComponentTags[0].ToString(),RaceTime);
        }
    }
    FeedbackContact(a->Runner,Self,Other,impact,hit);
    ItemContact(a->Runner,Other,impulse,hit);
    if(impact>24. && Clock-AudioLast[a->Runner]>.105 && IsInCameraShot(Self->GetComponentLocation())){
        AudioLast[a->Runner]=Clock;double hz=Other->ComponentHasTag(TEXT("CopperDrum"))?219.:Other->ComponentHasTag(TEXT("Peg"))?1230.:Other->ComponentHasTag(TEXT("Bumper"))?392.:628.;
        CoinSound(hz*(1.+.024*a->Runner),FMath::Clamp(impact/780.,.037,.21),FMath::Clamp((Machine->Coordinate(Self->GetComponentLocation()).X-300.)/320.,-1.,1.),hz>1000?.057:.082);
    }
    const double beforeSpring=Machine->LastSpringTime(a->Runner);
    Machine->Drum(Self,Other,a->Runner);
    if(bFeedback&&Machine->LastSpringTime(a->Runner)>beforeSpring&&Clock-FX.LastSpring>.65&&IsInCameraShot(Self->GetComponentLocation())){
        FX.LastSpring=Clock;FeedbackCue(EBogCue::Spring,Self->GetComponentLocation(),Aqua,a->Runner);
    }
    Machine->Landing(Self,Other,a->Runner,hit.ImpactNormal);
    HitRogue(a->Runner,Other,hit.ImpactNormal,impact);
    int at;
    if(Machine->IsProp(Other,at)){
        Machine->Contact(Other,a->Runner);
        if(!(a->UsedProps&(1u<<at))){
            a->UsedProps|=1u<<at;++PropHits;
            UE_LOG(LogTemp,Display,TEXT("LAYER TOOL ball=%s socket=%s part=%s time=%.3f"),Runners[a->Runner].Name,*Machine->Slots[at].Label,BogPropName(Props[at].Kind),RaceTime);
            PushEvent(FString::Printf(TEXT("%s / %s"),Runners[a->Runner].Label(),BogPropName(Props[at].Kind)),TEXT("Physical contact"),Aqua);
        }
    }
    if(impulse.SizeSquared()<1.)return;
    auto* b=Balls.FindByPredicate([&](const auto& t){return t.Body==Other;});
    if(b && !Runners[b->Runner].Rank){
        int key=FMath::Min(a->Runner,b->Runner)*BogRunnerCount+FMath::Max(a->Runner,b->Runner);
        if(const double* prev=PairCooldown.Find(key);prev && RaceTime-*prev<.18)return;
        PairCooldown.Add(key,RaceTime);++Contacts;++Runners[a->Runner].Contacts;++Runners[b->Runner].Contacts;
        if(RaceTime-LastContactAt>1.){LastContactAt=RaceTime;PushEvent(FString::Printf(TEXT("%s / %s"),Runners[a->Runner].Label(),Runners[b->Runner].Label()),TEXT("Marble contact"),Honey);}
    } else if(RaceTime>a->LastImpact+.20 && Other->ComponentTags.Num()){
        a->LastImpact=RaceTime;
        UE_LOG(LogTemp,Display,TEXT("LAYER IMPACT ball=%s surface=%s t=%.3f z=%.1f impulse=%.1f"),
            Runners[a->Runner].Name,*Other->ComponentTags[0].ToString(),RaceTime,hit.ImpactPoint.Z,impulse.Size());
    }
}
bool APachinkoGameMode::CrownNudgeTarget(FVector& Target) const
{
    if(Phase!=EBogRacePhase::Racing || Skill.Phase==EBogSkillPhase::Aiming
        || bCrownNudgeUsed || !RogueAlive(CrownRunner)) return false;
    const auto& B=Balls[CrownRunner];
    return B.CrownPort==EBogCrownPort::None
        && Machine->CrownNudgeTarget(B.Body->GetComponentLocation(),Target);
}

bool APachinkoGameMode::TryCrownNudge()
{
    FVector Target;
    if(!CrownNudgeTarget(Target)) return false;

    auto& Body=*Balls[CrownRunner].Body;
    const FVector Normal=FVector(.104528463,0,-.994521895);
    const FVector Offset=FVector::VectorPlaneProject(Target-Body.GetComponentLocation(),Normal);
    const FVector Velocity=FVector::VectorPlaneProject(Body.GetPhysicsLinearVelocity(),Normal);
    const FVector Desired=(Offset*4.4).GetClampedToMaxSize(185.);
    const FVector Nudge=(Desired-Velocity).GetClampedToMaxSize(210.);
    Body.AddImpulse(Nudge,NAME_None,true);
    bCrownNudgeUsed=true;
    CoinSound(988.,.24,0.,.20);
    UE_LOG(LogTemp,Display,TEXT("CROWN NUDGE seed=%d ball=%s t=%.3f impulse=%.1f"),
        ActiveSeed,Runners[CrownRunner].Name,RaceTime,Nudge.Size());
    return true;
}

void APachinkoGameMode::UpdatePhysics(float Dt)
{
    struct FCross {int Runner;double Fraction;};TArray<FCross> NewFinish;int Candidate=INDEX_NONE;
    if(ProbeBody)SampleProbe(Dt);
    TickWorkshopBench(Dt);
    ItemStep(Dt);
    if(!Items.bEnabled)
    {
        TickRogue(Dt);
        SkillTick(Dt);
    }
    for(auto& B:Balls)
    {
        auto& r=Runners[B.Runner];if(r.Rank||r.bDNF)continue;
        if(!IsValid(B.Body)){
            r.bDNF=true;
            UE_LOG(LogTemp,Warning,TEXT("BOG runner removed from world: %s"),r.Name);
            continue;
        }
        auto world=B.Body->GetComponentLocation(),p=Machine->Coordinate(world),prev=Machine->Coordinate(B.Previous);
        const FVector beforeStep=world;
        const double oldY=p.Y;
        const bool bPortalTransit=FinaleSpringPortalCourse && FinaleSpringPortalCourse->MoveRaceBall(
            B.Runner,*B.Body,B.Previous,Dt,B.Sphere->GetScaledSphereRadius());
        if(!bPortalTransit && !ItemMotion(B.Runner,Dt)) Machine->CoinStep(B.Body,B.Runner,prev,p,Dt);
        world=B.Body->GetComponentLocation();p=Machine->Coordinate(world);
        if(!bPortalTransit && p.Y<oldY-100.){
            FeedbackCue(EBogCue::Return,beforeStep,r.Color,B.Runner);
            ReturnRogue(B.Runner,beforeStep);
            world=B.Body->GetComponentLocation();p=Machine->Coordinate(world);
        }
        int fields=Machine->FieldMask(B.Runner);for(int i=0;i<Props.Num();++i)if((fields&(1<<i))&&!(B.UsedProps&(1u<<i))){
            B.UsedProps|=1u<<i;++PropHits;
            FeedbackCue(Props[i].Kind==EBogProp::Phase?EBogCue::Jet:Props[i].Kind==EBogProp::Trigger?EBogCue::Glue:EBogCue::Wind,
                Props[i].Kind==EBogProp::Boost?world:Machine->Slots[i].Center,r.Color,B.Runner);
            PushEvent(FString::Printf(TEXT("%s / %s"),r.Label(),BogPropName(Props[i].Kind)),TEXT("Field entered"),Aqua);}
        r.Progress=p.Y*.49;
        if(B.CrownPort==EBogCrownPort::None && p.Y>=Machine->Boundary(6)){
            double Fraction;
            B.CrownPort=Machine->CrossCrownPort(B.Previous,world,Fraction);
            if(B.CrownPort!=EBogCrownPort::None){
                const TCHAR* Port=B.HasCrownMark()?TEXT("GOLD"):
                    B.CrownPort==EBogCrownPort::Blue?TEXT("BLUE"):TEXT("CENTER");
                UE_LOG(LogTemp,Display,TEXT("CROWN PORT seed=%d ball=%s port=%s t=%.3f"),
                    ActiveSeed,r.Name,Port,RaceTime-Dt+Dt*Fraction);
            }
        }
        while(B.LastCell+1<Machine->CellCount()){
            int next=B.LastCell+1;double lip=Machine->CellStart(next);
            if(prev.Y>=lip||p.Y<lip)break;
            B.LastCell=next;
            if(B.Runner==Skill.Owner && next==LongRun::FinalDiskCell && CrownSkillNoticeUntil==0.
                && Skill.Card && Skill.Charge && Skill.Phase==EBogSkillPhase::Ready){
                CrownSkillNoticeUntil=RaceTime+1.6;
                UE_LOG(LogTemp,Display,TEXT("FINAL SKILL CUE seed=%d card=%d ball=%s t=%.3f window=1.60"),
                    ActiveSeed,Skill.Card,r.Name,RaceTime);
            }
            UE_LOG(LogTemp,Display,TEXT("ENDURANCE CELL seed=%d ball=%s id=%d kind=%s time=%.3f x=%.1f d=%.1f"),
                ActiveSeed,r.Name,next,Machine->CellName(next),RaceTime-Dt+Dt*(lip-prev.Y)/(p.Y-prev.Y),p.X,p.Z);}
        while(B.Checks<6){
            double threshold=Machine->Boundary(B.Checks+1);
            if(prev.Y>=threshold||p.Y<threshold)break;
            ++B.Checks;r.Stage=B.Checks;
            if(bFeedback&&r.Stage>FX.Stage)FeedbackCue(EBogCue::Sector,world,r.Color,r.Stage);
            UE_LOG(LogTemp,Display,TEXT("LAYER CROSS seed=%d ball=%s boundary=%d t=%.3f mapX=%.1f speed=%.1f"),
                ActiveSeed,r.Name,B.Checks,RaceTime-Dt+Dt*(threshold-prev.Y)/(p.Y-prev.Y),p.X,B.Body->GetPhysicsLinearVelocity().Size());
        }
        double frac=0;
        if(FinaleSpringPortalCourse && FinaleSpringPortalCourse->HasReleasedRaceBall(B.Runner) &&
            B.LastCell==Machine->CellCount()-1 && B.Checks==6 && Machine->Goal(prev,p,frac)) NewFinish.Add({B.Runner,frac});
        if(p.Y>Machine->Boundary(7)+50 || (p.Y<Machine->Boundary(6)-35 && (p.Z< -12 || p.Z>32 || p.X< -15 || p.X>615)) || FMath::Abs(p.Z)>Machine->CabinetFrontDepth || FMath::Abs(p.X-300)>490){
            r.bDNF=true;
            B.Body->SetSimulatePhysics(false);
            B.Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            B.Body->GetOwner()->SetActorHiddenInGame(true);
            UE_LOG(LogTemp,Warning,TEXT("LAYER ESCAPE ball=%s point=%s"),r.Name,*p.ToCompactString());
        }
        B.Previous=world;if(!r.bDNF && (Candidate==INDEX_NONE||r.Progress>Runners[Candidate].Progress))Candidate=B.Runner;
    }

    NewFinish.Sort([](const auto& A,const auto& B){return A.Fraction==B.Fraction?A.Runner<B.Runner:A.Fraction<B.Fraction;});
    for (const auto& F:NewFinish)
    {
        auto& R=Runners[F.Runner];
        R.FinishTime=FMath::Max(0.,RaceTime-Dt+Dt*F.Fraction);
        R.Stage=7;
        R.Rank=1+Finishers.Num();
        if (!Finishers.IsEmpty() && FMath::Abs(R.FinishTime-Runners[Finishers.Last()].FinishTime)<1.e-6)
            R.Rank=Runners[Finishers.Last()].Rank;
        Finishers.Add(F.Runner);
        FeedbackCue(Winner==INDEX_NONE?EBogCue::Crown:EBogCue::Finish,Balls[F.Runner].Body->GetComponentLocation(),R.Color,R.Rank);
        CoinSound(R.Rank==1?784.:528.,.31,0.,.29);if(R.Rank==1){CoinSound(988.,.18,-.15,.40);CoinSound(1175.,.15,.15,.52);}
        if (Winner==INDEX_NONE)
        {
            Winner=F.Runner; WinnerAt=RaceTime; WinPulseUntil=Clock+2.45;
            PushEvent(FString::Printf(TEXT("%s WINS"),R.Label()),TEXT("First across. The field is still racing."),R.Color);
        }
        else PushEvent(FString::Printf(TEXT("P%d / %s FINISHES"),R.Rank,R.Label()),
            FString::Printf(TEXT("+%.2fs / %d of %d across"),R.FinishTime-Runners[Winner].FinishTime,Finishers.Num(),Runners.Num()),R.Color);
        UE_LOG(LogTemp,Display,TEXT("BOG FINISH seed=%d position=%d ball=%s t=%.4f checkpoints=6"),ActiveSeed,R.Rank,R.Name,R.FinishTime);
    }
    if (Candidate!=INDEX_NONE && Runners[Candidate].Rank)
    {
        Candidate=INDEX_NONE;
        for (int32 I=0;I<Runners.Num();++I)
            if (!Runners[I].Rank && !Runners[I].bDNF && (Candidate==INDEX_NONE || Runners[I].Progress>Runners[Candidate].Progress)) Candidate=I;
    }
    if (Candidate!=INDEX_NONE)
    {
        if (Leader==INDEX_NONE || Runners[Leader].Rank) { Leader=Candidate; PendingLeader=INDEX_NONE; }
        else if (Candidate==Leader) PendingLeader=INDEX_NONE;
        else if (PendingLeader!=Candidate) { PendingLeader=Candidate; PendingSince=RaceTime; }
        else if (RaceTime-PendingSince>.17)
        {
            const int32 Prev=Leader; Leader=Candidate; PendingLeader=INDEX_NONE;
            if (RaceTime>1.2 && Finishers.IsEmpty())
            {
                ++Overtakes; LastOvertakeAt=RaceTime;
                FeedbackCue(EBogCue::Lead,Balls[Leader].Body->GetComponentLocation(),Runners[Leader].Color,Leader);
                PushEvent(FString::Printf(TEXT("%s PASSES %s"),Runners[Leader].Label(),Runners[Prev].Label()),
                    FString::Printf(TEXT("Lead change / Sector %02d"),Runners[Leader].Stage+1),Runners[Leader].Color);
                UE_LOG(LogTemp,Display,TEXT("BOG LEAD ball=%s passes=%s t=%.3f"),Runners[Leader].Name,Runners[Prev].Name,RaceTime);
            }
        }
    }
    CountPasses();
    if (Runners.FilterByPredicate([](const auto& R){return !R.Rank && !R.bDNF;}).IsEmpty() || RaceTime>=TimeLimit)
        ResolveResults();
}

void APachinkoGameMode::CountPasses()
{
    if (RaceTime<.85) return;
    for (int32 I=0;I<Runners.Num();++I)
        for (int32 J=I+1;J<Runners.Num();++J)
        {
            if (Runners[I].Rank || Runners[J].Rank || Runners[I].bDNF || Runners[J].bDNF) continue;

            const double Gap=Runners[I].Progress-Runners[J].Progress;
            if (FMath::Abs(Gap)<4.5) continue;
            const int32 First=Gap>0 ? I : J, Other=Gap>0 ? J : I;
            const int32 Key=I*BogRunnerCount+J;
            if (const int32* Prior=PairPositions.Find(Key); Prior && *Prior!=First)
            {
                ++Passes;
                UE_LOG(LogTemp,Display,TEXT("BOG PASS ball=%s passes=%s sector=%d t=%.3f"),
                    Runners[First].Name,Runners[Other].Name,Runners[First].Stage+1,RaceTime);
                if (RaceTime-LastOvertakeAt>.64 && Finishers.IsEmpty())
                {
                    LastOvertakeAt=RaceTime;
                    PushEvent(FString::Printf(TEXT("%s PASSES %s"),Runners[First].Label(),Runners[Other].Label()),
                        FString::Printf(TEXT("Position gained / Sector %02d"),Runners[First].Stage+1),Runners[First].Color);
                }
            }
            PairPositions.Add(Key,First);
        }
}

void APachinkoGameMode::ResolveResults()
{
    Phase=EBogRacePhase::Results;
    ResultsAt=Clock;
    SettleItemRace();
    if(!Items.bEnabled)
    {
        OfferSkillCards();
        OfferRogueCards();
    }
    FString Order, Lanes;
    for (int32 I:Finishers) Order+=(Order.IsEmpty()?TEXT(""):TEXT(","))+FString(Runners[I].Name);
    for (auto& R:Runners)
    {
        if (!R.Rank) R.bDNF=true;
        Lanes+= R.Fork>0?TEXT("F"):(R.Fork<0?TEXT("R"):TEXT("-"));
    }
    for (const auto& B:Balls)
        if (!Runners[B.Runner].Rank && IsValid(B.Body))
            UE_LOG(LogTemp,Warning,TEXT("BOG DNF %s at %s velocity=%s point=%d checks=%d"),
                Runners[B.Runner].Name,*B.Body->GetComponentLocation().ToCompactString(),
                *B.Body->GetPhysicsLinearVelocity().ToCompactString(),B.Point,B.Checks);
    UE_LOG(LogTemp,Display,TEXT("CROWN PAYOUT seed=%d winner=%s mark=%d multiplier=%d"),
        ActiveSeed,Winner==INDEX_NONE?TEXT("NONE"):Runners[Winner].Name,
        Winner==INDEX_NONE?0:int32(Balls[Winner].HasCrownMark()),Winner==INDEX_NONE?0:(Balls[Winner].HasCrownMark()?5:3));
    UE_LOG(LogTemp,Display,TEXT("BOG RESULT seed=%d finished=%d/%d time=%.2f contacts=%d overtakes=%d passes=%d props=%d lanes=%s order=%s"),
        ActiveSeed,Finishers.Num(),Runners.Num(),RaceTime,Contacts,Overtakes,Passes,PropHits,*Lanes,*Order);
}

void APachinkoGameMode::PushEvent(FString Title,FString Detail,FLinearColor Color)
{
    if (!Events.IsEmpty() && Events[0].Title==Title)
    {
        Events[0]={MoveTemp(Title),MoveTemp(Detail),Color};
        return;
    }
    Events.Insert({MoveTemp(Title),MoveTemp(Detail),Color},0);
    if (Events.Num()>4) Events.SetNum(4);
}

void APachinkoGameMode::CaptureFrame(int32 Width,int32 Height,const TArray<FColor>& Pixels)
{
    if (!bVideo || Width<=0 || Height<=0 || Pixels.Num()!=Width*Height) return;
    if(bRogueClip)
    {
        if(bRogueClipFlushed) return;
        FRogueCapturedFrame Frame{Clock,{}};
        if(FImageUtils::CompressImage(Frame.Jpeg,TEXT("jpg"),FImageView(Pixels.GetData(),Width,Height),88))
        {
            RogueCapturedFrames.Add(MoveTemp(Frame));
            const double Earliest=(RogueClipAt<0.?Clock:RogueClipAt)-2.05;
            while(!RogueCapturedFrames.IsEmpty() && RogueCapturedFrames[0].Clock<Earliest) RogueCapturedFrames.RemoveAt(0);
        }
        return;
    }
    const FString Path=VideoDir/FString::Printf(TEXT("bog_%05d.jpg"),FrameNumber);
    if (FImageUtils::SaveImageByExtension(*Path,FImageView(Pixels.GetData(),Width,Height),91)){CaptureTimes.Add(Clock);++FrameNumber;}
}

void APachinkoGameMode::UpdateInput(APlayerController& PC,float Dt)
{
    if (PC.GetViewTarget()!=Camera) PC.SetViewTarget(Camera);
    if (WorkshopScreen||SmokeCount>0||bVideo) return;
    if(bShowWorkshopOnLaunch){
        bShowWorkshopOnLaunch=false;
        if(Phase==EBogRacePhase::Build && !bWorkshopAudit && !bSkillSweep &&
            !FParse::Param(FCommandLine::Get(),TEXT("unattended"))){
            OpenWorkshop();
            if(WorkshopScreen)return;
        }
    }
    const bool bRace=Phase==EBogRacePhase::Racing;
    if(Phase!=EBogRacePhase::Results && (!bRace || Skill.Phase!=EBogSkillPhase::Aiming)){
        const bool bOrbit=PC.IsInputKeyDown(EKeys::MiddleMouseButton);
        const int32 Wheel=int32(PC.WasInputKeyJustPressed(EKeys::MouseScrollDown))-
            int32(PC.WasInputKeyJustPressed(EKeys::MouseScrollUp));
        if(bOrbit||Wheel){
            constexpr float YawPerPixel=.72f, PitchPerPixel=.60f;
            float X=0.f,Y=0.f;
            if(bOrbit) PC.GetInputMouseDelta(X,Y);
            const float PitchDelta=-Y*PitchPerPixel;
            if(bRace){
                FollowYaw=FMath::Clamp(FollowYaw+X*YawPerPixel,-32.f,32.f);
                FollowPitch=FMath::Clamp(FollowPitch+PitchDelta,-30.f,36.f);
                FollowZoom=FMath::Clamp(FollowZoom*FMath::Pow(1.13,double(Wheel)),.78,2.10);
            }else{
                CameraMode=2;
                const bool bPan=PC.IsInputKeyDown(EKeys::LeftShift)||PC.IsInputKeyDown(EKeys::RightShift);
                if(bPan)
                    OrbitCenter=FMath::Clamp(OrbitCenter-Y*OrbitZoom*.002,0.,1.);
                else{
                    OrbitYaw=FMath::UnwindDegrees(OrbitYaw+X*YawPerPixel);
                    OrbitPitch=FMath::Clamp(OrbitPitch+PitchDelta,-65.f,78.f);
                }
                constexpr double MinOrbitZoom=.045*LongRun::OriginalGoal/LongRun::GoalY;
                OrbitZoom=FMath::Clamp(OrbitZoom*FMath::Pow(1.18,double(Wheel)),MinOrbitZoom,1.50);
            }
        }
    }
    if (!Items.bEnabled && (RogueResultsInput(PC) || SkillResultsInput(PC))) return;
    if (bRace){
        if(Items.bEnabled) ItemRaceInput(PC);
        else
        {
            const bool WasAiming=Skill.Phase==EBogSkillPhase::Aiming;
            SkillUpdateInput(PC);
            if(WasAiming || Skill.Phase==EBogSkillPhase::Aiming)return;
        }
        if(PC.WasInputKeyJustPressed(EKeys::E)) TryCrownNudge();
    }
    if (Phase==EBogRacePhase::Build){
        if(PC.WasInputKeyJustPressed(EKeys::F5)){OpenSpringPortalCourse();return;}
        if(PC.WasInputKeyJustPressed(EKeys::F6)){SetInfiniteItems(!Items.bEnabled);return;}
        if(PC.WasInputKeyJustPressed(EKeys::F7)){OpenWorkshop();return;}
        if(PC.WasInputKeyJustPressed(EKeys::F9)){OpenCourseEditor();return;}
        if(CameraMode!=1 && CameraMode!=2 && PC.WasInputKeyJustPressed(EKeys::LeftMouseButton)){
            int W=0,H=0;float X=0,Y=0;PC.GetViewportSize(W,H);
            float S=FMath::Clamp(H/900.f,.68f,1.55f);
            if(PC.GetMousePosition(X,Y)&&Y>=16*S&&Y<=70*S){
                const float CenterX=X-W*.5f;
                if(CenterX>=-248*S && CenterX<=40*S){OpenWorkshop();return;}
                if(CenterX>=48*S && CenterX<=248*S){OpenCourseEditor();return;}
            }
        }
    }
    if(Phase==EBogRacePhase::Build){
        const bool bShift=PC.IsInputKeyDown(EKeys::LeftShift)||PC.IsInputKeyDown(EKeys::RightShift);
        for(int32 I=0;I<UE_ARRAY_COUNT(RunnerKeys);++I){
            const int32 Runner=I+(bShift?UE_ARRAY_COUNT(RunnerKeys):0);
            if(Runners.IsValidIndex(Runner) && PC.WasInputKeyJustPressed(RunnerKeys[I])) Selected=Runner;
        }
    }
    if (!bRace){
        if (PC.WasInputKeyJustPressed(EKeys::F1)) CameraMode=0;
        if (PC.WasInputKeyJustPressed(EKeys::F2)) CameraMode=1;
        if (PC.WasInputKeyJustPressed(EKeys::F3)){
            CameraMode=2;
            OrbitCenter=.5;
            OrbitZoom=1.;
        }
        if (PC.WasInputKeyJustPressed(EKeys::F4)) CameraMode=3;
    }
    if (PC.WasInputKeyJustPressed(EKeys::F8)) bImpactMotion=!bImpactMotion;
    if (PC.WasInputKeyJustPressed(EKeys::G)) { bGlass=!bGlass; Machine->SetGlassVisible(bGlass); }
    if (PC.WasInputKeyJustPressed(EKeys::R))
    {
        if(!Items.bEnabled) { BuildReady(!bTrial);return; }
        if(Phase==EBogRacePhase::Results)
        {
            ResetItemRound(true);
            BuildReady(false);
            return;
        }
    }
    if (!bRace && CameraMode==2)
    {
        OrbitYaw=FMath::UnwindDegrees(OrbitYaw+(int32(PC.IsInputKeyDown(EKeys::Right))-int32(PC.IsInputKeyDown(EKeys::Left)))*Dt*65);
        OrbitPitch=FMath::Clamp(OrbitPitch+(int32(PC.IsInputKeyDown(EKeys::Up))-int32(PC.IsInputKeyDown(EKeys::Down)))*Dt*52,-65.f,78.f);
    }
    if(Items.bEnabled)
    {
        if(Phase==EBogRacePhase::Build) ItemBuildInput(PC);
        else if(Phase==EBogRacePhase::Countdown && PC.WasInputKeyJustPressed(EKeys::Escape) && Clock<Items.PrepUntil)
        {
            Phase=EBogRacePhase::Build;
            Countdown=0.;
            CountdownCue=0;
            SetStatus(TEXT("已取消锁定，可以继续摆放或撤回"));
        }
        return;
    }
    if (Phase!=EBogRacePhase::Build) { Hover=INDEX_NONE; return; }
    for (int32 I=0;I<UE_ARRAY_COUNT(ToolKeys);++I) if (PC.WasInputKeyJustPressed(ToolKeys[I])) Tool=EBogProp(I+1);
    if (PC.WasInputKeyJustPressed(EKeys::Z)) Slot=(Slot+Props.Num()-1)%Props.Num();
    if (PC.WasInputKeyJustPressed(EKeys::X)) Slot=(Slot+1)%Props.Num();
    if (PC.WasInputKeyJustPressed(EKeys::Delete) || PC.WasInputKeyJustPressed(EKeys::BackSpace)) Place(Slot,EBogProp::Empty);
    if (PC.WasInputKeyJustPressed(EKeys::C) && Props[Slot].Kind!=EBogProp::Empty)
        Place(Slot,Props[Slot].Kind,(Props[Slot].Angle+(Props[Slot].Kind==EBogProp::Boost?45:15))%360);
    if (PC.WasInputKeyJustPressed(EKeys::M) && Props[Slot].Kind!=EBogProp::Empty)
    {
        MoveSource=MoveSource==Slot?INDEX_NONE:Slot;
        SetStatus(MoveSource==INDEX_NONE?TEXT("MOVE CANCELED"):TEXT("SELECT A DESTINATION SOCKET"));
    }
    Hover=INDEX_NONE;
    float X=0,Y=0;
    int32 W=0,H=0; PC.GetViewportSize(W,H);
    const FBogHudRightRail Rail(W,H,RoguePending?1:0,!bRogueOff,SkillPending?82.f:0.f);
    const float K=Rail.Scale;
    if (PC.GetMousePosition(X,Y))
    {
        double Best=FMath::Square(23*K);
        for (int32 I=0;I<Machine->Slots.Num();++I)
        {
            FVector2D Screen;
            if (!PC.ProjectWorldLocationToScreen(Machine->Slots[I].Center+FVector(0,0,4),Screen)) continue;
            const double D=(Screen-FVector2D(X,Y)).SizeSquared();
            if (D<Best) { Best=D; Hover=I; }
        }
        const int32 PickedTool=Rail.ToolAt(X,Y);
        if (PC.WasInputKeyJustPressed(EKeys::LeftMouseButton) && PickedTool!=INDEX_NONE)
        {
            Tool=EBogProp(PickedTool+1); bPaletteDragging=true;
        }
        if (PC.WasInputKeyJustPressed(EKeys::LeftMouseButton) && Hover!=INDEX_NONE && !bPaletteDragging) ApplyTo(Hover);
        if (PC.WasInputKeyJustReleased(EKeys::LeftMouseButton) && bPaletteDragging)
        {
            if (Hover!=INDEX_NONE) ApplyTo(Hover);
            bPaletteDragging=false;
        }
    }
    if (PC.WasInputKeyJustPressed(EKeys::P)) ApplyTo(Slot);
    if (PC.WasInputKeyJustPressed(EKeys::V)) StartCountdown(true);
    if (PC.WasInputKeyJustPressed(EKeys::Enter) || PC.WasInputKeyJustPressed(EKeys::SpaceBar)) StartCountdown(false);
}

void APachinkoGameMode::ApplyTo(int32 Target)
{
    if (!Props.IsValidIndex(Target)) return;
    if (MoveSource==INDEX_NONE) { Place(Target,Tool); return; }
    if (MoveSource==Target) { MoveSource=INDEX_NONE; SetStatus(TEXT("MOVE CANCELED")); return; }
    if (Props[Target].Kind!=EBogProp::Empty) { SetStatus(TEXT("MOVE TO AN EMPTY SOCKET"),false); return; }
    const int32 From=MoveSource;
    const FBogPlaced Old=Props[From];
    Props[From]={};
    if (!Place(Target,Old.Kind,Old.Angle)) { Props[From]=Old; return; }
    Machine->SetProp(From,EBogProp::Empty,0);
    MoveSource=INDEX_NONE;
}

void APachinkoGameMode::StartProbe()
{
    if(ProbeFixture)ProbeFixture->Destroy(); if(ProbeActor)ProbeActor->Destroy();
    ProbeFixture=GetWorld()->SpawnActor<AActor>();auto* plane=NewObject<UBoxComponent>(ProbeFixture);
    ProbeFixture->SetRootComponent(plane);plane->SetBoxExtent({65,65,5});plane->SetWorldLocation({2200,0,95});
    plane->SetCollisionProfileName(TEXT("BlockAll"));plane->SetPhysMaterialOverride(BallContact);plane->RegisterComponent();
    ProbeActor=GetWorld()->SpawnActor<AActor>();ProbeBody=NewObject<USphereComponent>(ProbeActor);ProbeActor->SetRootComponent(ProbeBody);
    ProbeBody->SetSphereRadius(APachinkoMachine::BallRadius);ProbeBody->SetWorldLocation({2200,0,350});
    ProbeBody->SetCollisionProfileName(TEXT("PhysicsActor"));ProbeBody->SetPhysMaterialOverride(BallContact);
    ProbeBody->SetLinearDamping(.008f);ProbeBody->SetAngularDamping(.045f);ProbeBody->BodyInstance.bUseCCD=true;
    ProbeBody->RegisterComponent();ProbeBody->SetSimulatePhysics(true);ProbeBody->SetMassOverrideInKg(NAME_None,0.927f,true);
    ProbePrevV=0;ProbeFallLogged=false;ProbeBounceLogged=false;ProbeAge=0;
}
void APachinkoGameMode::SampleProbe(double dt)
{
    if(!ProbeBody||ProbeBounceLogged)return;ProbeAge+=dt;
    const double v=ProbeBody->GetPhysicsLinearVelocity().Z;
    if(ProbeAge>=.245&&!ProbeFallLogged){
        double g=GetWorld()->GetGravityZ();double drop=350-ProbeBody->GetComponentLocation().Z;
        double expect=-g*ProbeAge*ProbeAge*.5;
        UE_LOG(LogTemp,Display,TEXT("LAYER FREEFALL t=%.4f dropCm=%.3f theoryCm=%.3f vz=%.3f theoryVz=%.3f g=%.1f"),ProbeAge,drop,expect,v,g*ProbeAge,g);
        ProbeFallLogged=true;
    }
    if(ProbePrevV< -100 && v>0){
        UE_LOG(LogTemp,Display,TEXT("LAYER PASSIVE_BOUNCE t=%.4f beforeCmS=%.3f afterCmS=%.3f ratio=%.4f configured=%.2f"),ProbeAge,-ProbePrevV,v,v/-ProbePrevV,BallContact->Restitution);
        ProbeBounceLogged=true;
    }
    ProbePrevV=v;
}

namespace {
constexpr double CameraFloorHeight=40.;

double CameraFloorPitch(double FocusHeight,double Distance)
{
    return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(
        (CameraFloorHeight-FocusHeight)/FMath::Max(Distance,1.),-1.,1.)));
}

// Analytic critically damped response. Keeps velocity through changes of leader, shot or view mode.
template<class T> T CameraSpring(T position,T& velocity,T target,double omega,double dt){
    const double e=FMath::Exp(-omega*dt);
    const T err=position-target,j=velocity+err*omega;
    velocity=(velocity-j*(omega*dt))*e;
    return target+(err+j*dt)*e;
}
double EaseCamera(double v){v=FMath::Clamp(v,0.,1.);return v*v*(3.-2.*v);}
}
void APachinkoGameMode::UpdateCamera(float dt)
{
    const bool race=Phase==EBogRacePhase::Racing, edit=Phase==EBogRacePhase::Build, done=Phase==EBogRacePhase::Results;
    constexpr double ShotLength=798.;
    const double disk=Machine->Boundary(6),courseEnd=Machine->Boundary(7),end=courseEnd-ShotLength;
    const bool bSkillShot=race && Skill.Phase==EBogSkillPhase::Aiming && RogueAlive(Skill.Owner);
    const bool bFollowLeader=race && CameraMode==0 && !bRogueFollow && !bSkillShot;
    const bool bHoldFinish=race && CameraMode==0 && !bRogueFollow && Winner!=INDEX_NONE && RaceTime-WinnerAt<1.45;
    int watch=bRogueFollow&&race&&Rogue.Card?(Rogue.Hits&&RogueAlive(Rogue.Target)?Rogue.Target:
        RogueAlive(RoguePreviewTarget)?RoguePreviewTarget:Rogue.Owner):CameraMode==3?Selected:Leader;
    struct FFront {int Id=INDEX_NONE; double Y=-1.e8;};FFront first;
    for(int i=0;i<Balls.Num();++i)if(RogueAlive(i)){
        double y=Machine->Coordinate(Balls[i].Body->GetComponentLocation()).Y;
        if(y>first.Y)first={i,y};
    }
    if(bSkillShot) watch=Skill.Owner;
    else if(bFollowLeader){
        watch=bHoldFinish?Winner:first.Id;
        // Use the confirmed leader within a marble's length of the front.
        if(!bHoldFinish && RogueAlive(Leader) &&
            first.Y-Machine->Coordinate(Balls[Leader].Body->GetComponentLocation()).Y<=15.)
            watch=Leader;
    }
    if(!Balls.IsValidIndex(watch) || !IsValid(Balls[watch].Body))
        watch=Balls.IndexOfByPredicate([](const auto& Ball){return IsValid(Ball.Body);});
    auto coords=[&](int i){return Machine->Coordinate(Balls[i].Body->GetComponentLocation());};
    auto speed=[&](int i){auto p=Balls[i].Body->GetComponentLocation();return Machine->Coordinate(p+Balls[i].Body->GetPhysicsLinearVelocity()).Y-Machine->Coordinate(p).Y;};
    const bool bHasSubject=Balls.IsValidIndex(watch);
    const FVector MapPoint=bHasSubject?coords(watch):FVector(300.,60.,0.);
    const double raw=MapPoint.Y,anchor=raw,x=MapPoint.X,forward=bHasSubject?speed(watch):0.;
    if(race&&first.Y>=disk+90.)BayAcquired=true;
    double chase=(!edit&&Phase!=EBogRacePhase::Countdown)?1.:0.;
    if(dt<=0){CamChase=chase;ChaseVelocity=0;FilteredSpeed=forward;}
    else{CamChase=CameraSpring(CamChase,ChaseVelocity,chase,5.5,dt);
        FilteredSpeed=FMath::Lerp(FilteredSpeed,FMath::Clamp(forward,-1350.,2300.),1.-FMath::Exp(-dt*6.5));}
    double station=EaseCamera((anchor-disk+330.)/550.);
    if((done||BayAcquired)&&CameraMode==0&&!bRogueFollow)station=1.;
    if(edit||Phase==EBogRacePhase::Countdown)station=0;
    if(Skill.Phase==EBogSkillPhase::Aiming && bImpactMotion && dt>0) dt*=.22f;
    const double OldTop=CameraTop;
    const double RunoutStart=Machine->CrownRunoutStart();
    const double RunoutBlend=done?1.:EaseCamera((anchor-RunoutStart+100.)/205.);
    const double JumpBlend=done?1.:EaseCamera((anchor-Machine->CrownSpringStart()+160.)/330.);
    const double FinaleBlend=done || bHoldFinish?1.:EaseCamera((anchor-Machine->CrownFinishStart()+150.)/280.);
    const double FollowFinale=done || bHoldFinish?end:anchor-390.+FMath::Clamp(FilteredSpeed*.10,-40.,106.);
    const double RunoutTop=FMath::Lerp(RunoutStart+FMath::Lerp(-72.,268.,JumpBlend),FollowFinale,FinaleBlend);
    const double StationTop=FMath::Lerp(disk-27.,RunoutTop,RunoutBlend);
    double target=FMath::Lerp(anchor-350.+FMath::Clamp(FilteredSpeed*.20,-135.,260.),StationTop,station);
    if(edit||Phase==EBogRacePhase::Countdown){
        target=0.;if(edit&&!bVideo&&Machine->Slots.IsValidIndex(Slot))target=Machine->Coordinate(Machine->Slots[Slot].Center).Y-355.;
    }
    target=FMath::Clamp(target,0.,end);
    const double Travel=dt<=0?target:CameraSpring(OldTop,CameraTravelVelocity,target,10.5,dt);
    if(Travel<0.||Travel>end)CameraTravelVelocity=0.;
    CameraTop=FMath::Clamp(Travel,0.,end);

    const APlayerController* PC=GetWorld()->GetFirstPlayerController();
    int32 Width=0,Height=0;
    if(PC)PC->GetViewportSize(Width,Height);
    const double Aspect=Width>0 && Height>0?double(Width)/Height:16./9.;
    const bool bOverview=CameraMode==1 || CameraMode==2;
    const FVector Front=Machine->BoardNormal();
    const int32 PreviousCameraRunner=LockedCameraRunner;
    LockedCameraRunner=bFollowLeader && bHasSubject?watch:INDEX_NONE;
    FVector focus,offset;
    if(LockedCameraRunner!=INDEX_NONE){
        focus=Balls[LockedCameraRunner].Body->GetComponentLocation();
        const bool bPortalView=FinaleSpringPortalCourse && raw>=LongRun::SpringPortalSection && raw<LongRun::GoalY;
        if(bPortalView) focus=FinaleSpringPortalCourse->RaceViewAnchor();
        const double CrownView=EaseCamera((raw-disk+140.)/280.)*(1.-EaseCamera((raw-RunoutStart)/360.));
        FRotator View=Front.Rotation();
        View.Yaw+=FollowYaw;
        double Distance=FMath::Lerp(650.,850.,CrownView)*FollowZoom*FMath::Clamp(Aspect/1.6,.88,2.);
        if(bPortalView)
        {
            const double TanHalfFov=FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
            const double ViewHalfHeight=FinaleSpringPortalCourse->GetRaceViewHeight()*.5;
            Distance=ViewHalfHeight*FMath::Max(1.,Aspect)*FollowZoom/(TanHalfFov*.88);
        }
        const double MinPitch=FMath::Clamp(CameraFloorPitch(focus.Z,Distance),-24.,42.);
        const double RequestedPitch=View.Pitch+FollowPitch;
        const double VisiblePitch=FMath::Clamp(RequestedPitch,MinPitch,42.);
        if(VisiblePitch!=RequestedPitch)
            FollowPitch=float(VisiblePitch-View.Pitch);
        View.Pitch=VisiblePitch;
        offset=Machine->KeepRaceCameraClear(focus,View.Vector()*Distance);
        if(PreviousCameraRunner==LockedCameraRunner && !bPortalView){
            // Move with the ball so the spring only smooths the transition between subjects.
            const FVector Motion=focus-PreviousLeaderPosition;
            CameraFocus+=Motion;
            CleanEye+=Motion;
        }
        PreviousLeaderPosition=focus;
    }else if(bOverview){
        const double Center=CameraMode==2?OrbitCenter:.5;
        const FVector Top=Machine->Board(300.,0.,50.)+FVector(0.,0.,200.);
        const FVector Foot=Machine->Board(300.,courseEnd,50.)-FVector(0.,0.,80.);
        focus=FMath::Lerp(Top,Foot,Center);
        const double TanHalfFOV=FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
        // Leave room for the HUD footer below the base of the cabinet.
        const double HalfAngle=FMath::Atan(TanHalfFOV*.90/FMath::Max(1.,Aspect));
        const double Radius=(FVector::Distance(Top,Foot)*.5+95.)/FMath::Sin(HalfAngle);
        const double Distance=Radius*(CameraMode==2?OrbitZoom:1.);
        if(CameraMode==2){
            const double MinPitch=FMath::Clamp(CameraFloorPitch(focus.Z,Distance),-65.,78.);
            OrbitPitch=FMath::Clamp(OrbitPitch,float(MinPitch),78.f);
        }
        const FRotator View=CameraMode==2?FRotator(OrbitPitch,OrbitYaw,0.):Front.Rotation();
        offset=View.Vector()*Distance;
    }else{
        const double Screen=anchor-CameraTop;
        const FVector WideFocus=Machine->Board(300.,CameraTop+300.,8.);
        const FVector WideOffset=Front*1515.;
        const double CloseY=CameraMode==3?FMath::Clamp(Screen+20.,110.,688.):
            362.+FMath::Clamp((Screen-350.)*.24,-62.,75.);
        FVector CloseFocus=Machine->Board(FMath::Lerp(300.,x,CameraMode==3?.43:.19),CameraTop+CloseY,3.);
        CloseFocus=FMath::Lerp(CloseFocus,Machine->Board(300.,CameraTop+430.,FMath::Lerp(32.,8.,FinaleBlend)),station);
        const double CloseDistance=FMath::Lerp(865.,FMath::Lerp(1080.,990.,RunoutBlend),station);
        const FVector CloseOffset=Front*CloseDistance;
        double Blend=CamChase;
        if(done && CameraMode==0)Blend*=1.-EaseCamera((Clock-ResultsAt-1.6)/2.6);
        focus=FMath::Lerp(WideFocus,CloseFocus,Blend);
        offset=FMath::Lerp(WideOffset,CloseOffset,Blend);
        if(bRogueFollow&&race&&Rogue.Card&&RogueAlive(watch)){
            focus=Balls[watch].Body->GetComponentLocation()+FVector(0.,0.,8.);
            offset=coords(watch).Y>=disk?FVector(240.,-66.,145.):FVector(155.,-24.,24.);
        }else if(bSkillShot){
            focus=Balls[watch].Body->GetComponentLocation();
            offset=Front*454.;
        }
        offset*=FMath::Clamp(Aspect/1.6,.88,2.);
        if(dt>0. && !bWasOverview && PreviousCameraRunner==INDEX_NONE){
            const FVector Shift=Machine->Board(300.,CameraTop)-Machine->Board(300.,OldTop);
            CameraFocus+=Shift;
            CleanEye+=Shift;
        }
    }
    // Keep the orbit camera above the hall floor even when circling toward the base.
    offset.Z=FMath::Max(offset.Z,CameraFloorHeight-focus.Z);
    const bool bNewSubject=(LockedCameraRunner!=INDEX_NONE && PreviousCameraRunner!=LockedCameraRunner) ||
        (bSkillShot && PreviousCameraRunner!=INDEX_NONE);
    const bool bCutToSubject=bNewSubject && (bWasOverview || FVector::DistSquared(CameraFocus,focus)>FMath::Square(250.));
    if(dt<=0 || bCutToSubject){
        CameraFocus=focus;
        CleanEye=focus+offset;
        FocusVelocity=EyeVelocity=FVector::ZeroVector;
    }else{
        CameraFocus=CameraSpring(CameraFocus,FocusVelocity,focus,9.,dt);
        const bool bManualView=CameraMode==2 ||
            (LockedCameraRunner!=INDEX_NONE && (FollowYaw!=0.f || FollowPitch!=0.f));
        CleanEye=CameraSpring(CleanEye,EyeVelocity,focus+offset,bManualView?16.:8.,dt);
    }
    bWasOverview=bOverview;
    const bool bLocked=LockedCameraRunner!=INDEX_NONE;
    const bool bStraightOn=CameraMode==0 && (!race || !bRogueFollow) &&
        (!bLocked || (FollowYaw==0.f && FollowPitch==0.f));
    const FVector from=bStraightOn?CameraFocus+Front*FVector::Distance(CleanEye,CameraFocus):
        bLocked?focus+Machine->KeepRaceCameraClear(focus,CleanEye-focus):CleanEye;
    FRotator angle=(CameraFocus-from).Rotation();
    FVector kick=bFeedback&&bImpactMotion?FX.CameraImpulse(Clock):FVector::ZeroVector;
    if(CameraMode==1||CameraMode==2)kick*=.38;
    if(bStraightOn)kick=FVector::ZeroVector;
    if(bFeedback)FX.PeakShake=FMath::Max(FX.PeakShake,FVector2D(kick.X,kick.Y).Size());
    const FRotationMatrix basis(angle);
    FVector nudge=basis.GetScaledAxis(EAxis::Y)*kick.X+basis.GetScaledAxis(EAxis::Z)*kick.Y;
    angle.Roll+=kick.Z;
    Camera->SetActorLocationAndRotation(from+nudge,angle);
    if(bVideo&&race)CameraTrace+=FString::Printf(TEXT("%.5f,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.3f,%.3f,%.3f\n"),RaceTime,dt,raw,first.Y,anchor,target,CameraTop,station,from.X,from.Y,from.Z);
}

bool APachinkoGameMode::IsInCameraShot(const FVector& Point) const
{
    const auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC)return false;
    int32 Width=0,Height=0;
    PC->GetViewportSize(Width,Height);
    FVector2D Screen;
    return PC->ProjectWorldLocationToScreen(Point,Screen) &&
        Screen.X>=0. && Screen.X<Width && Screen.Y>=0. && Screen.Y<Height;
}

void APachinkoGameMode::UpdateVideo()
{
#if WITH_DEV_AUTOMATION_TESTS
    if(IsTrailPreviewAudit())
    {
        const int32 Style=FrameNumber/TrailPreviewFrames;
        if(Style>=int32(EBogTrailStyle::Count))
        {
            UE_LOG(LogTemp,Display,TEXT("WS TRAIL PREVIEW styles=%d frames=%d"),Style,FrameNumber);
            FPlatformMisc::RequestExitWithStatus(false,0);
            return;
        }
        const double ShotTime=Style*TrailPreviewTime+.62+(FrameNumber%TrailPreviewFrames)*.18;
        if(Clock>=ShotTime && WorkshopStep==Style+1 && !FScreenshotRequest::IsScreenshotRequested())
            FScreenshotRequest::RequestScreenshot(FString(),true,false);
        if(Clock>(int32(EBogTrailStyle::Count)+1)*TrailPreviewTime)
            FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }
#endif
    static const bool bDraftShot=FParse::Param(FCommandLine::Get(),TEXT("BogRogueDraftShot"));
    static const bool bSkillDraftShot=FParse::Param(FCommandLine::Get(),TEXT("BogSkillDraftShot"));
    if(bDraftShot || bSkillDraftShot)
    {
        if(VideoStep==0 && Clock>.6){ApplyScenario(Scenario);StartCountdown(false);++VideoStep;}
        if(bSkillDraftShot && Phase==EBogRacePhase::Results && RogueChoices[0]) PickRogueCard(0);
        if(Phase==EBogRacePhase::Results && Clock-ResultsAt>.65)
        {
            if(FrameNumber>0){FPlatformMisc::RequestExitWithStatus(false,Finishers.Num()==Runners.Num()?0:1);return;}
            if(!FScreenshotRequest::IsScreenshotRequested()) FScreenshotRequest::RequestScreenshot(FString(),false,false);
        }
        return;
    }
    if(bRogueClip)
    {
        if(VideoStep==0 && Clock>2.5){ApplyScenario(Scenario);StartCountdown(false);++VideoStep;}
        if(!bRogueClipFlushed && RogueClipAt>=0. && Clock-RogueClipAt>4.05)
        {
            FlushRogueClip();
            if(GEngine && GEngine->GameViewport) GEngine->GameViewport->bDisableWorldRendering=true;
        }
        if(Phase==EBogRacePhase::Results && Clock-ResultsAt>4.2)
        {
            if(!bRogueClipFlushed) FlushRogueClip();
            if(!CoinMix.IsEmpty()) FFileHelper::SaveArrayToFile(TArrayView<const uint8>((const uint8*)CoinMix.GetData(),CoinMix.Num()*2),*(VideoDir/TEXT("live-sound.pcm")));
            FString Trace=FString::Printf(TEXT("release=%.8f\n"),ReleaseClock);
            for(double At:CaptureTimes) Trace+=FString::Printf(TEXT("%.8f\n"),At);
            FFileHelper::SaveStringToFile(Trace,*(VideoDir/TEXT("capture-clock.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            UE_LOG(LogTemp,Display,TEXT("BOG VIDEO frames=%d winner=%s finished=%d"),FrameNumber,
                Winner==INDEX_NONE?TEXT("NONE"):Runners[Winner].Name,Finishers.Num());
            FPlatformMisc::RequestExitWithStatus(false,(Finishers.Num()==Runners.Num() && RogueClipAt>=0. && FrameNumber>0)?0:1);
        }
        const int32 Next=FMath::FloorToInt(Clock*30.+.0001);
        if(!bRogueClipFlushed && Clock>1. && Next>RogueClipTick && GEngine && GEngine->GameViewport && !FScreenshotRequest::IsScreenshotRequested())
        {
            RogueClipTick=Next; FScreenshotRequest::RequestScreenshot(FString(),false,false);
        }
        return;
    }
    const double Intro=bWorkshopCapture?8.65:0.;
    if(VideoStep==0 && Clock>Intro+.8){SetStatus(TEXT("CROWN SPRINT / ORIGINAL SECTIONS"));++VideoStep;}
    if(VideoStep==1 && Clock>Intro+1.15){if(Scenario)Place(1,EBogProp::Boost,15);++VideoStep;}
    if(VideoStep==2 && Clock>Intro+2.05){if(Scenario)Place(0,EBogProp::Hop,0);++VideoStep;}
    if(VideoStep==3 && Clock>Intro+2.95){if(Scenario)Place(2,EBogProp::Phase,0);Slot=0;++VideoStep;}
    if(VideoStep==4 && Clock>Intro+4.){StartCountdown(false);++VideoStep;}
    if (Phase==EBogRacePhase::Results && Clock-ResultsAt>5.0)
    {
        if(!CoinMix.IsEmpty()){FFileHelper::SaveArrayToFile(TArrayView<const uint8>((const uint8*)CoinMix.GetData(),CoinMix.Num()*2),*(VideoDir/TEXT("live-sound.pcm")));}
        FFileHelper::SaveStringToFile(TEXT("t,dt,raw,first,anchor,target,cameraTop,station,eyeX,eyeY,eyeZ\n")+CameraTrace,*(VideoDir/TEXT("director.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        FString trace=FString::Printf(TEXT("release=%.8f\n"),ReleaseClock);for(double at:CaptureTimes)trace+=FString::Printf(TEXT("%.8f\n"),at);
        FFileHelper::SaveStringToFile(trace,*(VideoDir/TEXT("capture-clock.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        UE_LOG(LogTemp,Display,TEXT("BOG FX summary enabled=%d impacts=%d heavy=%d trailSamples=%d peakQuads=%d peakShakeCm=%.3f peakTrailParticles=%d"),
            bFeedback,FX.ImpactCount,FX.HeavyCount,FX.TailFrames,FX.DrawnPeak,FX.PeakShake,FX.PeakTrailParticles);
        UE_LOG(LogTemp,Display,TEXT("BOG VIDEO frames=%d winner=%s finished=%d"),FrameNumber,
            Winner==INDEX_NONE?TEXT("NONE"):Runners[Winner].Name,Finishers.Num());
        FPlatformMisc::RequestExitWithStatus(false,Finishers.Num()==Runners.Num()?0:1); return;
    }
    if (Clock>=.33+double(FrameNumber)/60.0 && GEngine && GEngine->GameViewport && !FScreenshotRequest::IsScreenshotRequested())
        FScreenshotRequest::RequestScreenshot(FString(), WorkshopScreen.IsValid(),false);
}

void APachinkoGameMode::FlushRogueClip()
{
    if(bRogueClipFlushed) return;
    bRogueClipFlushed=true;
    if(RogueClipAt>=0.) for(const auto& F:RogueCapturedFrames)
    {
        const FString Path=VideoDir/FString::Printf(TEXT("bog_%05d.jpg"),FrameNumber);
        if(FFileHelper::SaveArrayToFile(F.Jpeg,*Path)){CaptureTimes.Add(F.Clock);++FrameNumber;}
    }
    RogueCapturedFrames.Reset();
}

void APachinkoGameMode::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!Machine || !Camera) return;
    RetiringCourseEditor.Reset();
    if(CourseEditorScreen){CourseEditorScreen->Advance(Dt);return;}
    if(SpringPortalCourse){TickSpringPortalCourse(Dt);return;}
    if(FinaleSpringPortalCourse) FinaleSpringPortalCourse->AnimateCourse(Dt);
    Clock+=Dt;CoinMixTick();
    RetiringWorkshop.Reset();
    TickWorkshopDemo();
    if(WorkshopScreen)WorkshopScreen->Advance(Clock);
    if (auto* PC=GetWorld()->GetFirstPlayerController()) UpdateInput(*PC,Dt);
    if(SpringPortalCourse || CourseEditorScreen) return;
    if (bVideo) UpdateVideo();
    if (Phase==EBogRacePhase::Build && Items.bEnabled && Clock>=Items.PrepUntil)
    {
        CloseWorkshop();
        StartCountdown(false);
    }
    if (Phase==EBogRacePhase::Build && !Items.bEnabled)
    {
        const int32 Mark=Hover==INDEX_NONE?Slot:Hover;
        if (Mark!=LastMarker) { Machine->SetSlotCursor(Mark,true); LastMarker=Mark; }
    }
    if (Phase==EBogRacePhase::Countdown)
    {
        if(bFeedback&&SmokeCount==0){
            int digit=FMath::CeilToInt(Countdown);
            if(digit>=1&&digit!=CountdownCue){CountdownCue=digit;CoinSound(440.+(3-digit)*110.,.19,0.,.13);}
        }
        Countdown=FMath::Max(0.,Countdown-Dt);
        if (Countdown<=0) Release();
    }
    else if (Phase==EBogRacePhase::Racing)
    {
        RaceTime+=Dt;
        UpdatePhysics(Dt);
        if(bCrownNudgeAudit && TryCrownNudge() && TryCrownNudge()) ++SmokeFails;
        if(bSkillSweep && Phase==EBogRacePhase::Racing &&
           (Skill.Phase==EBogSkillPhase::Used || RaceTime>=7.)) {FinishSkillSweep();return;}
    }

    if (SmokeCount>0 && Phase==EBogRacePhase::Results && !bSkillSweep)
    {
        if (Finishers.Num()!=Runners.Num() || Machine->LoadedTripo!=2 || (bCrownNudgeAudit && !bCrownNudgeUsed)) ++SmokeFails;
        if (++SmokeRuns>=SmokeCount)
        {
            UE_LOG(LogTemp,Display,TEXT("BOG SMOKE %s %d/%d"),SmokeFails?TEXT("FAIL"):TEXT("PASS"),SmokeCount-SmokeFails,SmokeCount);
            FPlatformMisc::RequestExitWithStatus(false,SmokeFails?1:0);
        }
        else
        {
            if((bRogueLoopAudit || bSkillDraftAudit) && SmokeRuns==1){
                if(!PickRogueCard(1)) ++SmokeFails;
                RogueAuditPicked=RoguePending;
                if(bSkillDraftAudit){
                    if(!PickSkillCard(0)) ++SmokeFails;
                    SkillAuditPicked=SkillPending;
                } else BuildReady(true);
            }
            else BuildReady(true);
            ApplyScenario(bAB?(Scenario?Scenario:1):Scenario);
            StartCountdown(false);
        }
    }
    UpdateCamera(Dt);
    DrawFeedback(Dt);
}

void APachinkoGameMode::CoinSound(double hz,double gain,double pan,double decay)
{
    if(GUsingNullRHI||Chimes.Num()>60)return;
    Chimes.Add({0,hz,gain,pan,decay});
}
void APachinkoGameMode::CoinMixTick()
{
    if(GUsingNullRHI)return;
    int64 to=FMath::RoundToInt64(Clock*32000);int n=FMath::Clamp<int64>(to-AudioSamples,0,8000);
    if(!n)return;TArray<int16> buf;buf.SetNumUninitialized(n*2);
    for(int i=0;i<n;++i){double l=0,r=0;for(auto& v:Chimes){
        double t=v.Phase;
        if(t<0.){v.Phase+=1./32000;continue;}
        double e=FMath::Exp(-t/v.Decay)*FMath::Min(1.,t/.002);
        double s=v.Gain*e*(FMath::Sin(UE_TWO_PI*t*v.Hz)+.23*FMath::Sin(UE_TWO_PI*t*v.Hz*2.703)*FMath::Exp(-12*t));
        if(v.Bite>0.)s+=v.Bite*v.Gain*FMath::Exp(-t*74.)*FMath::Sin(UE_TWO_PI*(1723.*t+8350.*t*t))*FMath::Min(1.,t/.0007);
        l+=s*(1.-v.Pan*.45);r+=s*(1.+v.Pan*.45);v.Phase+=1./32000;
    }buf[2*i]=FMath::Clamp(l,-.96,.96)*32767;buf[2*i+1]=FMath::Clamp(r,-.96,.96)*32767;}
    Chimes.RemoveAll([](const FChime& c){return c.Phase>c.Decay*5.;});
    AudioSamples=to;if(bVideo)CoinMix.Append(buf);else if(CoinStream)CoinStream->QueueAudio((const uint8*)buf.GetData(),buf.Num()*2);
}

void APachinkoGameMode::SetupFeedback()
{
    bFeedback=!GUsingNullRHI && !FParse::Param(FCommandLine::Get(),TEXT("BogFXOff"));
    if(!bFeedback)return;
    // AGameModeBase inherits AInfo, which is hidden in game. The cabinet owns visible effects.
    FeedbackMesh=MakeFeedbackMesh(*Machine);
    if(!FeedbackMesh){bFeedback=false;UE_LOG(LogTemp,Warning,TEXT("BOG FX material missing"));return;}
    FX.Mount(*FeedbackMesh);
    BurstLight=NewObject<UPointLightComponent>(Machine);
    Machine->AddInstanceComponent(BurstLight);
    BurstLight->SetMobility(EComponentMobility::Movable);
    BurstLight->SetCastShadows(false);
    BurstLight->SetAttenuationRadius(142.);
    BurstLight->SetVisibility(false);
    BurstLight->RegisterComponent();
}
void APachinkoGameMode::FeedbackCue(EBogCue Kind,FVector Where,FLinearColor Color,int32 Index)
{
    if(!bFeedback)return;
    FX.Cue(Kind,Where,Color,Clock,Index);
    const TCHAR* Names[]={TEXT("start"),TEXT("spring"),TEXT("wind"),TEXT("jet"),TEXT("glue"),TEXT("return"),TEXT("sector"),TEXT("lead"),TEXT("finish"),TEXT("crown"),TEXT("well"),TEXT("pig"),TEXT("bomb"),TEXT("smash_lock"),TEXT("smash_hit"),TEXT("flip")};
    if(bVideo)UE_LOG(LogTemp,Display,TEXT("BOG FX cue=%s t=%.3f index=%d"),Names[int32(Kind)],Clock-ReleaseClock,Index);
    auto Play=[this](double F,double Gain,double Decay,double Delay=0.,double Bite=0.){
        if(Chimes.Num()<45)Chimes.Add({-Delay,F,Gain,0.,Decay,Bite});};
    switch(Kind){
    case EBogCue::Spring: Play(310,.145,.085,0.,.48);Play(868,.07,.10,.042);break;
    case EBogCue::Jet: Play(570,.12,.12,.08,.54);Play(1014,.11,.18,.21,.32);break;
    case EBogCue::Glue:
    case EBogCue::Return:Play(284,.14,.12,0.,.33);Play(195,.10,.14,.084);break;
    case EBogCue::Well:Play(220,.13,.22,0.,.18);Play(132,.14,.33,.072);break;
    case EBogCue::Pig:Play(318,.12,.09,0.,.26);Play(473,.08,.09,.05);break;
    case EBogCue::Bomb:Play(83,.24,.20,0.,.74);Play(152,.13,.16,.023,.26);break;
    case EBogCue::SmashLock:Play(574,.13,.105,0.,.24);Play(824,.07,.09,.058);break;
    case EBogCue::SmashHit:Play(106,.22,.15,0.,.72);Play(358,.11,.10,.023,.41);break;
    case EBogCue::Flip:Play(644,.11,.075,0.,.21);Play(370,.10,.11,.043);break;
    case EBogCue::Sector: Play(659,.065,.125);Play(987,.045,.11,.075);break;
    case EBogCue::Lead:Play(587,.086,.145);Play(830,.060,.13,.065);break;
    case EBogCue::Finish:Play(1046+Index*30.,.065,.19,.038,.15);break;
    case EBogCue::Crown:
        Play(132,.21,.19,0.,.55);Play(523,.14,.23,.07);Play(659,.15,.26,.17);
        Play(784,.14,.29,.27);Play(1046,.13,.34,.37);Play(1568,.06,.29,.44);break;
    default:break;
    }
    if(Kind==EBogCue::Crown||Kind==EBogCue::Return||Kind==EBogCue::Start)FeedbackRumble(Kind==EBogCue::Crown?.61f:.28f,Kind==EBogCue::Crown?.27f:.11f);
}
void APachinkoGameMode::FeedbackRumble(float Strength,float Span)
{
    if(!bFeedback||!bImpactMotion||bVideo||SmokeCount>0||Clock-FX.LastRumble<.17)return;
    if(auto* PC=GetWorld()->GetFirstPlayerController()){
        PC->PlayDynamicForceFeedback(Strength,Span,true,false,true,false);
        FX.LastRumble=Clock;
    }
}
void APachinkoGameMode::FeedbackContact(int32 Runner,UPrimitiveComponent* Self,UPrimitiveComponent* Other,double Impulse,const FHitResult& Hit)
{
    if(!bFeedback||Impulse<115.||Clock-FX.StrikeAt[Runner]<.10||!IsInCameraShot(Self->GetComponentLocation()))return;
    int SlotId=INDEX_NONE;
    const bool spring=Other->ComponentHasTag(TEXT("Bumper"))||(Machine->IsProp(Other,SlotId)&&Props.IsValidIndex(SlotId)&&Props[SlotId].Kind==EBogProp::Hop);
    const bool pair=Other->IsA<USphereComponent>();
    const bool rim=Machine->Coordinate(Self->GetComponentLocation()).Y>Machine->Boundary(6);
    const double threshold=spring?405.:pair?374.:rim?550.:780.;
    const bool heavy=Impulse>threshold&&Clock-FX.HeavyAt[Runner]>.31;
    if(!heavy && Clock-FX.StrikeAt[Runner]<.18)return;
    FX.StrikeAt[Runner]=Clock;
    if(heavy)FX.HeavyAt[Runner]=Clock;
    FVector Point=Hit.ImpactPoint;
    if(!Hit.bBlockingHit||FVector::DistSquared(Point,Self->GetComponentLocation())>FMath::Square(25.))Point=Self->GetComponentLocation();
    if(!rim){const double Depth=Machine->Coordinate(Point).Z;Point+=FVector(1,0,.105)*FMath::Clamp(21.4-Depth,1.,23.);}
    else Point+=FVector(.8,0,.9);
    const FLinearColor Warm(1.f,.59f,.18f);
    auto C=spring?Aqua:pair?FLinearColor::LerpUsingHSV(Runners[Runner].Color,Warm,.36f):Warm;
    FX.Impact(Point,Hit.ImpactNormal,Self->GetPhysicsLinearVelocity(),C,FMath::Clamp((Impulse-115.)/1140.,.16,1.),heavy,rim,Clock);
    if(heavy){
        if(Chimes.Num()<45)Chimes.Add({0,spring?284.:174.,.09,0.,.064,.68});
        FeedbackRumble(.25f,.080f);
    }
}
void APachinkoGameMode::DrawFeedback(float Dt)
{
    if(!bFeedback||!FeedbackMesh)return;
    FX.Trim(Clock);
    FLinearColor Colors[BogRunnerCount];
    FVector BallPositions[BogRunnerCount]{};
    int32 SmashTargets[BogRunnerCount];
    for(int i=0;i<Runners.Num();++i){
        SmashTargets[i]=INDEX_NONE;
        const auto& Runner=Runners[i];
        const bool bCustom=Runner.Spec.Id.IsValid();
        Colors[i]=bCustom?FLinearColor::FromSRGBColor(Runner.Spec.Primary):Runner.Color;
        if(!Balls.IsValidIndex(i))continue;
        auto* Body=Balls[i].Body.Get();
        if(!IsValid(Body))continue;
        BallPositions[i]=Body->GetComponentLocation();
        bool bJet=Machine->BallHasJet(i);
        if(Phase==EBogRacePhase::Racing && Items.Balls.IsValidIndex(i) && RogueAlive(i))
        {
            const auto& State=Items.Balls[i];
            bJet|=State.JetUntil>RaceTime;
            if(State.SmashUntil>RaceTime && State.Cage<=RaceTime && RogueAlive(State.SmashTarget))
                SmashTargets[i]=State.SmashTarget;
        }
        const EBogTrailStyle Style=bCustom?Runner.Spec.TrailStyle:BogDefaultTrailForSlot(i);
        FX.Sample(i,BallPositions[i],Style,Balls[i].Sphere->GetScaledSphereRadius(),Body->GetPhysicsLinearVelocity().Size(),bJet,
            Phase==EBogRacePhase::Racing&&!Runner.Rank&&!Runner.bDNF,Clock,Dt);
    }
    const auto Zones=Phase==EBogRacePhase::Racing?TConstArrayView<FBogItemZone>(Items.Zones):TConstArrayView<FBogItemZone>();
    FX.Draw(*FeedbackMesh,BurstLight,*Machine,Camera->GetActorLocation(),Colors,Clock,Countdown,
        Phase==EBogRacePhase::Countdown,Items.Placements,Zones,RaceTime,MakeArrayView(BallPositions),MakeArrayView(SmashTargets));
}

void APachinkoGameMode::InitWorkshop()
{
    FString Profile;
    FParse::Value(FCommandLine::Get(),TEXT("BogWorkshopProfile="),Profile);
    bWorkshopCapture=bVideo&&FParse::Param(FCommandLine::Get(),TEXT("BogWorkshopDemo"));
    bWorkshopAudit=FParse::Param(FCommandLine::Get(),TEXT("BogWorkshopAudit"));
    if(bVideo||SmokeCount>0||!Profile.IsEmpty()||bWorkshopAudit){
        Workshop=NewObject<UMarbleWorkshopSave>(this);Workshop->Repair();Workshop->bEphemeral=true;
    }else Workshop=UMarbleWorkshopSave::Open();
    if(Profile.IsEmpty()||Profile==TEXT("classic"))return;
    Workshop->bWorkshopPhysics=Profile!=TEXT("skin");
    for(int I=0;I<Runners.Num() && Workshop->Library.Num()<UMarbleWorkshopSave::Capacity;++I){
        if(Profile==TEXT("skin")&&I!=1)continue;
        auto D=FBogMarbleSpec::Draft(I%4);
        D.Name=I==1?TEXT("青铜信使"):FString::Printf(TEXT("工坊珠 %d"),I+1);
        D.Face=1+(I%6);D.Pattern=1+(I%6);
        D.Primary=FColor::FromHex(I==1?TEXT("75D3C6"):FLinearColor(Runners[I].Color).ToFColorSRGB().ToHex());
        if(Profile==TEXT("large"))D.Stats.Points={10,7,5,4,7,5,5,3};
        if(Profile==TEXT("edge"))D.Stats.Points={5,5,10,4,7,5,6,4};
        Workshop->Library.Add(D);Workshop->Apply(I,D);
    }
}
void APachinkoGameMode::ResolveWorkshopRoster()
{
    const bool bPerformance=Workshop&&Workshop->bWorkshopPhysics;
    for(int I=0;I<Runners.Num();++I){
        auto& Runner=Runners[I];Runner.Color=DefaultColors[I];
        Runner.CustomName.Reset();Runner.ShortName.Reset();Runner.Motto.Reset();Runner.Spec={};
        if(Workshop&&Workshop->Slots.IsValidIndex(I)&&Workshop->Slots[I].Validate(bPerformance)){
            Runner.Spec=Workshop->Slots[I];Runner.CustomName=Runner.Spec.Name;Runner.ShortName=FBogMarbleSpec::LimitText(Runner.CustomName,7);Runner.Motto=Runner.Spec.Motto;Runner.Color=Runner.Spec.RaceColor();
        }
        FBogMarbleStats Stats=bPerformance?(Runner.Spec.Id.IsValid()?Runner.Spec.Stats:FBogMarbleStats::Preset(I%4)):FBogMarbleStats::Classic(I);
        Machine->SetRunnerStats(I,Stats);
        if(bWorkshopAudit)UE_LOG(LogTemp,Display,TEXT("WS ROSTER idx=%d name=%s phys=%d points=%d r=%.5f m=%.5f e=%.4f mu=%.4f guid=%s"),
            I+1,Runner.Label(),bPerformance,Stats.Total(),Stats.Radius(),Stats.Mass(),Stats.Restitution(),Stats.Friction(),*Runner.Spec.Id.ToString());
    }
}
void APachinkoGameMode::MakeWorkshopStudio()
{
    if(Studio)return;
    Studio=GetWorld()->SpawnActor<AActor>();
    const FVector Base=WorkshopStudioCenter;
    PreviewSphere=NewObject<UStaticMeshComponent>(Studio);Studio->SetRootComponent(PreviewSphere);
    PreviewSphere->SetMobility(EComponentMobility::Movable);
    PreviewSphere->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    PreviewSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);PreviewSphere->SetCastShadow(false);
    PreviewSphere->SetWorldLocation(Base);PreviewSphere->RegisterComponent();
    PreviewMID=UMaterialInstanceDynamic::Create(BogMarblePaint::Material(),Studio);
    PreviewSphere->SetMaterial(0,PreviewMID);
    PreviewTarget=NewObject<UTextureRenderTarget2D>(this);
    PreviewTarget->ClearColor=FLinearColor(.012,.028,.031,1);
    PreviewTarget->InitCustomFormat(448,448,PF_B8G8R8A8,false);PreviewTarget->UpdateResourceImmediate(true);
    PreviewCapture=NewObject<USceneCaptureComponent2D>(Studio);
    PreviewCapture->SetMobility(EComponentMobility::Movable);
    PreviewCapture->SetWorldLocation(Base+FVector(300,0,0));PreviewCapture->SetWorldRotation(FRotator(0,180,0));
    PreviewCapture->ProjectionType=ECameraProjectionMode::Orthographic;PreviewCapture->OrthoWidth=123.f;
    PreviewCapture->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    PreviewCapture->ShowOnlyComponent(PreviewSphere);
    PreviewTrailMesh=MakeFeedbackMesh(*Studio);
    if(PreviewTrailMesh)
    {
        PreviewTrail=MakeUnique<FBogFeedback>();
        PreviewTrail->Mount(*PreviewTrailMesh);
        PreviewCapture->ShowOnlyComponent(PreviewTrailMesh);
    }
    auto* Background=NewObject<UStaticMeshComponent>(Studio);
    Background->SetMobility(EComponentMobility::Movable);
    Background->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Background->SetWorldLocation(Base-FVector(78,0,0));Background->SetWorldScale3D(FVector(.04,3.1,3.1));
    Background->SetCollisionEnabled(ECollisionEnabled::NoCollision);Background->SetCastShadow(false);
    auto* Ink=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_PachinkoLamps.M_PachinkoLamps")),Studio);
    if(Ink){Ink->SetScalarParameterValue(TEXT("UseTint"),1.);Ink->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.006,.015,.019));Background->SetMaterial(0,Ink);}
    Background->RegisterComponent();PreviewCapture->ShowOnlyComponent(Background);
    PreviewCapture->TextureTarget=PreviewTarget;PreviewCapture->CaptureSource=SCS_FinalColorLDR;
    PreviewCapture->bCaptureEveryFrame=false;PreviewCapture->bCaptureOnMovement=false;
    PreviewCapture->ShowFlags.SetAtmosphere(false);PreviewCapture->ShowFlags.SetFog(false);
    PreviewCapture->ShowFlags.SetMotionBlur(false);PreviewCapture->ShowFlags.SetEyeAdaptation(false);
    PreviewCapture->PostProcessSettings.bOverride_ColorSaturation=true;
    PreviewCapture->PostProcessSettings.ColorSaturation=FVector4(1,1,1,1);
    PreviewCapture->RegisterComponent();
    auto* Key=NewObject<UPointLightComponent>(Studio);
    Key->SetMobility(EComponentMobility::Movable);Key->SetWorldLocation(Base+FVector(125,-82,125));
    Key->SetAttenuationRadius(640);Key->SetIntensity(6800);Key->SetCastShadows(false);
    Key->SetLightColor(FColor(255,225,189));Key->RegisterComponent();
}
void APachinkoGameMode::OpenWorkshop()
{
    if(WorkshopScreen||Phase!=EBogRacePhase::Build||GUsingNullRHI||!GEngine||!GEngine->GameViewport)return;
    MakeWorkshopStudio();
    if(!PreviewMID){SetStatus(TEXT("工坊材质未加载。"),false);return;}
    if(PreviewTrail) PreviewTrail->Reset(5373);
    PreviewTrailAt=Clock;
    SAssignNew(WorkshopScreen,SBogMarbleWorkshop)
        .Library(Workshop).PreviewTexture(PreviewTarget)
        .InitialSlot(Selected)
        .BallInstalled(TFunction<void(int32)>([this](int32 Runner){Selected=Runner;}))
        .Paint(TFunction<void(const FBogMarbleSpec&,double,double,double,bool)>([this](const auto& D,double Y,double P,double Z,bool Bake){
            if(Bake)BogMarblePaint::Apply(PreviewMID,BogMarblePaint::Bake(D));
            PreviewSphere->SetWorldRotation(FRotator(P,Y,0));
            const double Scale=D.Stats.Radius()/21.;
            const double HalfFrame=65./Z;
            const double Radius=FMath::Min(39.,HalfFrame-50.*Scale-5.);
            const double Angle=Clock*4.8;
            const FVector Position=WorkshopStudioCenter+FVector(0,Radius*FMath::Cos(Angle),Radius*.78*FMath::Sin(Angle));
            PreviewSphere->SetWorldScale3D(FVector(Scale));
            PreviewSphere->SetWorldLocation(Position);
            PreviewCapture->OrthoWidth=float(2.*HalfFrame);
            if(PreviewTrail)
            {
                const double Dt=Clock-PreviewTrailAt;
                PreviewTrailAt=Clock;
                PreviewTrail->Trim(Clock);
                PreviewTrail->Sample(0,Position,D.TrailStyle,50.*Scale,342.,false,true,Clock,Dt);
                PreviewTrail->DrawPreview(*PreviewTrailMesh,PreviewCapture->GetComponentLocation(),
                    FLinearColor::FromSRGBColor(D.Primary),Clock);
            }
            PreviewCapture->CaptureScene();
        }))
        .Close(TFunction<void()>([this]{CloseWorkshop();}))
        .RosterChanged(TFunction<void()>([this]{bWorkshopRosterChanged=true;}))
        .Trial(TFunction<void()>([this]{CloseWorkshop();StartCountdown(true);}));
    GEngine->GameViewport->AddViewportWidgetContent(WorkshopScreen.ToSharedRef(),100);
    if(auto* PC=GetWorld()->GetFirstPlayerController()){
        FInputModeUIOnly Mode;Mode.SetWidgetToFocus(WorkshopScreen.ToSharedRef());Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(Mode);PC->bShowMouseCursor=!bVideo;
    }
    UE_LOG(LogTemp,Display,TEXT("WS OPEN t=%.3f"),Clock);
}
void APachinkoGameMode::CloseWorkshop()
{
    if(!WorkshopScreen)return;
    // Keep the widget alive until the click handler that is closing it returns.
    RetiringWorkshop=WorkshopScreen;
    if(GEngine&&GEngine->GameViewport)GEngine->GameViewport->RemoveViewportWidgetContent(WorkshopScreen.ToSharedRef());
    WorkshopScreen.Reset();
    if(auto* PC=GetWorld()->GetFirstPlayerController()){
        FInputModeGameAndUI Mode;Mode.SetHideCursorDuringCapture(false);Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(Mode);PC->bShowMouseCursor=!bVideo;
    }
    if(bWorkshopRosterChanged){bWorkshopRosterChanged=false;BuildReady(false);}
    UE_LOG(LogTemp,Display,TEXT("WS CLOSE t=%.3f"),Clock);
}
void APachinkoGameMode::TickWorkshopDemo()
{
#if WITH_DEV_AUTOMATION_TESTS
    if(bVideo && IsTrailPreviewAudit())
    {
        if(!WorkshopScreen)OpenWorkshop();
        const int32 Style=FMath::Clamp(FMath::FloorToInt(Clock/TrailPreviewTime),0,int32(EBogTrailStyle::Count)-1);
        if(WorkshopScreen && WorkshopStep!=Style+1)
        {
            WorkshopScreen->SelectTrailStyle(static_cast<EBogTrailStyle>(Style));
            WorkshopStep=Style+1;
        }
        return;
    }
#endif
    if(!bWorkshopCapture)return;
    constexpr double When[]={.68,1.38,3.72,5.25,6.77,8.72};
    if(WorkshopStep>=UE_ARRAY_COUNT(When)||Clock<When[WorkshopStep])return;
    switch(WorkshopStep++){
    case 0:OpenWorkshop();break;
    case 1:case 2:case 3:case 4:if(WorkshopScreen)WorkshopScreen->Demo(WorkshopStep-2);break;
    case 5:CloseWorkshop();break;
    }
}

// Run only on request. The fixtures are several rooms away and never touch the match.
void APachinkoGameMode::BeginWorkshopBench()
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("BogWorkshopBench"))||BenchBodies[0])return;
    const FVector DownSlope(0,.9573,-.28911);BenchDir=DownSlope.GetSafeNormal();
    BenchNorm=FVector(0,-.28911,-.9573)*-1.;BenchNorm.Normalize();
    for(int I=0;I<10;++I){
        FBogMarbleStats S=FBogMarbleStats::Preset(0);
        const int Kind=I/2;bool High=I%2!=0;
        if(Kind==0)S.Points[FBogMarbleStats::Accel]=High?9:3;
        if(Kind==1||Kind==3)S.Points[FBogMarbleStats::Weight]=High?9:3;
        if(Kind==2)S.Points[FBogMarbleStats::Adapt]=High?10:2;
        if(Kind==4)S.Points[FBogMarbleStats::Bounce]=High?9:2;
        BenchProperties[I]=S;
        FVector P(6350.+I*300.,-4800.,1000.);
        if(Kind==3){P.X=9000.+(I-6)*55.; P.Y=-4500.;}
        if(Kind==0){
            auto* A=GetWorld()->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);
            B->SetBoxExtent(FVector(45,240,4));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetWorldLocation(P+BenchDir*117.-BenchNorm*4.);
            B->SetWorldRotation(FRotationMatrix::MakeFromZY(BenchNorm,BenchDir).Rotator());B->RegisterComponent();
            P+=BenchNorm*(S.Radius()+.10);
        }
        if(Kind==4){
            auto* A=GetWorld()->SpawnActor<AActor>();auto* C=NewObject<UBoxComponent>(A);A->SetRootComponent(C);
            auto* Mat=NewObject<UPhysicalMaterial>(C);Mat->Restitution=1.;Mat->bOverrideRestitutionCombineMode=true;Mat->RestitutionCombineMode=EFrictionCombineMode::Multiply;
            C->SetWorldLocation(P-FVector(0,0,26));C->SetBoxExtent(FVector(42,42,2));C->SetCollisionProfileName(TEXT("BlockAll"));C->SetPhysMaterialOverride(Mat);C->RegisterComponent();
        }
        auto* A=GetWorld()->SpawnActor<AActor>();auto* B=NewObject<USphereComponent>(A);A->SetRootComponent(B);
        B->SetWorldLocation(P);B->SetSphereRadius(S.Radius());B->SetCollisionProfileName(TEXT("PhysicsActor"));B->SetEnableGravity(Kind==0||Kind==4);
        auto* Mat=NewObject<UPhysicalMaterial>(B);Mat->Restitution=S.Restitution();Mat->Friction=S.Friction();
        Mat->bOverrideRestitutionCombineMode=true;Mat->RestitutionCombineMode=EFrictionCombineMode::Multiply;
        B->SetPhysMaterialOverride(Mat);B->SetLinearDamping(0.);B->SetAngularDamping(0.);B->BodyInstance.bUseCCD=true;
        B->RegisterComponent();B->SetSimulatePhysics(true);B->SetMassOverrideInKg(NAME_None,S.Mass(),true);
        if(Kind==2)B->SetPhysicsLinearVelocity(FVector(0,185,0));
        if(Kind==3)B->SetPhysicsLinearVelocity(FVector(High?-115.:115.,0,0));
        BenchBodies[I]=B;
    }
}
void APachinkoGameMode::TickWorkshopBench(double Dt)
{
    if(!BenchBodies[0]||bBenchmarkLogged)return;
    WorkshopBenchTime+=Dt;
    for(int I=0;I<6;++I){
        auto* B=BenchBodies[I].Get();auto& S=BenchProperties[I];
        double Mass=B->GetMass();
        if(I<2)B->AddForce(BenchDir*S.Slope(980.*FMath::Abs(BenchDir.Z),0)*Mass);
        else if(I<4)B->AddForce(FVector(0,1,0)*S.WindAcceleration()*Mass);
        else B->AddForce(FVector(0,-B->GetPhysicsLinearVelocity().Y*S.TerrainDrag(3)*Mass,0));
    }
    for(int i=0;i<2;++i)BenchBouncePeak[i]=FMath::Max(BenchBouncePeak[i],BenchBodies[i+8]->GetPhysicsLinearVelocity().Z);
    if(WorkshopBenchTime>=.50){
        bBenchmarkLogged=true;
        const double A0=FVector::DotProduct(BenchBodies[0]->GetPhysicsLinearVelocity(),BenchDir),A1=FVector::DotProduct(BenchBodies[1]->GetPhysicsLinearVelocity(),BenchDir);
        const double W0=BenchBodies[2]->GetPhysicsLinearVelocity().Y,W1=BenchBodies[3]->GetPhysicsLinearVelocity().Y;
        const double T0=BenchBodies[4]->GetPhysicsLinearVelocity().Y,T1=BenchBodies[5]->GetPhysicsLinearVelocity().Y;
        const double C0=BenchBodies[6]->GetPhysicsLinearVelocity().X,C1=BenchBodies[7]->GetPhysicsLinearVelocity().X;
        bool Passed=A1>A0*1.15 && W0>W1+15. && T1>T0+17. && C0<0. && FMath::Abs(C0)>FMath::Abs(C1) && BenchBouncePeak[1]>BenchBouncePeak[0]+13.;
        UE_LOG(LogTemp,Display,TEXT("WS BENCH pass=%d slope=%.2f/%.2f wind=%.2f/%.2f sand=%.2f/%.2f pair=%.2f/%.2f rebound=%.2f/%.2f"),
            Passed,A0,A1,W0,W1,T0,T1,C0,C1,BenchBouncePeak[0],BenchBouncePeak[1]);
    }
}
void APachinkoGameMode::WorkshopPersistenceTest()
{
    FString Mode;
    if(!FParse::Value(FCommandLine::Get(),TEXT("BogWorkshopPersistence="),Mode))return;
    constexpr const TCHAR* TestSlot=TEXT("BogWorkshopQA_2bba4893_v1");
    constexpr int32 TrailCount=int32(EBogTrailStyle::Count);
    auto* S=NewObject<UMarbleWorkshopSave>(this);S->Repair();
    bool Ok=false;
    if(Mode==TEXT("write")){
        auto One=FBogMarbleSpec::Draft(1);One.Name=TEXT("潮汐信使");One.Motto=TEXT("不回头。");
        One.TrailStyle=EBogTrailStyle::Helix;
        auto Draft=FBogMarbleSpec::Draft(2);Draft.Stats.Points[7]--;
        auto Bad=FBogMarbleSpec::Draft(0);Bad.Stats.Points[0]=10;Bad.Stats.Points[1]=10;
        auto BadTrail=One;BadTrail.TrailStyle=EBogTrailStyle::Count;
        S->Library={One,Draft};S->bWorkshopPhysics=true;
        for(int32 I=0;I<TrailCount;++I)
        {
            auto Card=FBogMarbleSpec::Draft();
            Card.TrailStyle=static_cast<EBogTrailStyle>(I);
            S->Library.Add(MoveTemp(Card));
        }
        Ok=S->Apply(4,One)&&!S->Apply(5,Draft)&&!Bad.Validate(false)&&!BadTrail.Validate(false)&&Draft.Validate(false);
        // A later edit of the stored draft must not update the already-installed snapshot.
        S->Library[0].Name=TEXT("还在编辑");
        S->Library[0].TrailStyle=EBogTrailStyle::Lightning;
        Ok=Ok&&UGameplayStatics::SaveGameToSlot(S,TestSlot,0);
    }else if(Mode==TEXT("read")){
        S=Cast<UMarbleWorkshopSave>(UGameplayStatics::LoadGameFromSlot(TestSlot,0));
        if(S){
            S->Repair();
            Ok=S->Library.Num()==2+TrailCount&&S->Slots.Num()==BogRunnerCount&&S->bWorkshopPhysics&&
                S->Slots[4].Name==TEXT("潮汐信使")&&S->Slots[4].Motto==TEXT("不回头。")&&S->Slots[4].Stats.Legal(true)&&
                S->Library[0].Name==TEXT("还在编辑")&&S->Slots[4].Id==S->Library[0].Id&&S->Library[1].Stats.Total()==45&&
                S->Slots[4].TrailStyle==EBogTrailStyle::Helix&&S->Library[0].TrailStyle==EBogTrailStyle::Lightning&&
                S->Library[1].TrailStyle==EBogTrailStyle::Comet;
            for(int32 I=0;Ok && I<TrailCount;++I) Ok=S->Library[I+2].TrailStyle==static_cast<EBogTrailStyle>(I);
        }
        if(Ok)UGameplayStatics::DeleteGameInSlot(TestSlot,0);
    }
    UE_LOG(LogTemp,Display,TEXT("WS PERSIST mode=%s ok=%d"),*Mode,Ok);
    if(!Ok)FPlatformMisc::RequestExitWithStatus(false,1);
}
