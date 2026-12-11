#include "PachinkoGameMode.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
constexpr double SkillUnlockTime=.75, AimTime=2.5, Unit=.49;
const FVector Down(.104528463,0,-.994521895), Across(0,-1,0), Face(.994521895,0,.104528463);
const FKey DraftKeys[]={EKeys::One,EKeys::Two,EKeys::Three};
double DownSpeed(const UPrimitiveComponent& B){return B.GetPhysicsLinearVelocity().Dot(Down);}
FVector Forward(const UPrimitiveComponent& B)
{
    const FVector V=B.GetPhysicsLinearVelocity();
    return (V-Face*V.Dot(Face)).GetSafeNormal(16.,Down);
}
void AddVelocity(UPrimitiveComponent& B,const FVector& V){B.AddImpulse(V,NAME_None,true);}
void LimitDown(UPrimitiveComponent& B,double Cap)
{
    const FVector V=B.GetPhysicsLinearVelocity();
    if(const double Excess=V.Dot(Down)-Cap;Excess>0.) B.SetPhysicsLinearVelocity(V-Down*Excess);
}
double BoundedSide(const FVector& P,double S,double Reach)
{
    const double X=APachinkoMachine::Coordinate(P).X;
    return (X<35.+Reach && S<0.) || (X>565.-Reach && S>0.)?-S:S;
}
}

void APachinkoGameMode::InitSkill()
{
    const TCHAR* Cmd=FCommandLine::Get();
    int32 Requested=0;
    FParse::Value(Cmd,TEXT("BogSkillShowcase="),Requested);
    bSkillSweep=SmokeCount>0 && Requested<0;
    bSkillDraftAudit=SmokeCount>0 && FParse::Param(Cmd,TEXT("BogSkillDraft"));
    if(bSkillDraftAudit) bRogueLoopAudit=true;
    if(SmokeCount>0 || bVideo){
        SkillShowcase=FMath::Clamp(Requested,0,BogSkillCardCount);
        FParse::Value(Cmd,TEXT("BogSkillFixture="),SkillFixture);
    }
    if(bSkillSweep){SkillShowcase=1;SkillFixture=1;}
}

void APachinkoGameMode::OfferSkillCards()
{
    if(Skill.Card){
        if(Skill.Phase==EBogSkillPhase::Active) SkillExpire();
        UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_END id=%02d hits=%d used=%d"),Skill.Card,Skill.Hits,Skill.Charge==0);
    }
    ClearSkillCard();
    FRandomStream Draft(uint32(ActiveSeed)*2246822519u+uint32(Round)*3266489917u+613u);
    for(int32 I=0;I<3;++I) SkillChoices[I]=I*10+Draft.RandRange(1,10);
    // The third offer is always an endgame card so the final crown tier has a relevant choice.
    if(SkillPending>=21 && SkillPending<=30) SkillChoices[2]=SkillPending;
    else SkillChoices[2]=21+Draft.RandRange(0,9);
    if(Runners.IsValidIndex(Selected) && Draft.RandRange(0,3)==0){
        const auto& R=Runners[Selected];
        if(R.bDNF || !R.Rank) SkillChoices[2]=29;
        else if(R.Rank>=4) SkillChoices[0]=Draft.RandRange(0,1)?10:1;
        else if(R.Contacts>=8) SkillChoices[1]=14;
    }
    UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_OFFER seed=%d choices=%d,%d,%d"),ActiveSeed,SkillChoices[0],SkillChoices[1],SkillChoices[2]);
}

bool APachinkoGameMode::PickSkillCard(int32 Choice)
{
    if(Phase!=EBogRacePhase::Results || RogueChoices[0] || Choice<0 || Choice>=3 || !SkillChoices[Choice]) return false;
    SkillPending=SkillChoices[Choice];
    UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_PICK id=%02d choice=%d seed=%d"),SkillPending,Choice+1,ActiveSeed);
    BuildReady(true);
    SetStatus(FString::Printf(TEXT("下局技能卡：%s"),BogSkillCard(SkillPending).Name));
    return true;
}

void APachinkoGameMode::ReleaseSkillCard()
{
    ClearSkillCard();
    Skill.Card=SkillShowcase?SkillShowcase:SkillPending;
    SkillPending=0;
    if(bSkillDraftAudit && ((SmokeRuns==1 && (Skill.Card!=SkillAuditPicked || !Skill.Card)) ||
       (SmokeRuns!=1 && Skill.Card))) ++SmokeFails;
    Skill.Owner=SkillShowcase?RogueTestOwner:Selected;
    Skill.Charge=Skill.Card?1:0;
    UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_START id=%02d owner=%d charge=%d round=%d"),Skill.Card,Skill.Owner,Skill.Charge,Round);
    if(Skill.Card) Skill.Phase=EBogSkillPhase::Ready;
}

void APachinkoGameMode::ClearSkillCard()
{
    if(Skill.Phase==EBogSkillPhase::Active) SkillExpire();
    Skill=FSkillRuntime{};
    SkillHistory.Reset();
    SkillFocus=0;
    for(int32& C:SkillChoices) C=0;
    bSkillFixturePlaced=false;
}

