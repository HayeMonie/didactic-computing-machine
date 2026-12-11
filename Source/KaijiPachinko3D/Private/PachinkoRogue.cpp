#include "PachinkoGameMode.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "RHI.h"

namespace
{
const FVector Down(.104528463,0,-.994521895), Across(0,-1,0), Face(.994521895,0,.104528463);
const FKey DraftKeys[]={EKeys::One,EKeys::Two,EKeys::Three};
}

void APachinkoGameMode::InitRogue()
{
    const TCHAR* Cmd=FCommandLine::Get();
    bRogueOff=FParse::Param(Cmd,TEXT("BogRogueOff"));
    bRogueLoopAudit=FParse::Param(Cmd,TEXT("BogRogueLoop"));
    bRogueFollow=bVideo&&FParse::Param(Cmd,TEXT("BogRogueFollow"));
    bRogueClip=bVideo&&FParse::Param(Cmd,TEXT("BogRogueClip"));
    FParse::Value(Cmd,TEXT("BogCard="),RogueShowcase);
    bRogueContactFixture=(SmokeCount>0 || bVideo) && RogueShowcase==7 && FParse::Param(Cmd,TEXT("BogRogueContactFixture"));
    int32 TestOwner=1;
    FParse::Value(Cmd,TEXT("BogOwner="),TestOwner);
    RogueTestOwner=FMath::Clamp(TestOwner-1,0,BogRunnerCount-1);
    RogueShowcase=FMath::Clamp(RogueShowcase,0,BogRogueCardCount);
    if(!SmokeCount&&!bVideo) RogueShowcase=0;
}

void APachinkoGameMode::OfferRogueCards()
{
    if(Rogue.Card)
    {
        UE_LOG(LogTemp,Display,TEXT("CARD_END id=%d hits=%d owner=%s"),Rogue.Card,Rogue.Hits,Runners[Rogue.Owner].Name);
        RogueExpire(); RogueEndShadow();
    }
    if(bRogueOff) return;
    static constexpr int Self[]={1,3,4,7,8,9,11,12,13,14};
    static constexpr int Rival[]={16,17,18,19,21,22,23,24,26,27,28,29,30};
    static constexpr int Turn[]={2,5,6,10,15,20,25};
    // A separate stream keeps drafting from perturbing the race's physics seed.
    FRandomStream Draft(uint32(ActiveSeed)*2654435761u+uint32(Round)*9781u+19u);
    auto Draw=[&](const auto& Pool){return Pool[Draft.RandRange(0,UE_ARRAY_COUNT(Pool)-1)];};
    RogueChoices[0]=Draw(Self); RogueChoices[1]=Draw(Rival); RogueChoices[2]=Draw(Turn);
    RogueFocus=0;
    UE_LOG(LogTemp,Display,TEXT("CARD_OFFER seed=%d choices=%d,%d,%d"),ActiveSeed,RogueChoices[0],RogueChoices[1],RogueChoices[2]);
}

bool APachinkoGameMode::PickRogueCard(int32 SlotId)
{
    if(Phase!=EBogRacePhase::Results || SlotId<0 || SlotId>=3 || !RogueChoices[SlotId]) return false;
    RoguePending=RogueChoices[SlotId];
    UE_LOG(LogTemp,Display,TEXT("CARD_CHOICE id=%d choice=%d seed=%d"),RoguePending,SlotId+1,ActiveSeed);
    for(int32& Choice:RogueChoices) Choice=0;
    if(!SkillChoices[0]) BuildReady(true);
    SetStatus(FString::Printf(TEXT("下局命运卡：%s"),BogRogueCard(RoguePending).Name));
    return true;
}

bool APachinkoGameMode::RogueResultsInput(APlayerController& PC)
{
    if(bRogueOff || Phase!=EBogRacePhase::Results || !RogueChoices[0]) return false;
    if(PC.WasInputKeyJustPressed(EKeys::Left)) RogueFocus=(RogueFocus+2)%3;
    if(PC.WasInputKeyJustPressed(EKeys::Right)) RogueFocus=(RogueFocus+1)%3;
    for(int32 I=0;I<3;++I)
        if(PC.WasInputKeyJustPressed(DraftKeys[I])) { PickRogueCard(I); return true; }
    if(PC.WasInputKeyJustPressed(EKeys::Enter) || PC.WasInputKeyJustPressed(EKeys::SpaceBar)) PickRogueCard(RogueFocus);
    else if(PC.WasInputKeyJustPressed(EKeys::LeftMouseButton))
    {
        float X=0,Y=0; int32 W=0,H=0; PC.GetViewportSize(W,H);
        if(PC.GetMousePosition(X,Y)) for(int32 I=0;I<3;++I)
            if(BogDraftRect(I,W,H).IsInside(FVector2D(X,Y))) { PickRogueCard(I); break; }
    }
    return true;
}

void APachinkoGameMode::ReleaseRogueCard(bool bTest)
{
    const bool bShow=RogueShowcase>0 && SmokeRuns==0;
    Rogue=FBogRogueRace{};
    RoguePreviewTarget=INDEX_NONE;
    Rogue.Card=bShow?RogueShowcase:RoguePending;
    Rogue.Owner=bShow?RogueTestOwner:Selected;
    RoguePending=0;
    UE_LOG(LogTemp,Display,TEXT("CARD_START id=%d owner=%s round=%d trial=%d showcase=%d"),
        Rogue.Card,Runners[Rogue.Owner].Name,Round,bTest,bShow);
    if(bRogueLoopAudit && SmokeRuns==2 && Rogue.Card!=0) ++SmokeFails;
    if(bRogueLoopAudit && SmokeRuns==1 && (Rogue.Card==0 || Rogue.Card!=RogueAuditPicked)) ++SmokeFails;
}

void APachinkoGameMode::ClearRogueCard()
{
    RogueExpire(); RogueEndShadow();
    Rogue=FBogRogueRace{};
    RogueChoices[0]=RogueChoices[1]=RogueChoices[2]=0;
}

bool APachinkoGameMode::RogueAlive(int32 I) const
{
    return Balls.IsValidIndex(I) && !Runners[I].Rank && !Runners[I].bDNF && IsValid(Balls[I].Body);
}

int32 APachinkoGameMode::RogueNearest(int32 I,bool bAhead,double MaxDistance) const
{
    if(!RogueAlive(I)) return INDEX_NONE;
    const FVector P=Balls[I].Body->GetComponentLocation();
    double Best=MaxDistance*MaxDistance; int32 Found=INDEX_NONE;
    for(int32 J=0;J<Balls.Num();++J)
    {
        if(J==I || !RogueAlive(J)) continue;
        const FVector D=Balls[J].Body->GetComponentLocation()-P;
        if(bAhead && FVector::DotProduct(D,Down)<1.) continue;
        if(D.SizeSquared()<Best){Best=D.SizeSquared();Found=J;}
    }
    return Found;
}

void APachinkoGameMode::RogueProc(int32 Target,int32 Partner,const TCHAR* Detail,double Seconds)
{
    if(!Balls.IsValidIndex(Target)) return;
    const auto& Def=BogRogueCard(Rogue.Card);
    Rogue.At=RaceTime; Rogue.Until=RaceTime+Seconds; ++Rogue.Hits;
    if(bRogueClip && RogueClipAt<0.) RogueClipAt=Clock;
    Rogue.Target=Target; Rogue.Partner=Partner; Rogue.Detail=Detail;
    Rogue.From=Balls[Target].Body->GetComponentLocation();
    Rogue.To=Balls.IsValidIndex(Partner)?Balls[Partner].Body->GetComponentLocation():Rogue.From;
    PushEvent(Def.Name,FString::Printf(TEXT("命运卡 · %s"),Runners[Target].ShortLabel()),Def.Accent);
    FeedbackCue(EBogCue::Jet,Rogue.From,Def.Accent,Target);
    CoinSound(Def.bDebuff?282.:715.,.26,0.,.21);
    UE_LOG(LogTemp,Display,TEXT("CARD_EFFECT id=%d target=%s t=%.4f event=%s owner=%s partner=%s hit=%d"),
        Rogue.Card,Runners[Target].Name,RaceTime,Detail,Runners[Rogue.Owner].Name,
        Balls.IsValidIndex(Partner)?Runners[Partner].Name:TEXT("NONE"),Rogue.Hits);
}

void APachinkoGameMode::RogueImpulse(int32 I,const FVector& Change)
{
    if(RogueAlive(I)) Balls[I].Body->AddImpulse(Change,NAME_None,true);
}
double APachinkoGameMode::RogueDownSpeed(int32 I) const
{
    return FVector::DotProduct(Balls[I].Body->GetPhysicsLinearVelocity(),Down);
}

void APachinkoGameMode::RogueResize(int32 I,double Scale,double MassScale)
{
    if(!Balls.IsValidIndex(I) || !IsValid(Balls[I].Sphere)) return;
    auto& B=Balls[I];
    B.Sphere->SetSphereRadius(Machine->RunnerRadius(I)*Scale,false);
    B.Sphere->SetMassOverrideInKg(NAME_None,Machine->RunnerMass(I)*MassScale,true);
    if(B.Visual) B.Visual->SetWorldScale3D(FVector(Scale));
}

void APachinkoGameMode::RogueSetDice(int32 I,bool bOn)
{
    if(!Balls.IsValidIndex(I) || !IsValid(Balls[I].Sphere)) return;
    auto& B=Balls[I];
    if(bOn==bool(RogueDice)) return;
    auto* Old=B.Body.Get();
    const FTransform Pose=Old->GetComponentTransform();
    const FVector Speed=Old->GetPhysicsLinearVelocity(),Spin=Old->GetPhysicsAngularVelocityInRadians();
    auto* Contact=Old->GetBodyInstance()->GetSimplePhysicalMaterial();
    Old->SetSimulatePhysics(false); Old->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if(bOn)
    {
        auto* BallActor=B.Sphere->GetOwner();
        RogueDice=NewObject<UBoxComponent>(BallActor);
        BallActor->AddInstanceComponent(RogueDice);
        RogueDice->SetWorldTransform(Pose);
        RogueDice->SetCollisionProfileName(TEXT("PhysicsActor"));
        RogueDice->SetCollisionObjectType(BogMarbleChannel);
        RogueDice->SetGenerateOverlapEvents(false);
        RogueDice->SetBoxExtent(FVector(Machine->RunnerRadius(I)*.91));
        RogueDice->SetPhysMaterialOverride(Contact);
        RogueDice->BodyInstance.bUseCCD=true;
        RogueDice->SetNotifyRigidBodyCollision(true);
        RogueDice->OnComponentHit.AddDynamic(this,&APachinkoGameMode::OnBallHit);
        RogueDice->RegisterComponent();
        B.Body=RogueDice;
    }
    else
    {
        B.Body=B.Sphere;
        RogueDice->DestroyComponent(); RogueDice=nullptr;
        B.Body->SetWorldTransform(Pose,false,nullptr,ETeleportType::TeleportPhysics);
    }
    B.Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    B.Body->SetSimulatePhysics(true);
    B.Body->SetMassOverrideInKg(NAME_None,Machine->RunnerMass(I),true);
    B.Body->SetPhysicsLinearVelocity(bOn?Speed*.67:Speed);
    B.Body->SetPhysicsAngularVelocityInRadians(Spin.GetClampedToMaxSize(55));
    if(!GUsingNullRHI && B.Skin)
    {
        B.Skin->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,bOn?TEXT("/Engine/BasicShapes/Cube.Cube"):TEXT("/Engine/BasicShapes/Sphere.Sphere")));
        B.Skin->SetRelativeScale3D(FVector(Machine->RunnerRadius(I)*(bOn?.91:1.)/50.));
        for(const auto& C:B.Visual->GetAttachChildren()) if(C.Get()!=B.Skin) C->SetHiddenInGame(bOn,true);
    }
}