bool APachinkoGameMode::SkillResultsInput(APlayerController& PC)
{
    if(Phase!=EBogRacePhase::Results || !SkillChoices[0] || RogueChoices[0]) return false;
    if(PC.WasInputKeyJustPressed(EKeys::Left)) SkillFocus=(SkillFocus+2)%3;
    if(PC.WasInputKeyJustPressed(EKeys::Right)) SkillFocus=(SkillFocus+1)%3;
    for(int32 K=0;K<3;++K) if(PC.WasInputKeyJustPressed(DraftKeys[K])){PickSkillCard(K);return true;}
    if(PC.WasInputKeyJustPressed(EKeys::Enter)||PC.WasInputKeyJustPressed(EKeys::SpaceBar)) PickSkillCard(SkillFocus);
    else if(PC.WasInputKeyJustPressed(EKeys::LeftMouseButton)){
        int32 W=0,H=0;float X=0,Y=0;PC.GetViewportSize(W,H);
        if(PC.GetMousePosition(X,Y)) for(int32 I=0;I<3;++I)
            if(BogDraftRect(I,W,H).IsInside(FVector2D(X,Y))){PickSkillCard(I);break;}
    }
    return true;
}

void APachinkoGameMode::SkillUpdateInput(APlayerController& PC)
{
    if(RaceTime<SkillUnlockTime || !RogueAlive(Skill.Owner)) return;
    const bool bSpace=PC.WasInputKeyJustPressed(EKeys::SpaceBar);
    if(Skill.Phase==EBogSkillPhase::Active && Skill.Card==9 && bSpace && !Skill.bSecondUsed &&
       RaceTime>=Skill.At+.7 && RaceTime<=Skill.SecondAt){
        auto& Body=*Balls[Skill.Owner].Body;
        AddVelocity(Body,Forward(Body)*70.);
        Skill.bSecondUsed=true;SkillEffect(TEXT("gear_2"));return;
    }
    if(Skill.Phase==EBogSkillPhase::Aiming){
        if(PC.WasInputKeyJustPressed(EKeys::Escape)||PC.WasInputKeyJustPressed(EKeys::RightMouseButton)){SkillCancel();return;}
        if(PC.WasInputKeyJustPressed(EKeys::Left)){Skill.Side=-1;Skill.bAimPoint=false;}
        if(PC.WasInputKeyJustPressed(EKeys::Right)){Skill.Side=1;Skill.bAimPoint=false;}
        const auto& D=BogSkillCard(Skill.Card);
        float X=0,Y=0;
        if(D.bNeedsTarget && PC.GetMousePosition(X,Y)){
            double Best=FMath::Square(22.);
            for(int32 I=0;I<Balls.Num();++I) if(SkillValidTarget(I)){
                const FVector P=Balls[I].Body->GetComponentLocation();
                FVector2D Screen;
                if(!PC.ProjectWorldLocationToScreen(P,Screen)) continue;
                const double Dist=(Screen-FVector2D(X,Y)).SizeSquared();
                if(Dist<Best){Best=Dist;Skill.Target=I;}
            }
        }
        if(PC.WasInputKeyJustPressed(EKeys::Q)) SkillCycleTarget();
        if(D.bNeedsLocation){
            FVector Point;
            if(SkillAimPoint(Point,true,&PC) || (!Skill.bAimPoint && SkillAimPoint(Point,false))){
                Skill.Location=Point;Skill.bAimPoint=true;
            }
        }
        if(bSpace || PC.WasInputKeyJustPressed(EKeys::LeftMouseButton)) SkillActivate();
    } else if(Skill.Phase==EBogSkillPhase::Ready && bSpace) SkillActivate();
}

void APachinkoGameMode::SkillCycleTarget()
{
    if(!BogSkillCard(Skill.Card).bNeedsTarget){Skill.Side*=-1;Skill.bAimPoint=false;return;}
    for(int32 I=1;I<=Balls.Num();++I){
        const int32 Candidate=(Skill.Target+I+Balls.Num())%Balls.Num();
        if(SkillValidTarget(Candidate)){Skill.Target=Candidate;return;}
    }
}

bool APachinkoGameMode::SkillValidTarget(int32 Target) const
{
    if(Target==Skill.Owner || !RogueAlive(Target) || !RogueAlive(Skill.Owner)) return false;
    if(IsInFinaleSpringPortal(Target) || IsInFinaleSpringPortal(Skill.Owner)) return false;
    const auto& O=*Balls[Skill.Owner].Body;
    const auto& T=*Balls[Target].Body;
    const auto P=T.GetComponentLocation(), From=O.GetComponentLocation();
    const int32 Id=Skill.Card;
    const double Limit=Id==14?75.:Id==20?100.:Id==10?170.:300.;
    if(FVector::DistSquared(P,From)>FMath::Square(Limit)) return false;
    if(Id==10){
        const double Ahead=(P-From).Dot(Down);
        if(Ahead<=0.) return false;
        int32 Between=0;
        for(int32 I=0;I<Balls.Num();++I) if(I!=Target && I!=Skill.Owner && RogueAlive(I)){
            const double D=(Balls[I].Body->GetComponentLocation()-From).Dot(Down);
            Between+=D>0. && D<Ahead;
        }
        return Between<3;
    }
    if(Id==13 || Id==16){
        FCollisionQueryParams Q(SCENE_QUERY_STAT(SkillTrackContact),false,T.GetOwner());
        for(const auto& B:Balls) if(IsValid(B.Body)) Q.AddIgnoredActor(B.Body->GetOwner());
        return GetWorld()->LineTraceTestByChannel(P,P+Down*(Machine->RunnerRadius(Target)+7.),BogMarbleChannel,Q);
    }
    const auto Map=Machine->Coordinate(P);
    if(Id==17) return Map.X>25. && Map.X<575.;
    if(Id==18){FVector L,R;return Machine->SkillFork(P,L,R);}
    return true;
}