void APachinkoGameMode::RogueExpire()
{
    if(!Rogue.Card || !Machine) return;
    const int32 I=Rogue.Target;
    if(Rogue.Card==3 && Rogue.bArmed) {RogueResize(Rogue.Owner,1.,1.);Rogue.bArmed=false;}
    Machine->SetRaceGlider(INDEX_NONE);
    if(!Balls.IsValidIndex(I) || !IsValid(Balls[I].Body)) return;
    auto& B=Balls[I];
    if(Rogue.Card==1)
    {
        B.Body->SetCollisionResponseToChannel(BogMarbleChannel,ECR_Block);
        if(RogueOriginalSkin&&B.Skin) B.Skin->SetMaterial(0,RogueOriginalSkin);
        RogueOriginalSkin=nullptr;
    }
    if(Rogue.Card==14 || Rogue.Card==17) RogueResize(I,1.,1.);
    if(Rogue.Card==16 && RogueDice) RogueSetDice(I,false);
    if(RogueOriginalContact)
    {
        B.Body->SetPhysMaterialOverride(RogueOriginalContact); RogueOriginalContact=nullptr;
    }
    if(Rogue.Card==21 || Rogue.Card==27 || Rogue.Card==29)
    {
        B.Body->SetLinearDamping(.008f);
        if(B.Visual) B.Visual->SetWorldScale3D(FVector::OneVector);
    }
    Rogue.Until=0;
}

FVector APachinkoGameMode::RogueSafeLane(double X,double Y,double Depth,int32 Runner) const
{
    FCollisionQueryParams Q(SCENE_QUERY_STAT(CardPlacement),false);
    if(Balls.IsValidIndex(Runner)) Q.AddIgnoredActor(Balls[Runner].Body->GetOwner());
    const double Radius=Machine->RunnerRadius(Runner);
    const auto Shape=FCollisionShape::MakeSphere(Radius+.18);
    if(Y<Machine->Boundary(6)) Depth=FMath::Clamp(Depth,Radius+.9,19.2-Radius-.9);
    for(double Back:{0.,-16.,-32.,-50.,-76.,-100.}) for(double Side:{0.,18.,-18.,36.,-36.,60.,-60.,90.,-90.,125.,-125.})
    {
        const FVector P=Machine->RacePoint(FMath::Clamp(X+Side,30.,570.),Y+Back,Depth);
        if(!GetWorld()->OverlapBlockingTestByChannel(P,FQuat::Identity,BogMarbleChannel,Shape,Q)) return P;
    }
    return FVector::ZeroVector;
}

void APachinkoGameMode::RogueMove(int32 Runner,const FVector& P,const FVector& V)
{
    if(P.IsZero() || !RogueAlive(Runner)) return;
    auto* Body=Balls[Runner].Body.Get();
    Body->SetWorldLocation(P,false,nullptr,ETeleportType::TeleportPhysics);
    Body->SetPhysicsLinearVelocity(V);
    Body->WakeAllRigidBodies();
}

void APachinkoGameMode::RogueStartShadow()
{
    const int32 I=Rogue.Owner;
    auto* Primary=Balls[I].Body.Get();
    const FVector P=Machine->Coordinate(Primary->GetComponentLocation());
    const double Side=P.X<300.?1.:-1.;
    const FVector Spawn=RogueSafeLane(P.X+Side*86.,P.Y,P.Z,I);
    if(Spawn.IsZero()) return;
    auto* A=GetWorld()->SpawnActor<AActor>();
    RogueShadow=NewObject<USphereComponent>(A);
    A->SetRootComponent(RogueShadow);
    A->AddInstanceComponent(RogueShadow);
    RogueShadow->SetSphereRadius(Machine->RunnerRadius(I));
    RogueShadow->SetWorldLocation(Spawn);
    RogueShadow->SetCollisionProfileName(TEXT("PhysicsActor"));
    RogueShadow->SetCollisionObjectType(BogMarbleChannel);
    RogueShadow->SetCollisionResponseToChannel(BogMarbleChannel,ECR_Ignore);
    RogueShadow->SetGenerateOverlapEvents(false); RogueShadow->BodyInstance.bUseCCD=true;
    RogueShadow->SetPhysMaterialOverride(Primary->GetBodyInstance()->GetSimplePhysicalMaterial());
    RogueShadow->RegisterComponent(); RogueShadow->SetSimulatePhysics(true);
    RogueShadow->SetMassOverrideInKg(NAME_None,Machine->RunnerMass(I),true);
    RogueShadow->SetPhysicsLinearVelocity(Primary->GetPhysicsLinearVelocity()+Across*Side*25.);
    if(!GUsingNullRHI)
    {
        RogueShadowSkin=NewObject<UStaticMeshComponent>(A);
        A->AddInstanceComponent(RogueShadowSkin);
        RogueShadowSkin->SetupAttachment(RogueShadow);
        RogueShadowSkin->SetStaticMesh(Balls[I].Skin->GetStaticMesh());
        RogueShadowSkin->SetMaterial(0,Machine->GhostMaterial());
        RogueShadowSkin->SetRelativeScale3D(FVector(Machine->RunnerRadius(I)/50.));
        RogueShadowSkin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        RogueShadowSkin->RegisterComponent();
    }
    Rogue.GateY=Machine->CellStart(FMath::Min(Machine->CellAt(P.Y)+1,Machine->CellCount()));
    Rogue.GateY=FMath::Max(P.Y+105.,FMath::Min(Rogue.GateY,P.Y+460.));
    RogueProc(I,INDEX_NONE,TEXT("split-rigid-body"),5.);
    Rogue.To=Spawn;
}

void APachinkoGameMode::RogueEndShadow()
{
    AActor* ShadowActor=IsValid(RogueShadow)?RogueShadow->GetOwner():nullptr;
    RogueShadow=nullptr; RogueShadowSkin=nullptr;
    if(IsValid(ShadowActor)) ShadowActor->Destroy();
}

void APachinkoGameMode::PlaceRogueContactFixture(int32 Target,const FVector& P,const FVector& V)
{
    if(!bRogueContactFixture || Rogue.bSpawned || !RogueAlive(Target) || V.SizeSquared()<FMath::Square(83.)) return;
    const FVector Direction=(V-Face*FVector::DotProduct(V,Face)).GetSafeNormal();
    const FVector To=P+Direction*18.;
    const FVector Board=Machine->Coordinate(To);
    if(Board.Y<200. || Board.Y>Machine->Boundary(6)-180. || Board.X<30. || Board.X>570.) return;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RogueContactFixture),false);
    Params.AddIgnoredActor(Balls[Target].Body->GetOwner());
    Params.AddIgnoredActor(Balls[Rogue.Owner].Body->GetOwner());
    const auto Shape=FCollisionShape::MakeSphere(Machine->RunnerRadius(Target)+.14);
    if(GetWorld()->SweepTestByChannel(P,To,FQuat::Identity,BogMarbleChannel,Shape,Params)) return;
    RogueMove(Target,To,V*.11);
    Rogue.bSpawned=true;
    UE_LOG(LogTemp,Display,TEXT("CARD_FIXTURE id=7 owner=%s opponent=%s t=%.3f separation=18cm"),
        Runners[Rogue.Owner].Name,Runners[Target].Name,RaceTime);
}

void APachinkoGameMode::HitRogue(int32 I,UPrimitiveComponent* Other,const FVector& Normal,double Strength)
{
    if(!Rogue.Card || !RogueAlive(Rogue.Owner) || !RogueAlive(I)) return;
    const int32 O=Rogue.Owner;
    const auto* Opponent=Balls.FindByPredicate([&](const auto& B){return B.Body==Other;});
    const int32 J=Opponent?Opponent->Runner:INDEX_NONE;
    if(I==O)
    {
        if(Rogue.Card==3 && Rogue.bArmed && Strength>22. && !Opponent && FVector::DotProduct(Normal,-Down)>.16)
            Rogue.bImpact=true;
        if(Rogue.Card==7)
        {
            if(Rogue.bArmed && !Rogue.Hits && RogueAlive(J) && Strength>1.)
            {
                const FVector Side=Balls[J].Body->GetComponentLocation()-Balls[O].Body->GetComponentLocation();
                const double Sign=FVector::DotProduct(Side,Across)>=0?1.:-1.;
                const bool bCrux=Machine->RaceLayer(Balls[I].Body->GetComponentLocation())>=0;
                RogueImpulse(J,Across*Sign*(bCrux?97.:135.)-Down*(bCrux?78.:105.));
                const FVector Before=Rogue.SavedVelocity;
                if(Before.SizeSquared()>Balls[O].Body->GetPhysicsLinearVelocity().SizeSquared())
                    Balls[O].Body->SetPhysicsLinearVelocity(Before);
                RogueProc(O,J,TEXT("charged-collision"));
                Rogue.bArmed=false;
            }
            // Rolling along a guide has impulse every substep. A hard hit must oppose the actual incoming motion.
            if(Strength>2150. && FVector::DotProduct(Normal,Rogue.SavedVelocity)<-255.)
            {Rogue.LastContact=RaceTime;Rogue.bArmed=false;}
        }
        if(Rogue.Card==9 && RogueAlive(J) && Strength>3. && RaceTime>=Rogue.Cooldown[J])
        {
            const FVector Rival=Balls[J].Body->GetPhysicsLinearVelocity();
            if(Rival.SizeSquared()>400.)
            {
                const double Stolen=Rival.Size()*.15;
                const FVector V=Balls[I].Body->GetPhysicsLinearVelocity();
                Balls[J].Body->SetPhysicsLinearVelocity(Rival*.85);
                RogueImpulse(I,(V.SizeSquared()>25.?V.GetSafeNormal():Down)*Stolen);
                Rogue.Cooldown[J]=RaceTime+2.;
                RogueProc(I,J,TEXT("contact-speed-transfer"));
            }
        }
        if(Rogue.Card==12 && Strength>14. && RaceTime-Rogue.LastCount>.16 && !Rogue.Hits)
        {
            ++Rogue.HardHits; Rogue.LastCount=RaceTime;
        }
    }
    if(Rogue.Card==21 && Rogue.Target==I && RaceTime<Rogue.Until && Strength>5. && !Opponent)
        Balls[I].Body->SetPhysicsLinearVelocity(Balls[I].Body->GetPhysicsLinearVelocity()*.34);
    if(Rogue.Card==30 && Rogue.bArmed && !Rogue.Hits && I==Rogue.Target && !Opponent &&
       Machine->RaceFeatureId(Other)==Rogue.ArmId)
    {
        const double Side=FVector::DotProduct(Normal,Across)>=0?1.:-1.;
        RogueImpulse(I,Across*Side*177.-Down*185.);
        RogueProc(I,INDEX_NONE,TEXT("boosted-arm-contact"),.35);
    }
}