bool APachinkoGameMode::SkillLegalPosition(int32 Runner,const FVector& P,const FVector* From) const
{
    const auto M=Machine->Coordinate(P);
    if(M.X<23. || M.X>577. || M.Y<0. || M.Y>Machine->GoalDistance()-80./Unit) return false;
    const double Radius=Machine->RunnerRadius(Runner);
    if(M.Y<Machine->Boundary(6) && (M.Z<Radius+.2 || M.Z>19.2-Radius-.2)) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(SkillMovement),false,Balls[Runner].Body->GetOwner());
    const auto Shape=FCollisionShape::MakeSphere(Radius+.1);
    if(GetWorld()->OverlapBlockingTestByChannel(P,FQuat::Identity,BogMarbleChannel,Shape,Q)) return false;
    return !From || !GetWorld()->SweepTestByChannel(*From,P,FQuat::Identity,BogMarbleChannel,Shape,Q);
}

bool APachinkoGameMode::SkillAimPoint(FVector& Out,bool bCursor,APlayerController* PC) const
{
    if(!RogueAlive(Skill.Owner)) return false;
    const auto P=Balls[Skill.Owner].Body->GetComponentLocation(), C=Machine->Coordinate(P);
    float X=0,Y=0;
    if(bCursor && (!PC || !PC->GetMousePosition(X,Y))) return false;
    double Best=bCursor?FMath::Square(35.):TNumericLimits<double>::Max();
    bool Found=false;
    const auto Check=[&](const FVector& V){
        if(FVector::DistSquared(P,V)>FMath::Square(170.) || !SkillLegalPosition(Skill.Owner,V)) return;
        double D=FVector::DistSquared(P,V);
        if(bCursor){
            FVector2D Screen;
            if(!PC->ProjectWorldLocationToScreen(V,Screen))return;
            D=(Screen-FVector2D(X,Y)).SizeSquared();
        }
        if(D<Best){Best=D;Out=V;Found=true;}
    };
    if(Skill.Card==19 || Skill.Card==27){
        FVector L,R;
        if(!Machine->SkillFork(P,L,R)) return false;
        const auto Branch=[&](const FVector& V){
            const auto B=Machine->Coordinate(V);
            for(double Offset:{0.,35.,70.,-35.}) Check(Machine->RacePoint(B.X,B.Y+Offset,B.Z));
        };
        if(bCursor || Skill.Side<0) Branch(L);
        if(bCursor || Skill.Side>0) Branch(R);
    } else {
        for(int32 I=0;I<Machine->Slots.Num();++I){
            if(Skill.Card==23 && Props.IsValidIndex(I) && Props[I].Kind!=EBogProp::Empty) continue;
            Check(Machine->Slots[I].Center);
        }
        for(double Ahead:{35.,70.,115.,180.}) for(double Offset:{0.,45.,-45.,80.,-80.}){
            const auto Q=Machine->RacePoint(C.X+Offset,C.Y+Ahead,C.Z);
            if(Skill.Card==23){
                if(C.Y+Ahead>=Machine->Boundary(6)) continue;
                // Permit an open placement pocket or an empty workshop socket.
                // A box sweep checks clearance across the short ramp's span.
                const double Radius=Machine->RunnerRadius(Skill.Owner);
                FCollisionQueryParams Query(SCENE_QUERY_STAT(SkillRampSpace),false);
                for(const auto& B:Balls) if(IsValid(B.Body)) Query.AddIgnoredActor(B.Body->GetOwner());
                if(GetWorld()->SweepTestByChannel(Q-Across*17.,Q+Across*17.,FQuat::Identity,
                    BogMarbleChannel,FCollisionShape::MakeSphere(Radius),Query)) continue;
                bool bOccupied=false;
                for(int32 I=0;I<Machine->Slots.Num();++I)
                    if(Props.IsValidIndex(I) && Props[I].Kind!=EBogProp::Empty &&
                       FVector::DistSquared(Q,Machine->Slots[I].Center)<FMath::Square(25.)) bOccupied=true;
                if(bOccupied)continue;
            }
            Check(Q);
        }
    }
    return Found;
}