void APachinkoGameMode::ReturnRogue(int32 I,const FVector& Entry)
{
    if(!RogueAlive(I) || I!=Rogue.Owner || Rogue.Hits) return;
    if(Rogue.Card==5)
    {
        const FVector P=Machine->Coordinate(Entry);
        FVector Land=RogueSafeLane(P.X<300.?P.X+40.:P.X-40.,P.Y+175.,9.6,I);
        if(Land.IsZero()) Land=RogueSafeLane(300.,P.Y+245.,9.6,I);
        if(!Land.IsZero())
        {
            RogueMove(I,Land,-Down*187.+Across*(P.X<300.?51.:-51.));
            RogueProc(I,INDEX_NONE,TEXT("return-hole-launch"),.5);
            Rogue.From=Entry; Rogue.To=Land;
        }
    }
    if(Rogue.Card==20)
    {
        const int32 J=RogueNearest(I,true);
        if(J==INDEX_NONE) return;
        const FVector P=Machine->Coordinate(Balls[I].Body->GetComponentLocation());
        const FVector To=RogueSafeLane(P.X<300.?P.X+42.:P.X-42.,P.Y+17.,P.Z,J);
        if(!To.IsZero())
        {
            const FVector From=Balls[J].Body->GetComponentLocation();
            RogueMove(J,To,Down*60.);
            RogueProc(J,I,TEXT("return-hook"),.4);Rogue.From=From;Rogue.To=To;
        }
    }
}