bool APachinkoGameMode::SkillActivate()
{
    if(Phase!=EBogRacePhase::Racing || RaceTime<SkillUnlockTime || !Skill.Charge ||
       !RogueAlive(Skill.Owner) || (Skill.Phase!=EBogSkillPhase::Ready && Skill.Phase!=EBogSkillPhase::Aiming)) return false;
    if(IsInFinaleSpringPortal(Skill.Owner))
    {
        SetStatus(TEXT("通过传送槽后可使用技能，充能保留"),false);
        return false;
    }
    const int32 Id=Skill.Card;
    const auto& D=BogSkillCard(Id);
    const auto Notice=[&](const FString& Message){Skill.EffectStep=RaceTime+1.45;SetStatus(Message,false);};
    if(Skill.Phase==EBogSkillPhase::Ready && (D.bNeedsTarget || D.bNeedsLocation || Id==2 || Id==21)){
        Skill.At=RaceTime;Skill.Phase=EBogSkillPhase::Aiming;Skill.EffectStep=0.;
        Skill.Target=INDEX_NONE;Skill.bAimPoint=false;Skill.Side=1;
        if(D.bNeedsTarget){
            const auto P=Balls[Skill.Owner].Body->GetComponentLocation();
            double Min=TNumericLimits<double>::Max();
            for(int32 I=0;I<Balls.Num();++I) if(SkillValidTarget(I)){
                const double Dist=FVector::DistSquared(P,Balls[I].Body->GetComponentLocation());
                if(Dist<Min){Min=Dist;Skill.Target=I;}
            }
            if(Skill.Target==INDEX_NONE){SkillCancel();Notice(TEXT("附近没有可用目标"));return false;}
        }
        if(D.bNeedsLocation) Skill.bAimPoint=SkillAimPoint(Skill.Location,false);
        UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_AIM id=%02d target=%d"),Id,Skill.Target);
        return true;
    }
    if(D.bNeedsTarget && !SkillValidTarget(Skill.Target)){Notice(TEXT("目标已失效，充能保留"));return false;}
    if(D.bNeedsLocation && (!Skill.bAimPoint || !SkillLegalPosition(Skill.Owner,Skill.Location) ||
       FVector::DistSquared(Balls[Skill.Owner].Body->GetComponentLocation(),Skill.Location)>FMath::Square(170.))){
        Notice(TEXT("请选择有效落点，充能保留"));return false;
    }
    if(!SkillExecute(Skill.Target,Skill.Location)){Notice(FString::Printf(TEXT("当前不可释放：%s"),D.Condition));return false;}
    Skill.Charge=0;Skill.At=RaceTime;Skill.Phase=EBogSkillPhase::Active;Skill.EffectStep=0.;
    const auto P=Balls[Skill.Owner].Body->GetComponentLocation();
    PushEvent(D.Name,FString::Printf(TEXT("技能卡 · %s"),D.Action),D.Accent);
    FeedbackCue(EBogCue::Jet,P,D.Accent,Skill.Owner);
    CoinSound(Id<=10?715.:Id<=20?282.:520.,.22,0.,.18);
    if(Id>20) CoinSound(780.,.13,0.,.26);
    UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_CAST id=%02d target=%d race=%.3f charge=%d"),Id,Skill.Target,RaceTime,Skill.Charge);
    return true;
}

void APachinkoGameMode::SkillCancel()
{
    if(Skill.Phase!=EBogSkillPhase::Aiming) return;
    Skill.Phase=EBogSkillPhase::Ready;Skill.Target=INDEX_NONE;Skill.bAimPoint=false;
    Skill.EffectStep=RaceTime+1.45;
    SetStatus(TEXT("已取消瞄准，充能保留"));
}

void APachinkoGameMode::SkillEffect(const TCHAR* What,int32 Target)
{
    ++Skill.Hits;
    UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_EFFECT id=%02d action=%s target=%d race=%.3f hits=%d"),Skill.Card,What,Target,RaceTime,Skill.Hits);
}

bool APachinkoGameMode::SkillExecute(int32 Target,const FVector& Location)
{
    if(!RogueAlive(Skill.Owner)) return false;
    auto& O=*Balls[Skill.Owner].Body;
    auto* T=RogueAlive(Target)?Balls[Target].Body.Get():nullptr;
    if(BogSkillCard(Skill.Card).bNeedsTarget && !T) return false;
    const FVector P=O.GetComponentLocation(), V=O.GetPhysicsLinearVelocity(), F=Forward(O);
    const FVector C=Machine->Coordinate(P);
    const double ToGoal=(Machine->GoalDistance()-C.Y)*Unit;
    const double Speed=V.Size()>20.?V.Size():180.;
    const int32 Id=Skill.Card;
    double Duration=.4;
    FVector Left,Right,Point,Wind;
    int32 Feature=INDEX_NONE;
    Skill.OwnerBody=&O;Skill.TargetBody=T;Skill.From=P;Skill.Direction=F;
    Skill.Layer=Machine->RaceLayer(P);
    const auto Effect=[&](const TCHAR* What){SkillEffect(What,Target);};
    switch(Id){
    case 1:
        if(ToGoal<=80.) return false;
        AddVelocity(O,F*(Speed+95.));Duration=2.1;Effect(TEXT("burst"));break;
    case 2:{
        const FVector To=P+Across*(42.*Skill.Side);
        if(!SkillLegalPosition(Skill.Owner,To,&P)) return false;
        O.SetWorldLocation(To,false,nullptr,ETeleportType::TeleportPhysics);O.SetPhysicsLinearVelocity(V*.78);
        Balls[Skill.Owner].Previous=To;Duration=.35;Effect(TEXT("swept_lane_shift"));break;}
    case 3:{
        bool bNearPad=false;
        for(const auto& Pad:Machine->Slots) if(FVector::Dist(P,Pad.Center)<100.){bNearPad=true;break;}
        if(!bNearPad && !Machine->NearRaceFeature(P,EBogRaceFeature::Ramp,85.,Point,Feature)) return false;
        AddVelocity(O,-Down*330.+F*55.);Duration=.8;Effect(TEXT("spring_launch"));break;}
    case 4:
        if(C.Y>=Machine->Boundary(6)) return false;
        O.SetPhysicsLinearVelocity(V+F*(Speed*.28));Duration=.85;Effect(TEXT("rail_dash"));break;
    case 5:
        Skill.Ghost=P-F*12.;AddVelocity(O,F*150.);Duration=1.4;Effect(TEXT("echo_spawn"));break;
    case 6:
        if(ToGoal<=0. || ToGoal>250.) return false;
        AddVelocity(O,Down*(ToGoal<55.?65.:130.));Duration=.4;Effect(TEXT("finish_slingshot"));break;
    case 7:{
        const bool bWind=Machine->SkillWind(P,0.,Feature,Point,Wind);
        AddVelocity(O,F*(Speed*(bWind?.35:.12)));
        if(bWind) Machine->SetSkillWind(Feature,.5);
        Duration=1.5;Effect(bWind?TEXT("wind_assist"):TEXT("draft_assist"));break;}
    case 8:
        Skill.Collision=O.GetCollisionResponseToChannel(BogMarbleChannel);
        O.SetCollisionResponseToChannel(BogMarbleChannel,ECR_Ignore);Duration=1.1;Effect(TEXT("phase_marble_only"));break;
    case 9:
        AddVelocity(O,F*95.);Skill.SecondAt=RaceTime+1.7;Duration=1.7;Effect(TEXT("gear_1"));break;
    case 10:
        AddVelocity(O,(T->GetComponentLocation()-P).GetSafeNormal(1.e-6,Down)*110.);Duration=.6;Effect(TEXT("grapple"));break;
    case 11:
        Skill.TargetMass=T->GetMass();T->SetMassOverrideInKg(NAME_None,Skill.TargetMass*1.65f,true);
        Duration=2.;Effect(TEXT("mass_165_pct"));break;
    case 12:
        Duration=.9;T->SetPhysicsLinearVelocity(T->GetPhysicsLinearVelocity()-Across*T->GetPhysicsLinearVelocity().Dot(Across)*.5);
        Effect(TEXT("freeze_turn"));break;
    case 13:
        Skill.SpeedCap=FMath::Max(0.,DownSpeed(*T)*.78);LimitDown(*T,Skill.SpeedCap);
        Duration=.6;Effect(TEXT("brake_lock"));break;
    case 14:{
        const auto Q=T->GetComponentLocation();
        const double Sign=(Q-P).Dot(Across)>=0.?1.:-1.;
        AddVelocity(O,Across*(75.*BoundedSide(P,-Sign,15.)));
        AddVelocity(*T,Across*(75.*BoundedSide(Q,Sign,15.)));
        Duration=.4;Effect(TEXT("repulsion"));break;}
    case 15:{
        const auto At=T->GetComponentLocation();
        for(int32 I=0;I<Balls.Num();++I) if(I!=Target && I!=Skill.Owner && RogueAlive(I) &&
            FVector::DistSquared(At,Balls[I].Body->GetComponentLocation())<FMath::Square(45.)){
            auto& B=*Balls[I].Body;
            B.SetPhysicsLinearVelocity(B.GetPhysicsLinearVelocity()*.9);Skill.Affected|=uint8(1<<I);SkillEffect(TEXT("chain_pulse"),I);
        }
        if(!Skill.Affected){T->SetPhysicsLinearVelocity(T->GetPhysicsLinearVelocity()*.94);Duration=.3;Effect(TEXT("chain_single"));}
        else Duration=.5;
        break;}
    case 16:
        LimitDown(*T,20.);Duration=.8;Effect(TEXT("red_light_cap"));break;
    case 17:
        Skill.Damping=T->GetLinearDamping();T->SetLinearDamping(Skill.Damping+1.2f);
        AddVelocity(*T,Across*(210.*BoundedSide(T->GetComponentLocation(),(ActiveSeed+Target)%2?1.:-1.,35.)));
        Duration=1.;Effect(TEXT("imbalance"));break;
    case 18:{
        const auto Q=T->GetComponentLocation();
        if(!Machine->SkillFork(Q,Left,Right)) return false;
        Skill.Location=Machine->Coordinate(Q).X>300.?Left:Right;
        Duration=3.;Effect(TEXT("switch_branch"));break;}
    case 19:
        if(!Machine->SkillFork(P,Left,Right)) return false;
        Skill.Location=Location;Duration=2.2;Effect(TEXT("block_branch_field"));break;
    case 20:
        Skill.Mass=O.GetMass();Skill.TargetMass=T->GetMass();
        O.SetMassOverrideInKg(NAME_None,Skill.TargetMass,true);T->SetMassOverrideInKg(NAME_None,Skill.Mass,true);
        Duration=2.;Effect(TEXT("mass_swap"));break;
    case 21:
        Duration=.9;Effect(Skill.Side>0?TEXT("magnet_attract"):TEXT("magnet_repel"));break;
    case 22:
        if(!Machine->SkillWind(P,30.,Feature,Point,Wind))return false;
        Machine->SetSkillWind(Feature,1.4);Skill.Location=Point;AddVelocity(O,F*(Speed*.15));Duration=1.4;Effect(TEXT("reverse_wind"));break;
    case 23:
        Skill.Location=Location;Duration=2.2;Effect(TEXT("ramp_placed"));break;
    case 24:
        Skill.Location=Location;Duration=1.2;Effect(TEXT("cushion_placed"));break;
    case 25:{
        if(ToGoal<=80. || !Machine->SkillFork(P,Left,Right)) return false;
        const FVector To=P+Down*70.;
        if(!SkillLegalPosition(Skill.Owner,To,&P)) return false;
        O.SetWorldLocation(To,false,nullptr,ETeleportType::TeleportPhysics);
        Skill.Location=To;Duration=.55;Effect(TEXT("swept_fold"));break;}
    case 26:
        if(Skill.Layer==INDEX_NONE)return false;
        Duration=2.;Effect(TEXT("reveal_true_port"));break;
    case 27:
        if(!Machine->SkillFork(P,Left,Right))return false;
        Skill.Location=Location;
        Machine->SetSkillRoute(Machine->Coordinate(Location).X>=300.?1:-1,2.5);
        Duration=2.5;Effect(TEXT("swap_signposts"));break;
    case 28:
        if(!Machine->SkillOverloadPoint(P,45.,Feature,Point))return false;
        Skill.Feature=Feature;Skill.Location=Point;Machine->SetSkillOverload(Feature,1.);
        Duration=1.;Effect(TEXT("overload_150_pct"));break;
    case 29:{
        const FSkillSample* Snapshot=nullptr;
        for(int I=SkillHistory.Num()-1;I>=0;--I){
            const auto& E=SkillHistory[I];
            if(RaceTime-E.At>=.57 && RaceTime-E.At<=.68 && FVector::DistSquared(E.P,P)<=FMath::Square(35.) &&
               SkillLegalPosition(Skill.Owner,E.P)){Snapshot=&E;break;}
        }
        if(!Snapshot) return false;
        O.SetWorldLocation(Snapshot->P,false,nullptr,ETeleportType::TeleportPhysics);
        O.SetPhysicsLinearVelocity(Snapshot->V);O.SetPhysicsAngularVelocityInRadians(Snapshot->Spin);
        Balls[Skill.Owner].Previous=Snapshot->P;
        Skill.Location=Snapshot->P;Skill.Collision=O.GetCollisionResponseToChannel(BogMarbleChannel);
        O.SetCollisionResponseToChannel(BogMarbleChannel,ECR_Ignore);
        Duration=.4;Effect(TEXT("rewind_snapshot"));break;}
    case 30:
        if(Skill.Layer!=2)return false;
        Machine->SetSkillDiskSlow(Skill.Layer,1.);Duration=1.;Effect(TEXT("local_time_field"));break;
    default:return false;
    }
    Skill.Until=RaceTime+Duration;
    return true;
}