void APachinkoGameMode::TickRogue(double Dt)
{
    if(!Rogue.Card) return;
    const int32 O=Rogue.Owner;
    const auto Pos=[&](int32 I){return Balls[I].Body->GetComponentLocation();};
    const auto Vel=[&](int32 I){return Balls[I].Body->GetPhysicsLinearVelocity();};
    const auto Board=[&](int32 I){return Machine->Coordinate(Pos(I));};
    const auto Accel=[&](int32 I,const FVector& A){if(RogueAlive(I) && !IsInFinaleSpringPortal(I)) Balls[I].Body->AddForce(A,NAME_None,true);};
    const auto SetContact=[&](int32 I,float Friction,float Bounce){
        auto* B=Balls[I].Body.Get(); RogueOriginalContact=B->GetBodyInstance()->GetSimplePhysicalMaterial();
        auto* M=NewObject<UPhysicalMaterial>(B);M->Friction=Friction;M->Restitution=Bounce;
        M->bOverrideRestitutionCombineMode=true;M->RestitutionCombineMode=EFrictionCombineMode::Multiply;
        B->SetPhysMaterialOverride(M);
    };

    if(Rogue.Until>0. && (RaceTime>=Rogue.Until || !RogueAlive(Rogue.Target)))
    {
        RogueExpire(); RogueEndShadow();
    }
    if(!RogueAlive(O) || IsInFinaleSpringPortal(O)) return;

    const FVector Player=Pos(O), Velocity=Vel(O), Co=Board(O);
    const bool bInBoard=Co.Y<Machine->Boundary(6)-22.;
    const int32 Layer=Machine->RaceLayer(Player);
    const int32 Near=RogueNearest(O,true);
    const int32 Close=RogueNearest(O,false,19.);
    FVector Part; int32 Feature=INDEX_NONE;
    const auto IsNear=[&](int32 I,EBogRaceFeature Kind,double D){return Machine->NearRaceFeature(Pos(I),Kind,D,Part,Feature);};
    TArray<int32,TInlineAllocator<BogRunnerCount>> Order;
    for(int32 I=0;I<Balls.Num();++I) if(RogueAlive(I)) Order.Add(I);
    Order.Sort([&](int32 A,int32 B){return Board(A).Y>Board(B).Y;});
    const auto Lead=Order.IsEmpty()?INDEX_NONE:Order[0];
    int32 Front=INDEX_NONE;
    for(int32 I:Order) if(I!=O){Front=I;break;}
    if(bRogueFollow){
        const bool bRival=BogRogueCard(Rogue.Card).bDebuff;
        RoguePreviewTarget=(Rogue.Card==19 || Rogue.Card==20 || Rogue.Card==24 || !bRival)?O:
            ((Rogue.Card==21 || Rogue.Card==28) && Near!=INDEX_NONE?Near:Front);
    }
    const int32 Target=Rogue.Target;
    const bool bTimed=Rogue.Until>RaceTime && RogueAlive(Target);
    const auto DirectionTo=[&](const FVector& From,const FVector& To){
        auto D=To-From; return (D-Face*FVector::DotProduct(D,Face)).GetSafeNormal();
    };
    auto Pulse=[&](double Radius,double Strength){
        for(int32 I:Order) if(I!=O){
            const FVector D=Pos(I)-Player;
            if(D.SizeSquared()<Radius*Radius){const double S=FVector::DotProduct(D,Across)<0?-1.:1.;RogueImpulse(I,Across*S*Strength-Down*(Strength*.43));}
        }
    };

    switch(Rogue.Card)
    {
        case 1:
            if(!Rogue.Hits && bInBoard && RaceTime>.85 && Close!=INDEX_NONE &&
               (Vel(O).Size()<142. || FVector::DotProduct(Pos(Close)-Player,Down)>0.))
            {
                Balls[O].Body->SetCollisionResponseToChannel(BogMarbleChannel,ECR_Ignore);
                if(!GUsingNullRHI && Balls[O].Skin){RogueOriginalSkin=Balls[O].Skin->GetMaterial(0);Balls[O].Skin->SetMaterial(0,Machine->GhostMaterial());}
                RogueImpulse(O,Down*52.);
                RogueProc(O,Close,TEXT("ignore-marble-collisions"),1.5);
            }
            break;
        case 2:
            if(!Rogue.Hits && Order.Num()>=5 && Order.Find(O)>=4 && bInBoard && RaceTime>1.7 &&
                Board(Lead).Y-Co.Y>120. && Board(Order[2]).Y<Machine->Boundary(6)-30. && Board(Order[2]).Y-Co.Y<1200.)
            {
                const int32 J=Order[2]; const FVector P=Pos(J), V=Vel(J);
                RogueMove(O,P,V.GetSafeNormal(1.e-8,Down)*Velocity.Size());
                RogueMove(J,Player,Velocity.GetSafeNormal(1.e-8,Down)*V.Size());
                RogueProc(O,J,TEXT("rank-three-position-swap"),.45);
                Rogue.From=Player; Rogue.To=P;
            }
            break;
        case 3:
            if(!Rogue.Hits && !Rogue.bArmed && bInBoard && Co.Z>6.8 && Co.Z<12.1 && RogueDownSpeed(O)>230. && RaceTime>.20)
            {
                RogueResize(O,1.8,2.1); Rogue.ArmedAt=RaceTime; Rogue.bArmed=true; Rogue.bImpact=false;
            }
            if(Rogue.bArmed && Rogue.bImpact)
            {
                Pulse(Machine->RunnerRadius(O)*7.,150.);
                RogueResize(O,1.,1.); Rogue.bArmed=false;
                RogueProc(O,INDEX_NONE,TEXT("heavy-landing-pulse"),.45);
            }
            if(Rogue.bArmed && (RaceTime-Rogue.ArmedAt>.55 || !bInBoard)){RogueResize(O,1.,1.);Rogue.bArmed=false;}
            break;
        case 4:
            if(bTimed && RogueAlive(Rogue.Partner))
            {
                const FVector D=Pos(Rogue.Partner)-Player;
                if(D.Size()<44.){Accel(O,D.GetSafeNormal()*345.);Accel(Rogue.Partner,-Down*124.);}
            }
            else if(Rogue.Hits<2 && RaceTime-Rogue.At>2.4 && RaceTime>.5 && bInBoard && Near!=INDEX_NONE && FVector::DistSquared(Pos(Near),Player)<FMath::Square(29.))
                RogueProc(O,Near,TEXT("magnetic-tether"),1.2);
            break;
        case 5: break; // Real return-hole entry is reported by CoinStep.
        case 6:
            if(!Rogue.Hits && ((Co.Y>4080. && Co.Y<4630.) || Layer==0)) RogueStartShadow();
            if(RogueShadow)
            {
                const FVector Shadow=RogueShadow->GetComponentLocation(), S=Machine->Coordinate(Shadow);
                if(S.X<15. || S.X>585. || (bInBoard && (S.Z<0. || S.Z>19.2))) RogueEndShadow();
                else if(Co.Y>=Rogue.GateY || S.Y>=Rogue.GateY){
                    const bool bWins=S.Y>=Rogue.GateY && S.Y>Co.Y;
                    if(bWins) RogueMove(O,Shadow,RogueShadow->GetPhysicsLinearVelocity());
                    UE_LOG(LogTemp,Display,TEXT("CARD_DETAIL id=6 branch=%s y=%.1f"),bWins?TEXT("shadow"):TEXT("original"),bWins?S.Y:Co.Y);
                    RogueEndShadow();
                }
            }
            break;
        case 7:
            if(!Rogue.Hits && !Rogue.bArmed && RaceTime-Rogue.LastContact>=2. && Velocity.Size()>75.)
            {
                Rogue.bArmed=true;
                UE_LOG(LogTemp,Display,TEXT("CARD_ARM id=7 owner=%s t=%.3f clear=%.3f"),Runners[O].Name,RaceTime,RaceTime-Rogue.LastContact);
            }
            if(Rogue.bArmed && bRogueContactFixture && !Rogue.bSpawned)
                PlaceRogueContactFixture(RogueNearest(O,false,82.),Player,Velocity);
            Rogue.SavedVelocity=Velocity;
            break;
        case 8:
            if(!Rogue.Hits && bInBoard && RaceTime>1.)
            {
                Rogue.Stuck=Velocity.Size()<49.?Rogue.Stuck+Dt:0.;
                if(Rogue.Stuck>=.6)
                {
                    RogueImpulse(O,-Down*221.+Across*(Co.X<300.?122.:-122.));
                    RogueProc(O,INDEX_NONE,TEXT("stuck-spring-launch"),.55);
                }
            }
            break;
        case 9: break; // Speed transfer requires a ball-to-ball hit.
        case 10:
            if(Layer>=0)
            {
                const FVector Hole=Machine->RacePort(Layer,false);
                if(bTimed && Layer==Rogue.SavedLayer){
                    const FVector D=Hole-Player;
                    const FVector Radial=D-Down*FVector::DotProduct(D,Down);
                    Accel(O,Radial.GetClampedToMaxSize(30.)*37.+Down*82.);Rogue.To=Hole;
                }
                else if(!(Rogue.UsedLayers&(1<<Layer)) && FVector::DistSquared(Hole,Player)<FMath::Square(Machine->RunnerRadius(O)*9.))
                {
                    Rogue.UsedLayers|=1<<Layer; Rogue.SavedLayer=Layer;
                    RogueProc(O,INDEX_NONE,TEXT("real-port-magnet"),.75);Rogue.To=Hole;
                }
            }
            break;
        case 11:
            if(bTimed)
                Accel(O,FVector(0.,0.,-GetWorld()->GetGravityZ()*.53)+Down*(RogueDownSpeed(O)<95.?111.:0.));
            else if(!Rogue.Hits && (Machine->RaceTerrain(Co.Y)==1 || Machine->RaceTerrain(Co.Y)==6) && Co.Y>3000. && bInBoard)
            {
                SetContact(O,.008f,.03f);Machine->SetRaceGlider(O);
                RogueImpulse(O,-Down*44.);RogueProc(O,INDEX_NONE,TEXT("low-friction-gravity-assist"),3.);
            }
            break;
        case 12:
            if(!Rogue.Hits && Rogue.HardHits>=5)
            {
                Pulse(45.,161.);RogueImpulse(O,Down*132.);
                RogueProc(O,INDEX_NONE,TEXT("five-impact-pulse"),.5);
            }
            break;
        case 13:
            if(bTimed) Accel(O,DirectionTo(Player,Rogue.To)*410.);
            else if(!Rogue.Hits && bInBoard && Co.Y>415. && RogueDownSpeed(O)>84. &&
                    FMath::Abs(FVector::DotProduct(Velocity,Across))>20. && IsNear(O,EBogRaceFeature::Ramp,29.))
            {
                const FVector Anchor=Machine->RacePoint(FMath::Lerp(Co.X,300.,.43),Co.Y+70.,Co.Z);
                RogueProc(O,INDEX_NONE,TEXT("curve-anchor-pull"),.50);Rogue.To=Anchor;
            }
            break;
        case 14:
            if(!Rogue.Hits && ((Co.Y>900. && bInBoard && IsNear(O,EBogRaceFeature::Gate,19.)) || Layer>=0))
            {
                RogueResize(O,FMath::Pow(.55,1./3.),.55);
                RogueProc(O,INDEX_NONE,TEXT("narrowing-collider"),1.3);
            }
            break;
        case 15:
            if(!Rogue.Hits && Layer==2 && Co.Y>Machine->Boundary(6)+460.)
            {
                Machine->SlowRaceDisk(2.5);RogueProc(O,INDEX_NONE,TEXT("final-disk-rate-40pct"),2.5);
            }
            break;
        case 16:
            if(!Rogue.Hits && Lead==Front && Front!=INDEX_NONE && RaceTime>1.5 && Board(Front).Y<Machine->Boundary(6)-30. &&
                IsNear(Front,EBogRaceFeature::Ramp,22.))
            {
                RogueSetDice(Front,true);
                RogueProc(Front,INDEX_NONE,TEXT("box-collider-installed"),2.5);
            }
            break;
        case 17:
            if(!Rogue.Hits && Front!=INDEX_NONE && RaceTime>2.6 && Board(Front).Y<Machine->Boundary(6)-30.)
            {
                RogueResize(Front,1.6,.5);RogueProc(Front,INDEX_NONE,TEXT("inflated-light-collider"),3.);
            }
            break;
        case 18:
            if(bTimed && RogueAlive(Rogue.Partner))
            {
                const FVector D=Pos(Rogue.Partner)-Pos(Target);
                const FVector F=D.GetSafeNormal()*FMath::Clamp((D.Size()-10.)*22.,-85.,410.);
                Accel(Target,F);Accel(Rogue.Partner,-F);
            }
            else if(!Rogue.Hits && RaceTime>.85 && bInBoard)
            {
                for(int32 I:Order) if(I!=O && Board(I).Y>=Co.Y-9.){
                    for(int32 J:Order) if(J!=O && J!=I && FMath::Abs(Board(I).Y-Board(J).Y)<37. && FVector::DistSquared(Pos(I),Pos(J))<FMath::Square(33.))
                    {RogueProc(I,J,TEXT("paired-spring-constraint"),3.);break;}
                    if(Rogue.Hits)break;
                }
            }
            break;
        case 19:
            if(bInBoard && RaceTime>=Rogue.NextTrap && RaceTime>.85)
            {
                Rogue.Traps.Add({Player-Down*9.,RaceTime+8.});Rogue.NextTrap=RaceTime+3.;
            }
            for(int32 K=Rogue.Traps.Num()-1;K>=0;--K)
            {
                const auto Drop=Rogue.Traps[K];
                if(RaceTime>=Drop.Until){Rogue.Traps.RemoveAtSwap(K);continue;}
                for(int32 I:Order) if(I!=O && FVector::DistSquared(Pos(I),Drop.Point)<FMath::Square(15.))
                {
                    const double Side=FVector::DotProduct(Pos(I)-Drop.Point,Across);
                    RogueImpulse(I,Across*(Side>=0?158.:-158.));
                    Balls[I].Body->AddAngularImpulseInRadians(Face*(Side>=0?45.:-45.),NAME_None,true);
                    RogueProc(I,O,TEXT("oil-zone-contact"),.35);Rogue.From=Drop.Point;
                    Rogue.Traps.RemoveAtSwap(K); break;
                }
            }
            break;
        case 20:
            if(!Rogue.Hits && bInBoard && Near!=INDEX_NONE && Machine->CellAt(Board(Near).Y)>Machine->CellAt(Co.Y)+1 && Board(Near).Y<Machine->Boundary(6)-50.)
            {
                const FVector D=RogueSafeLane(Co.X<300.?Co.X+42.:Co.X-42.,Co.Y+17.,Co.Z,Near);
                if(!D.IsZero()){
                    const FVector Old=Pos(Near);RogueMove(Near,D,Down*70.);
                    RogueProc(Near,O,TEXT("trailing-hook"),.5);Rogue.From=Old;Rogue.To=D;
                }
            }
            break;
        case 21:
            if(!Rogue.Hits && Near!=INDEX_NONE && RaceTime>2.3 && Board(Near).Y<Machine->Boundary(6)-30. && FVector::DistSquared(Player,Pos(Near))<FMath::Square(135.))
            {
                SetContact(Near,.85f,0.f);Balls[Near].Body->SetLinearDamping(2.4f);
                if(Balls[Near].Visual) Balls[Near].Visual->SetWorldScale3D(FVector(1.19,1.19,.75));
                RogueProc(Near,O,TEXT("zero-bounce-sticky-material"),3.);
            }
            break;
        case 22:
            if(bTimed)
            {
                const double A=FMath::Sin((RaceTime-Rogue.At)*14.)*600.;
                Accel(Target,Across*A);Rogue.To=Pos(Target)+Across*(A/12.);
            }
            else if(!Rogue.Hits && Lead==Front && Front!=INDEX_NONE && RaceTime>1.2 && Board(Front).Y<Machine->Boundary(6)-35.)
                RogueProc(Front,INDEX_NONE,TEXT("oscillating-steer"),3.);
            break;
        case 23:
            if(bTimed){
                for(int32 I:Order) if(I!=O && I!=Target){const FVector D=Pos(Target)-Pos(I);
                    if(D.Size()<35.)Accel(I,D.GetSafeNormal()*460.);}
            }
            else if(!Rogue.Hits && Front!=INDEX_NONE && bInBoard && RaceTime>1.){
                for(int32 I:Order) if(I!=O && I!=Front && FVector::DistSquared(Pos(I),Pos(Front))<FMath::Square(30.))
                {RogueProc(Front,I,TEXT("opponents-gravity-well"),2.);break;}
            }
            break;
        case 24:
            if(Rogue.Hits<2 && RaceTime-Rogue.At>2.3 && RaceTime>.85 && bInBoard && Close!=INDEX_NONE)
            {
                const FVector D=Pos(Close)-Player;
                if(FMath::Abs(FVector::DotProduct(D,Down))<8. && FMath::Abs(FVector::DotProduct(D,Across))>3.)
                {
                    RogueImpulse(Close,Across*(FVector::DotProduct(D,Across)>0?274.:-274.)-Down*75.);
                    RogueProc(Close,O,TEXT("side-punch-impulse"),.28);
                }
            }
            break;
        case 25:
            if(bTimed && Machine->RaceLayer(Pos(Target))==Rogue.SavedLayer)
            {
                const FVector P=Pos(Target), Hole=Machine->RaceSidePort(Rogue.SavedLayer,P), D=Hole-P;
                Accel(Target,(D-Down*FVector::DotProduct(D,Down)).GetClampedToMaxSize(69.)*19.);
                Rogue.To=Hole;
            }
            else if(!Rogue.Hits && Front!=INDEX_NONE && Layer<0 && Machine->RaceLayer(Pos(Front))==0 && Board(Front).Y>Machine->Boundary(6)+82.)
            {
                Rogue.SavedLayer=0;RogueProc(Front,O,TEXT("side-port-lure"),1.5);
                Rogue.To=Machine->RaceSidePort(0,Pos(Front));
            }
            break;
        case 26:
            if(bTimed){const double D=RogueDownSpeed(Target);Accel(Target,-Down*FMath::Clamp((D+70.)*14.,0.,1170.));}
            else if(!Rogue.Hits && Lead==Front && Front!=INDEX_NONE && RogueDownSpeed(Front)>151. &&
                (IsNear(Front,EBogRaceFeature::Belt,15.) || IsNear(Front,EBogRaceFeature::Ramp,16.)))
            {
                RogueImpulse(Front,-Down*(RogueDownSpeed(Front)+85.));
                RogueProc(Front,INDEX_NONE,TEXT("belt-ramp-reverse"),.8);Rogue.To=Part;
            }
            break;
        case 27:
            if(bTimed){
                if(FVector::DistSquared(Pos(Target),Rogue.From)>FMath::Square(22.)){RogueExpire();break;}
                Accel(Target,-Vel(Target)*7.-Down*580.);
            }
            else if(!Rogue.Hits)
            {
                const double Merge=Machine->Boundary(3)+67.;
                if(Rogue.Traps.IsEmpty()) Rogue.Traps.Add({Machine->RacePoint(300.,Merge,9.6),210.});
                for(int32 I:Order) if(I!=O && FMath::Abs(Board(I).Y-Merge)<15.){
                    Balls[I].Body->SetLinearDamping(6.0f);
                    Balls[I].Body->SetPhysicsLinearVelocity(Vel(I)*.07);
                    RogueProc(I,INDEX_NONE,TEXT("merge-glue-contact"),1.2);Rogue.Traps.Reset();break;
                }
            }
            break;
        case 28:
            if(bTimed){
                if(IsNear(Target,EBogRaceFeature::Peg,31.) || IsNear(Target,EBogRaceFeature::Arm,23.)){
                    Accel(Target,DirectionTo(Pos(Target),Part)*475.);Rogue.To=Part;
                }
            }
            else if(!Rogue.Hits && Near!=INDEX_NONE && RaceTime>1.4 && (IsNear(Near,EBogRaceFeature::Peg,19.) || IsNear(Near,EBogRaceFeature::Arm,15.)))
            {
                RogueProc(Near,O,TEXT("steel-static-attractor"),3.);Rogue.To=Part;
            }
            break;
        case 29:
            if(bTimed){
                const double Speed=RogueDownSpeed(Target);
                if(Speed>7.) RogueImpulse(Target,-Down*(Speed-7.));
            }
            else if(!Rogue.Hits && Front!=INDEX_NONE && Board(Front).Y>420. && RogueDownSpeed(Front)>36. && IsNear(Front,EBogRaceFeature::Gate,23.))
            {
                RogueImpulse(Front,-Down*(RogueDownSpeed(Front)+12.));
                Balls[Front].Body->SetLinearDamping(4.f);
                RogueProc(Front,INDEX_NONE,TEXT("single-racer-red-light"),1.);Rogue.To=Pos(Front)+Down*12.;
            }
            break;
        case 30:
            if(Rogue.bArmed && !Rogue.Hits && RaceTime-Rogue.ArmedAt>.50) {Rogue.bArmed=false;Rogue.Target=INDEX_NONE;}
            if(!Rogue.bArmed && !Rogue.Hits && Front!=INDEX_NONE && IsNear(Front,EBogRaceFeature::Arm,15.))
            {
                Rogue.Target=Front;Rogue.ArmedAt=RaceTime;Rogue.ArmId=Feature;Rogue.bArmed=true;
                Machine->BoostRaceArm(Feature,.42);Rogue.To=Part;
            }
            break;
        default: break;
    }
}