void APachinkoGameMode::SkillTick(float Dt)
{
    if(!Skill.Card || Skill.Phase==EBogSkillPhase::Used) return;
    const int32 FixtureCard=Skill.Card;
    const bool bStageOnCast=FixtureCard==7 || FixtureCard==15 || FixtureCard==23 || FixtureCard==30;
    if(SkillShowcase && SkillFixture && !bSkillFixturePlaced &&
       RaceTime>=(bStageOnCast?SkillUnlockTime+.24:.30)){
        SetupSkillFixture();
        if(bSkillSweep && Skill.Card==1){
            const bool Guarded=!SkillActivate() && Skill.Charge==1;
            if(!Guarded)++SmokeFails;
            UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_INPUT_CHECK early=%d"),Guarded);
        }
    }
    if(!RogueAlive(Skill.Owner)){
        if(Skill.Phase==EBogSkillPhase::Active)SkillExpire();
        else Skill.Phase=EBogSkillPhase::Used;
        return;
    }
    if(IsInFinaleSpringPortal(Skill.Owner))
    {
        if(Skill.Phase==EBogSkillPhase::Active && RaceTime>=Skill.Until) SkillExpire();
        if(Skill.Phase==EBogSkillPhase::Aiming) SkillCancel();
        return;
    }
    auto& O=*Balls[Skill.Owner].Body;
    const auto P=O.GetComponentLocation();
    if(Skill.Card==29 && Skill.Charge && (SkillHistory.IsEmpty() || RaceTime-SkillHistory.Last().At>=.025)){
        if(SkillLegalPosition(Skill.Owner,P))SkillHistory.Add({RaceTime,P,O.GetPhysicsLinearVelocity(),O.GetPhysicsAngularVelocityInRadians()});
        while(!SkillHistory.IsEmpty() && RaceTime-SkillHistory[0].At>.78)SkillHistory.RemoveAt(0,1,EAllowShrinking::No);
    }
    if(Skill.Phase==EBogSkillPhase::Aiming && RaceTime-Skill.At>AimTime)SkillCancel();
    if(SkillShowcase && RaceTime>=SkillUnlockTime+.24 && Skill.Charge){
        if(Skill.Phase==EBogSkillPhase::Ready){
            SkillActivate();
            if(bSkillSweep && Skill.Card==11 && Skill.Phase==EBogSkillPhase::Aiming){
                SkillCancel();
                const bool Safe=Skill.Charge==1 && Skill.Phase==EBogSkillPhase::Ready;
                if(!Safe)++SmokeFails;
                UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_INPUT_CHECK cancel=%d"),Safe);
                SkillActivate();
            }
        }
        if(Skill.Phase==EBogSkillPhase::Aiming){
            if(!Skill.bAimPoint && BogSkillCard(Skill.Card).bNeedsLocation){
                Skill.Side*=-1;Skill.bAimPoint=SkillAimPoint(Skill.Location,false);
            }
            if(Skill.Card==2 && !SkillActivate()){Skill.Side*=-1;SkillActivate();}
            else if(Skill.Card!=2) SkillActivate();
        }
    }
    if(Skill.Phase!=EBogSkillPhase::Active)return;
    const int32 Id=Skill.Card, Target=Skill.Target;
    const double Age=RaceTime-Skill.At;
    if(RaceTime>=Skill.Until || (BogSkillCard(Id).bNeedsTarget && Id!=10 && !RogueAlive(Target))){SkillExpire();return;}
    if(IsInFinaleSpringPortal(Target)) return;
    if(Id==9 && SkillShowcase && !Skill.bSecondUsed && Age>=.72){
        AddVelocity(O,Forward(O)*70.);Skill.bSecondUsed=true;SkillEffect(TEXT("gear_2"));
    }
    if(Id==1 || Id==2 || Id==4){
        const double Response=Id==4?9.:Id==2?3.:Age>=.9?2.5:0.;
        if(Response>0.){
            const FVector V=O.GetPhysicsLinearVelocity();
            O.SetPhysicsLinearVelocity(V-Across*V.Dot(Across)*(1.-FMath::Exp(-Dt*Response)));
        }
        if(Id==4) O.AddForce(Down*85.,NAME_None,true);
    }
    if(Id==5){
        const FVector Next=Skill.Ghost+Skill.Direction*(Dt*155.);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(SkillEcho),false);
        for(const auto& B:Balls) if(IsValid(B.Body)) Query.AddIgnoredActor(B.Body->GetOwner());
        if(!GetWorld()->SweepTestByChannel(Skill.Ghost,Next,FQuat::Identity,BogMarbleChannel,FCollisionShape::MakeSphere(2.),Query))
            Skill.Ghost=Next;
    }
    if(Id==7 && Age>.5){
        int32 IdWind;FVector Point,Wind;
        if(Machine->SkillWind(P,0.,IdWind,Point,Wind))O.AddForce(-Wind*Machine->RunnerStats(Skill.Owner).WindAcceleration(),NAME_None,true);
    }
    if(Id==12 && RogueAlive(Target)){
        auto& T=*Balls[Target].Body; const auto V=T.GetPhysicsLinearVelocity();
        T.SetPhysicsLinearVelocity(V-Across*V.Dot(Across)*(1.-FMath::Exp(-Dt*6.)));
    }
    if(Id==13 || Id==16){
        if(RogueAlive(Target))LimitDown(*Balls[Target].Body,Id==16?20.:Skill.SpeedCap);
    }
    if(Id==18 && RogueAlive(Target)){
        auto& T=*Balls[Target].Body;const auto Q=T.GetComponentLocation();
        const double Side=(Skill.Location-Q).Dot(Across);
        T.AddForce(Across*FMath::Clamp(Side*13.,-450.,450.),NAME_None,true);
        if((Q-Skill.Location).Dot(Down)>20.){SkillExpire();return;}
    }
    if(Id!=5 && Id!=8 && Id!=19 && Id!=21 && Id!=23 && Id!=24 && Id!=30)return;
    for(int32 I=0;I<Balls.Num();++I){
        if(!RogueAlive(I) || (I==Skill.Owner && Id!=19 && Id!=23 && Id!=24)) continue;
        auto& B=*Balls[I].Body;
        const auto Q=B.GetComponentLocation(), V=B.GetPhysicsLinearVelocity(), D=Q-Skill.Location;
        const uint8 Bit=uint8(1<<I);
        const bool bNew=!(Skill.Affected&Bit);
        const auto Hit=[&](const TCHAR* What){Skill.Affected|=Bit;SkillEffect(What,I);};
        if((Id==5 && FVector::DistSquared(Q,Skill.Ghost)<FMath::Square(10.)) ||
           (Id==8 && FVector::DistSquared(Q,P)<FMath::Square(13.))){
            if(bNew){B.SetPhysicsLinearVelocity(V*(Id==5?.88:.92));Hit(Id==5?TEXT("echo_hit"):TEXT("phase_wake"));}
        }else if(Id==19 && FMath::Abs(D.Dot(Down))<37. && FMath::Abs(D.Dot(Across))<33.){
            const double Side=Machine->Coordinate(Skill.Location).X>=300.?-1.:1.;
            B.AddForce(Across*(Side*470.),NAME_None,true);
            if(bNew)Hit(TEXT("branch_diverted"));
        }else if(Id==21){
            const auto Delta=P-Q;
            const double Distance=Delta.Size();
            if(Distance<65. && Distance>1.){
                const auto Planar=Delta-Face*Delta.Dot(Face);
                B.AddForce(Planar.GetSafeNormal()*(Skill.Side*520.*(1.-Distance/65.)),NAME_None,true);
                if(bNew)Hit(TEXT("magnet_contact"));
            }
        }else if(Id==23 && !Skill.bFieldTriggered &&
                (FMath::Abs(D.Dot(Down))<45. || (Balls[I].Previous-Skill.Location).Dot(Down)*D.Dot(Down)<0.) &&
                FMath::Abs(D.Dot(Across))<21. && FMath::Abs(D.Dot(Face))<12.){
            AddVelocity(B,-Down*230.);Skill.bFieldTriggered=true;Hit(TEXT("ramp_contact"));
        }else if(Id==24 && D.SizeSquared()<FMath::Square(42.)){
            if(bNew){B.SetPhysicsLinearVelocity(V-Across*V.Dot(Across)*.35);Hit(TEXT("cushion_contact"));}
            B.AddForce(Across*FMath::Clamp(-D.Dot(Across)*4.,-100.,100.),NAME_None,true);
        }else if(Id==30 && FVector::DistSquared(Q,P)<FMath::Square(90.)){
            B.SetPhysicsLinearVelocity(V*(bNew?.35:FMath::Exp(-Dt*4.)));
            if(bNew)Hit(TEXT("local_time_contact"));
        }
    }
}

void APachinkoGameMode::SkillExpire()
{
    if(Skill.Phase!=EBogSkillPhase::Active)return;
    const int32 Id=Skill.Card;
    if(auto* O=Skill.OwnerBody.Get()){
        if(Id==8 || Id==29){
            const bool bFatePhase=Rogue.Card==1 && Rogue.Owner==Skill.Owner && Rogue.Until>RaceTime;
            O->SetCollisionResponseToChannel(BogMarbleChannel,bFatePhase?ECR_Ignore:Skill.Collision);
        }
        if(Id==20)O->SetMassOverrideInKg(NAME_None,Skill.Mass,true);
    }
    if(auto* T=Skill.TargetBody.Get()){
        if(Id==11 || Id==20)T->SetMassOverrideInKg(NAME_None,Skill.TargetMass,true);
        if(Id==17)T->SetLinearDamping(Skill.Damping);
    }
    if(SkillShowcase){
        const auto* OwnerBody=Skill.OwnerBody.Get();
        const auto* TargetBody=Skill.TargetBody.Get();
        bool Restored=true;
        if(Id==11 || Id==20) Restored=TargetBody && FMath::IsNearlyEqual(TargetBody->GetMass(),Skill.TargetMass,.001f);
        if(Id==20) Restored=Restored && OwnerBody && FMath::IsNearlyEqual(OwnerBody->GetMass(),Skill.Mass,.001f);
        if(Id==17) Restored=TargetBody && FMath::IsNearlyEqual(TargetBody->GetLinearDamping(),Skill.Damping,.001f);
        if(Id==8 || Id==29) Restored=OwnerBody && OwnerBody->GetCollisionResponseToChannel(BogMarbleChannel)==Skill.Collision;
        UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_RESTORE id=%02d pass=%d"),Id,Restored);
        if(bSkillSweep && !Restored) ++SmokeFails;
    }
    if(Machine)Machine->ClearSkillMechanisms();
    Skill.Phase=EBogSkillPhase::Used;
    UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_EXPIRE id=%02d hits=%d charge=%d"),Id,Skill.Hits,Skill.Charge);
}

void APachinkoGameMode::SetupSkillFixture()
{
    bSkillFixturePlaced=true;
    if(!RogueAlive(Skill.Owner))return;
    const auto P=Machine->SkillFixturePoint(Skill.Card);
    FVector Anchor=P;
    if(Skill.Card==13 || Skill.Card==16){
        FVector Ramp;int32 Id;
        if(Machine->NearRaceFeature(P,EBogRaceFeature::Ramp,170.,Ramp,Id)) Anchor=Ramp-Down*8.;
    }
    const auto C=Machine->Coordinate(Anchor);
    for(int32 I=0;I<Balls.Num();++I) if(RogueAlive(I)){
        const auto Q=Machine->RacePoint(C.X+(I-Skill.Owner)*17.,C.Y+(I==Skill.Owner?0.:24.+I*2.),C.Z);
        auto& B=*Balls[I].Body;
        B.SetWorldLocation(Q,false,nullptr,ETeleportType::TeleportPhysics);
        B.SetPhysicsLinearVelocity((Skill.Card==15 || Skill.Card==30)?Down*60.:FVector::ZeroVector);
        B.SetEnableGravity(false);Balls[I].Previous=Q;
    }
    if(Skill.Card==29)Balls[Skill.Owner].Body->SetPhysicsLinearVelocity(Down*20.);
    UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_FIXTURE id=%02d owner=%d y=%.2f"),Skill.Card,Skill.Owner,C.Y);
}

void APachinkoGameMode::FinishSkillSweep()
{
    const bool RefusesRepeat=Skill.Charge!=0 || !SkillActivate();
    const bool Pass=RefusesRepeat && Skill.Charge==0 && Skill.Hits>0 && Skill.Phase==EBogSkillPhase::Used &&
        (Skill.Card!=9 || Skill.bSecondUsed);
    if(!Pass) ++SmokeFails;
    UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_SWEEP id=%02d pass=%d hits=%d"),SkillShowcase,Pass,Skill.Hits);
    if(SkillShowcase==BogSkillCardCount){
        UE_LOG(LogTemp,Display,TEXT("CARD_SKILL_SWEEP_RESULT passed=%d total=%d"),BogSkillCardCount-SmokeFails,BogSkillCardCount);
        FPlatformMisc::RequestExitWithStatus(false,SmokeFails?1:0);return;
    }
    ++SkillShowcase;
    BuildReady(false);StartCountdown(false);
}
