#include "PachinkoFeedback.h"
#include "PachinkoMachine.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"

namespace {
const FLinearColor Gold(.98f,.51f,.075f), Warm(1.f,.86f,.58f), Mint(.12f,1.f,.74f), Violet(.65f,.22f,1.f);
const FVector Front(1,0,0), Across(0,1,0), Up(0,0,1);
const FVector BoardUp(-.104528,0,.994522);
const FVector ApronOffset=Front*APachinkoMachine::CabinetApronExtension;
constexpr double TrailSampleInterval=1./72.;
constexpr double TrailMaxAge=.34;
constexpr double TrailBreakDistance=58.;
double Eased(double u){u=FMath::Clamp(u,0.,1.);return u*u*(3.-2.*u);}
FLinearColor Ink(FLinearColor color,double energy){color.A=FMath::Clamp(float(energy),0.f,1.f);return color;}
FLinearColor TrailColor(FLinearColor Color)
{
    return FMath::Lerp(Color/FMath::Max(.18f,FMath::Max3(Color.R,Color.G,Color.B)),FLinearColor::White,.08f);
}
}

void FBogFeedback::Reset(int32 Seed)
{
    ArtRandom.Initialize(Seed^0x388ac259);
    TrailRandom.Initialize(Seed^0x28d79d6b);
    Sparks.Reset();Pulses.Reset();Labels.Reset();Kicks.Reset();
    for(auto& T:Tails)
    {
        T.Points.Reset();
        T.Particles.Reset(MaxTrailParticles);
        T.Speed=T.Jet=T.EmissionCarry=0.;
    }
    CrownAt=GoAt=StageAt=LastRumble=LastSpring=-100;Stage=0;
    CrownColor=StageColor=Warm;PeakShake=0;ImpactCount=HeavyCount=TailFrames=DrawnPeak=PeakTrailParticles=0;
    for(int32 i=0;i<BogRunnerCount;++i)StrikeAt[i]=HeavyAt[i]=-100;
}

void FBogFeedback::Burst(FVector At,FVector Axis,FLinearColor Color,int32 Num,double Power,double Now,bool Foil)
{
    const FVector dir=Axis.GetSafeNormal(UE_SMALL_NUMBER,Up);
    for(int32 i=0;i<Num && Sparks.Num()<180;++i){
        FVector Cone=ArtRandom.VRand();
        if(!Foil)Cone.X*=.38;
        FVector Vel=(Cone*.82+dir*.68).GetSafeNormal()*ArtRandom.FRandRange(48.f,185.f)*Power;
        if(Foil)Vel=(dir*.9+Cone*.63)*ArtRandom.FRandRange(74.f,152.f)*Power;
        const double Life=Foil?ArtRandom.FRandRange(.8f,1.7f):ArtRandom.FRandRange(.16f,.51f);
        FLinearColor C= i%5==0?Warm:(Foil&&i%4==0?Mint:Color);
        Sparks.Add({At,Vel,FVector(0,0,Foil?-196.:-108.),C,Now,Life,ArtRandom.FRandRange(Foil?1.6f:.48f,Foil?3.3f:1.12f),
            ArtRandom.FRandRange(-9.f,9.f),Foil});
    }
}
void FBogFeedback::Ring(FVector At,FVector Right,FVector NormalUp,FLinearColor Color,double Radius,double Life,double Strength,double Now)
{
    if(Pulses.Num()<24)Pulses.Add({At,Right,NormalUp,Color,Now,Life,Radius,Strength});
}
void FBogFeedback::Impact(FVector Point,FVector Normal,FVector Velocity,FLinearColor Color,double Strength,bool Heavy,bool Rim,double Now)
{
    ++ImpactCount;
    const FVector bias=(Normal*.74+Velocity.GetSafeNormal()*.34+Up*.19).GetSafeNormal();
    Burst(Point,bias,Color,Heavy?13:4,(Heavy?1.19:.58)+Strength*.44,Now);
    if(Heavy){
        ++HeavyCount;
        // Brief hot contact core: the flash stays on the struck surface.
        Ring(Point,Across,Rim?Front:BoardUp,Warm,9.6,.115,.86,Now);
        Ring(Point,Across,Rim?Front:BoardUp,Color,19.+14.*Strength,.27+Strength*.12,.63,Now);
        Kicks.Add({Now,.36+Strength*1.30,false});
    }
}
void FBogFeedback::Cue(EBogCue Kind,FVector At,FLinearColor Color,double Now,int32 Index)
{
    const TCHAR* label=nullptr;
    switch(Kind){
    case EBogCue::Start:
        GoAt=Now; Stage=0;StageAt=Now;StageColor=Mint;
        for(int sign:{-1,1})
            Burst(APachinkoMachine::Board(300.+sign*253.,96.,APachinkoMachine::CabinetFrontDepth+27.),{.18,.55*sign,-.83},Mint,14,.68,Now);
        Kicks.Add({Now,1.1,false});break;
    case EBogCue::Spring:label=TEXT("SPRING KICK");break;
    case EBogCue::Wind:label=TEXT("CROSSWIND");break;
    case EBogCue::Jet:label=TEXT("JET BURST");break;
    case EBogCue::Glue:label=TEXT("GLUE TRAP");break;
    case EBogCue::Well:return; // Its animation follows the active force zone.
    case EBogCue::Pig:
        Ring(At,Across,BoardUp,Color,19.,.31,.62,Now);
        Burst(At,BoardUp*.50,Color,9,.60,Now);
        return;
    case EBogCue::Bomb:
    {
        const double Radius=FVector::Distance(APachinkoMachine::RacePoint(0.,0.,0.),APachinkoMachine::RacePoint(BogBombRadius,0.,0.));
        if(Pulses.Num()>=24) Pulses.RemoveAt(0);
        Pulses.Add({At+APachinkoMachine::BoardNormal()*2.,Across,BoardUp,Color,Now,.73,Radius,1.,true});
        Burst(At,APachinkoMachine::BoardNormal(),Color,26,1.24,Now);
        Kicks.Add({Now,1.35,true});
        return;
    }
    case EBogCue::SmashLock:return; // The reticle follows the target during the dash.
    case EBogCue::SmashHit:
        Ring(At,Across,BoardUp,Warm,26.,.23,.92,Now);
        Ring(At,Across,BoardUp,Color,45.,.40,.81,Now);
        Burst(At,BoardUp*.4,Color,20,1.18,Now);
        Kicks.Add({Now,1.22,true});
        return;
    case EBogCue::Flip:
        Ring(At,Across,BoardUp,Color,17.,.27,.72,Now);
        if(Index!=0) Burst(At,Across*Index,Color,12,.76,Now);
        return;
    case EBogCue::Return:label=TEXT("RETURN TRAP");break;
    case EBogCue::Sector:
        StageAt=Now;Stage=Index;StageColor=Color;
        for(int sign:{-1,1})
            Burst(APachinkoMachine::Board(300.+sign*330.,APachinkoMachine::Boundary(Index),APachinkoMachine::CabinetFrontDepth+25.),
                {.22,.83*sign,.18},Color,8,.55,Now);
        return;
    case EBogCue::Lead:label=TEXT("TAKES THE LEAD");break;
    case EBogCue::Finish:
        Ring(At,Across,Front,Color,25.,.64,.82,Now);
        Burst(At,Up,Color,13,.83,Now);return;
    case EBogCue::Crown:
        CrownAt=Now;CrownColor=Color;
        Ring(At,Across,Front,Warm,48.,1.0,1.,Now);
        Ring(At,Across,BoardUp,Gold,66.,1.05,.85,Now);
        Burst(At,Up,Warm,30,1.12,Now);
        for(int sign:{-1,1}){
            Burst(FVector(135.,178.*sign,107.)+ApronOffset,{.08,-.52*sign,.93},Gold,29,1.52,Now,true);
            Ring(FVector(132.,180.*sign,112.)+ApronOffset,Across,BoardUp,Gold,32.,.65,.62,Now);
        }
        Kicks.Add({Now,3.2,true});return;
    }
    if(!label)return;
    Color=(Kind==EBogCue::Return||Kind==EBogCue::Glue)?Violet:Color;
    const bool Key=Kind==EBogCue::Jet||Kind==EBogCue::Return||Kind==EBogCue::Spring;
    Ring(At,Across,BoardUp,Color,Key?37.:22.,Key?.55:.34,Key?.87:.52,Now);
    Burst(At,Kind==EBogCue::Jet?-BoardUp:BoardUp,Color,Key?16:7,Key?1.08:.68,Now);
    if(Key)Kicks.Add({Now,Kind==EBogCue::Return?2.0:1.15,false});
    if(Labels.Num()>=7)Labels.RemoveAt(0);
    Labels.Add({At,label,Color,Now,Key?.88:.70});
}

void FBogFeedback::Sample(int32 Index,FVector Pos,EBogTrailStyle Style,double Radius,double Speed,bool Jet,bool Active,double Now,double Dt)
{
    auto& T=Tails[Index];
    if(T.Style!=Style)
    {
        T.Style=Style;
        T.Particles.Reset();
        T.EmissionCarry=0.;
    }
    if(!Active)
    {
        T.Points.Reset();
        T.Speed=T.Jet=T.EmissionCarry=0.;
        return;
    }

    const FVector Previous=T.LastPosition;
    const double Travel=T.Points.IsEmpty()?0.:FVector::Distance(Pos,Previous);
    T.LastPosition=Pos;
    if(Travel>TrailBreakDistance)
    {
        T.Points.Reset();
        T.Speed=Speed;
        T.EmissionCarry=0.;
    }
    // The spring chamber also moves marbles while they are kinematic.
    else if(Dt>UE_SMALL_NUMBER)
    {
        Speed=FMath::Max(Speed,FMath::Min(Travel/Dt,950.));
    }
    T.Speed=FMath::Lerp(T.Speed,Speed,1.-FMath::Exp(-Dt*15.));
    T.Jet=FMath::Lerp(T.Jet,Jet?1.:0.,1.-FMath::Exp(-Dt*(Jet?34.:17.)));
    if(Travel>UE_SMALL_NUMBER && Travel<=TrailBreakDistance && Dt>UE_SMALL_NUMBER)
        EmitTrailParticles(T,Index,Previous,Pos,Radius,Travel,Now,Dt);

    // Keep one point before the fade window so the end can taper between samples.
    while(T.Points.Num()>1 && Now-T.Points[1].Time>=TrailMaxAge) T.Points.RemoveAt(0);
    if(T.Points.IsEmpty())
    {
        T.Points.Add({Pos,Now});
        return;
    }
    const FSample& Head=T.Points.Last();
    if(FVector::DistSquared(Head.Position,Pos)<FMath::Square(.45)) return;

    if(Now-Head.Time>=TrailMaxAge) T.Points.Reset();
    // Keep the head attached at high frame rates without crowding out older points.
    const int32 Count=T.Points.Num();
    if(Count>=2 && Now-T.Points[Count-2].Time<TrailSampleInterval) T.Points.Last()={Pos,Now};
    else T.Points.Add({Pos,Now});
}

void FBogFeedback::EmitTrailParticles(FRibbon& Trail,int32 Ball,FVector From,FVector To,double Radius,
    double Travel,double Now,double Dt)
{
    const EBogTrailStyle Style=Trail.Style;
    if(Style==EBogTrailStyle::Raster || Style==EBogTrailStyle::Feather) return;

    const double Speed=Eased((Trail.Speed-64.)/300.);
    const double Motion=Eased((Travel/Dt-45.)/112.);
    const bool bDisc=Style==EBogTrailStyle::Ripple || Style==EBogTrailStyle::Afterimage;
    double Rate=bDisc?FMath::Lerp(12.,21.,Speed):28.+56.*Speed+32.*Trail.Jet;
    if(Style==EBogTrailStyle::Afterimage) Rate=FMath::Min(Rate,Travel/(Dt*FMath::Max(1.,Radius*1.52)));
    const int32 Limit=bDisc?10:Style==EBogTrailStyle::Nebula?18:MaxTrailParticles;
    const double Added=FMath::Min(Rate*Motion*Dt,6.);
    if(Added<=UE_SMALL_NUMBER) return;

    const double Credit=Trail.EmissionCarry;
    const int32 Count=FMath::FloorToInt(Credit+Added);
    Trail.EmissionCarry=Credit+Added-Count;
    if(Count==0 || Trail.Particles.Num()>=Limit) return;

    const FVector Direction=(To-From)/Travel;
    FVector Side, InDepth;
    Direction.FindBestAxisVectors(Side,InDepth);
    for(int32 I=0;I<Count && Trail.Particles.Num()<Limit;++I)
    {
        const double Along=(I+1.-Credit)/Added;
        const double Born=Now-Dt*(1.-Along);
        const double Choice=TrailRandom.FRand();
        const bool bExhaust=Style<EBogTrailStyle::Starlight && TrailRandom.FRand()<Trail.Jet*.78;
        ETrailParticle Kind=ETrailParticle::Spark;
        double Gravity=-102.;
        if(bExhaust)
        {
            Kind=Choice<.24?ETrailParticle::Mote:ETrailParticle::Spark;
            Gravity=-42.;
        }
        else switch(Style)
        {
        case EBogTrailStyle::Comet: Kind=Choice<.28?ETrailParticle::Mote:ETrailParticle::Spark; break;
        case EBogTrailStyle::Helix: Kind=Choice<.78?ETrailParticle::Mote:ETrailParticle::Spark; Gravity=19.; break;
        case EBogTrailStyle::Lightning:
            Kind=Choice<.43?ETrailParticle::Arc:Choice<.70?ETrailParticle::Spark:ETrailParticle::Mote;
            Gravity=-29.;
            break;
        case EBogTrailStyle::Starlight: Kind=ETrailParticle::Star; Gravity=4.; break;
        case EBogTrailStyle::Crystal: Kind=ETrailParticle::Shard; Gravity=-64.; break;
        case EBogTrailStyle::Ripple: Kind=ETrailParticle::Ring; Gravity=0.; break;
        case EBogTrailStyle::Afterimage: Kind=ETrailParticle::Ghost; Gravity=0.; break;
        case EBogTrailStyle::Nebula: Kind=ETrailParticle::Cloud; Gravity=24.; break;
        default: break;
        }

        double Angle=TrailRandom.FRandRange(0.f,float(UE_TWO_PI));
        if(Style==EBogTrailStyle::Helix && !bExhaust)
            Angle=Born*19.+Ball+(Choice<.5?0.:UE_PI)+TrailRandom.FRandRange(-.65f,.65f);
        FVector Radial=Side*FMath::Cos(Angle)+InDepth*FMath::Sin(Angle);
        Radial.X*=.50;
        const bool bMote=Kind==ETrailParticle::Mote, bArc=Kind==ETrailParticle::Arc;
        const double Spread=TrailRandom.FRandRange(bMote?21.f:40.f,bExhaust?109.f:bMote?66.f:91.f);
        const double Drift=TrailRandom.FRandRange(bExhaust?39.f:12.f,bExhaust?112.f:57.f);
        FVector Position=FMath::Lerp(From,To,Along)-Direction*2.3+Radial*TrailRandom.FRandRange(1.6f,4.0f);
        FVector Velocity=Radial*Spread*(.72+.28*Speed)-Direction*Drift;
        double Life=bArc?TrailRandom.FRandRange(.12f,.24f):
            bMote?TrailRandom.FRandRange(.30f,.50f):TrailRandom.FRandRange(.17f,.34f);
        double Size=bArc?TrailRandom.FRandRange(1.05f,2.15f):
            bMote?TrailRandom.FRandRange(.63f,1.52f):TrailRandom.FRandRange(.56f,1.42f);
        float Intensity=TrailRandom.FRandRange(.44f,.95f)*float(FMath::Lerp(.57,1.,FMath::Max(Speed,Trail.Jet)));
        const float Highlight=TrailRandom.FRandRange(.08f,bExhaust?.54f:bMote?.30f:.46f);
        switch(Kind)
        {
        case ETrailParticle::Star:
            Velocity*=.52;
            Life=TrailRandom.FRandRange(.28f,.48f);
            Size=TrailRandom.FRandRange(1.7f,3.9f);
            break;
        case ETrailParticle::Shard:
            Velocity*=1.12;
            Life=TrailRandom.FRandRange(.22f,.39f);
            Size=TrailRandom.FRandRange(1.25f,3.1f);
            break;
        case ETrailParticle::Ring:
        case ETrailParticle::Ghost:
            Position=FMath::Lerp(From,To,Along)-Direction*(Radius*.44);
            Velocity=FVector::ZeroVector;
            Life=Kind==ETrailParticle::Ring?.45:.39;
            Size=Kind==ETrailParticle::Ring?FMath::Clamp(Radius*.45,3.,7.):Radius*.87;
            Intensity*=Kind==ETrailParticle::Ghost?.72f:1.f;
            break;
        case ETrailParticle::Cloud:
            Velocity*=.32;
            Life=TrailRandom.FRandRange(.35f,.53f);
            Size=TrailRandom.FRandRange(3.6f,6.8f);
            Intensity*=.32f;
            break;
        default: break;
        }
        Trail.Particles.Add({Position,Velocity,Born,Life,Size,Gravity,Angle,Intensity,Highlight,Kind});
    }
}

void FBogFeedback::Trim(double Now)
{
    for(auto& T:Tails)
        T.Particles.RemoveAllSwap([Now](const FTrailParticle& Particle){return Now-Particle.Born>=Particle.Life;});
    Sparks.RemoveAllSwap([&](const FSpark& S){return Now-S.Born>=S.Life;});
    Pulses.RemoveAllSwap([&](const FPulse& P){return Now-P.Born>=P.Life;});
    Labels.RemoveAll([&](const FLabel& P){return Now-P.Start>=P.Life;});
    Kicks.RemoveAllSwap([&](const FKick& P){return Now-P.Start>=.65;});
}
FVector FBogFeedback::CameraImpulse(double Now) const
{
    FVector A=FVector::ZeroVector;
    for(const auto& K:Kicks){
        const double t=FMath::Max(0.,Now-K.Start),f=K.Heavy?35.:53.;
        const double E=FMath::Exp(-t*(K.Heavy?7.0:16.))*K.Power;
        A+=FVector(FMath::Sin(f*t),FMath::Sin(f*.79*t)*.64,FMath::Sin(f*.57*t)*.105)*E;
    }
    A.X=FMath::Clamp(A.X,-3.8,3.8);A.Y=FMath::Clamp(A.Y,-2.8,2.8);A.Z=FMath::Clamp(A.Z,-.28,.28);
    return A;
}
void FBogFeedback::Mount(UProceduralMeshComponent& Mesh)
{
    Vertices.Init(FVector::ZeroVector,4*EffectQuadCapacity);
    VertexColors.Init(FLinearColor::Transparent,4*EffectQuadCapacity);
    CreateMeshSection(Mesh);
}
void FBogFeedback::CreateMeshSection(UProceduralMeshComponent& Mesh)
{
    TArray<int32> Indices;
    Indices.Reserve(Vertices.Num()*3/2);
    for(int32 I=0;I<Vertices.Num();I+=4) Indices.Append({I,I+1,I+2,I,I+2,I+3});
    Mesh.CreateMeshSection_LinearColor(0,Vertices,Indices,{}, {},VertexColors,{}, false,false);
}
void FBogFeedback::Quad(FVector A,FVector B,FVector C,FVector D,FLinearColor Top,FLinearColor Bottom)
{
    Quad(A,B,C,D,Top,Top,Bottom,Bottom);
}
void FBogFeedback::Quad(FVector A,FVector B,FVector C,FVector D,FLinearColor CA,FLinearColor CB,FLinearColor CC,FLinearColor CD)
{
    if(QuadCount>=QuadLimit)return;
    const int k=4*QuadCount++;
    if(k>=Vertices.Num())
    {
        const int32 NumVertices=FMath::Min(Vertices.Num()+4*EffectQuadCapacity,4*QuadCapacity);
        Vertices.SetNumZeroed(NumVertices);
        VertexColors.SetNumZeroed(NumVertices);
    }
    Vertices[k]=A;Vertices[k+1]=B;Vertices[k+2]=C;Vertices[k+3]=D;
    VertexColors[k]=CA;VertexColors[k+1]=CB;VertexColors[k+2]=CC;VertexColors[k+3]=CD;
}
void FBogFeedback::Ribbon(FVector Head,FVector Tail,double HW,double TW,FVector Eye,FLinearColor HC,FLinearColor TC)
{
    const auto Side=FVector::CrossProduct(Head-Tail,Eye-(Head+Tail)*.5).GetSafeNormal();
    if(!Side.IsNearlyZero())Quad(Head-Side*HW,Head+Side*HW,Tail+Side*TW,Tail-Side*TW,HC,TC);
}

void FBogFeedback::DrawTrail(const FRibbon& Trail,int32 Ball,FVector Eye,FLinearColor Color,double Now)
{
    const double Boost=Trail.Jet;
    const double Speed=Eased((Trail.Speed-64.)/300.);
    const double Energy=FMath::Max(Speed,Boost);
    if(Trail.Points.Num()<2 || Energy<.04 || QuadCount>=QuadLimit) return;

    const EBogTrailStyle Style=Trail.Style;
    if(Style==EBogTrailStyle::Starlight || Style==EBogTrailStyle::Crystal ||
        Style==EBogTrailStyle::Ripple || Style==EBogTrailStyle::Afterimage || Style==EBogTrailStyle::Nebula) return;

    const double Reach=FMath::Lerp(52.+64.*Speed,154.,Boost);
    const double Lifetime=FMath::Lerp(.22+.07*Speed,TrailMaxAge,Boost);
    const double HalfWidth=FMath::Lerp(2.2+1.65*Speed,5.3,Boost);
    const double Spacing=Reach/TrailSegments;

    struct FNode
    {
        FVector Position, Side, Tangent;
        double Distance, Width, Alpha;
    };
    TArray<FNode, TInlineAllocator<TrailSegments+1>> Nodes;
    const auto AddNode=[&](FVector Position,double Time,double Distance)
    {
        const double Fade=Eased(1.-FMath::Max(Distance/Reach,(Now-Time)/Lifetime));
        const double HeadFade=FMath::Lerp(.32,1.,Eased(Distance/8.));
        Nodes.Add({Position,FVector::ZeroVector,FVector::ZeroVector,Distance,
            HalfWidth*FMath::Lerp(.57,1.,Eased(Distance/12.))*FMath::Sqrt(Fade),Energy*Fade*HeadFade});
    };

    // Space the details by world distance so their shapes survive frame-rate changes.
    const auto& Points=Trail.Points;
    AddNode(Points.Last().Position,Points.Last().Time,0.);
    double Distance=0.;
    for(int32 I=Points.Num()-1;I>0 && Nodes.Num()<=TrailSegments;--I)
    {
        const FSample& A=Points[I];
        const FSample& B=Points[I-1];
        const double Span=FVector::Distance(A.Position,B.Position);
        if(Span<=UE_SMALL_NUMBER) continue;
        const double End=Distance+Span;
        while(Nodes.Num()<=TrailSegments && Nodes.Num()*Spacing<=End)
        {
            const double Along=Nodes.Num()*Spacing;
            const double T=(Along-Distance)/Span;
            AddNode(FMath::Lerp(A.Position,B.Position,T),FMath::Lerp(A.Time,B.Time,T),Along);
        }
        Distance=End;
        if(I==1 && Nodes.Num()<=TrailSegments && Distance-Nodes.Last().Distance>.45)
            AddNode(B.Position,B.Time,Distance);
    }
    if(Nodes.Num()<2) return;

    for(int32 I=0;I<Nodes.Num();++I)
    {
        FNode& N=Nodes[I];
        const FVector Before=Nodes[FMath::Max(0,I-1)].Position;
        const FVector After=Nodes[FMath::Min(Nodes.Num()-1,I+1)].Position;
        N.Tangent=(Before-After).GetSafeNormal();
        N.Side=FVector::CrossProduct(N.Tangent,Eye-N.Position).GetSafeNormal();
        if(N.Side.IsNearlyZero()) N.Side=I>0?Nodes[I-1].Side:Across;
        if(I>0 && FVector::DotProduct(N.Side,Nodes[I-1].Side)<0.) N.Side=-N.Side;
    }

    const FLinearColor RaceColor=TrailColor(Color);
    const FLinearColor Hot=FMath::Lerp(RaceColor,FLinearColor::White,float(.32+.18*Boost));
    const FLinearColor Clear=FLinearColor::Transparent;
    const double Detail=1.-.82*Boost;
    const int32 FirstQuad=QuadCount;

    for(int32 I=1;I<Nodes.Num() && QuadCount<QuadLimit;++I)
    {
        const FNode& A=Nodes[I-1];
        const FNode& B=Nodes[I];
        if(FMath::Max(A.Alpha,B.Alpha)<.012) break;
        const FVector AW=A.Side*A.Width;
        const FVector BW=B.Side*B.Width;
        const FLinearColor AGlow=Ink(RaceColor,A.Alpha*.54);
        const FLinearColor BGlow=Ink(RaceColor,B.Alpha*.54);
        if(Style==EBogTrailStyle::Raster)
        {
            if(I%2==0)continue;
            const double Lane=((I/2)%3-1)*.76;
            const FVector Start=A.Position+AW*Lane;
            const FVector End=B.Position+BW*Lane;
            const double Pulse=.76+.24*FMath::Cos(I*.85-Now*12.);
            const FLinearColor Bar=Ink(RaceColor,A.Alpha*Pulse*.93);
            Ribbon(Start,FMath::Lerp(Start,End,.77),A.Width*.31,A.Width*.31,Eye,Bar,Bar);
            const FVector Pixel=FMath::Lerp(A.Position,B.Position,.43)-AW*(Lane*.60+.74);
            const FLinearColor Glint=Ink(Hot,A.Alpha*Pulse*.77);
            Ribbon(Pixel,Pixel-A.Tangent*A.Width*.96,A.Width*.17,A.Width*.17,Eye,Glint,Glint);
            continue;
        }
        if(Style==EBogTrailStyle::Feather)
        {
            if(I%3!=1)continue;
            for(double Sign:{-1.,1.})
            {
                const double Flare=2.85+.48*FMath::Sin(Now*6.+I+Sign);
                const FVector Root=A.Position-A.Tangent*.8;
                const FVector Stem=B.Position+BW*(Sign*1.17);
                const FVector Tip=Stem+BW*(Sign*Flare)-B.Tangent*(B.Width*3.8);
                const FLinearColor Lit=Ink(Hot,A.Alpha*.84);
                const FLinearColor Edge=Ink(RaceColor,B.Alpha*.46);
                Quad(Root,Stem-B.Tangent*B.Width,Tip,Stem+AW*(Sign*.61),Lit,Edge,Clear,Edge);
                Ribbon(Root,Stem,.21,.12,Eye,Lit,Edge);
                Ribbon(Stem,Tip,.14,.02,Eye,Edge,Clear);
            }
            continue;
        }

        Quad(A.Position-AW,B.Position-BW,B.Position,A.Position,Clear,Clear,BGlow,AGlow);
        Quad(A.Position,B.Position,B.Position+BW,A.Position+AW,AGlow,BGlow,Clear,Clear);

        const double Core=Style==EBogTrailStyle::Comet?.23:.16;
        Quad(A.Position-AW*Core,A.Position+AW*Core,B.Position+BW*Core,B.Position-BW*Core,
            Ink(Hot,A.Alpha*(.49+.24*Boost)),Ink(Hot,B.Alpha*(.49+.24*Boost)));

        if(Style==EBogTrailStyle::Helix)
        {
            const auto Strand=[&](const FNode& N,double Sign)
            {
                const double Angle=Now*8.5-N.Distance*.20+Ball;
                const FVector InDepth=FVector::CrossProduct(N.Tangent,N.Side);
                return N.Position+(N.Side*FMath::Sin(Angle)+InDepth*FMath::Cos(Angle)*.6)*(Sign*N.Width*1.32);
            };
            for(double Sign:{1.,-1.})
            {
                const FLinearColor Rail=Sign>0.?RaceColor:Hot;
                Ribbon(Strand(A,Sign),Strand(B,Sign),A.Width*.23,B.Width*.23,Eye,
                    Ink(Rail,A.Alpha*Detail*.87),Ink(Rail,B.Alpha*Detail*.87));
            }
        }
        if(Style==EBogTrailStyle::Lightning)
        {
            constexpr double Zigzag[]={.08,1.,.20,-1.};
            const FVector From=A.Position+AW*Zigzag[(I-1)%4];
            const FVector To=B.Position+BW*Zigzag[I%4];
            Ribbon(From,To,A.Width*.19,B.Width*.19,Eye,Ink(RaceColor,A.Alpha*Detail),Ink(Hot,B.Alpha*Detail*.92));
            if(I%4==1 || I%4==3)
            {
                const FVector Tip=To+BW*(Zigzag[I%4]*.87)-B.Tangent*4.;
                Ribbon(To,Tip,.68,.06,Eye,Ink(Hot,B.Alpha*Detail*.83),Clear);
            }
        }
        if(Boost>.12 && I%3==2)
        {
            const FVector Tip=A.Position+A.Tangent*1.7;
            const FLinearColor Pulse=Ink(Hot,A.Alpha*Boost*.78);
            for(double Sign:{1.,-1.})
                Ribbon(Tip,B.Position+BW*(Sign*1.43),.77,.21,Eye,Pulse,Ink(RaceColor,B.Alpha*Boost*.42));
        }
    }
    if(QuadCount>FirstQuad) ++TailFrames;
}

void FBogFeedback::DrawTrailFlare(FVector At,FVector Head,FVector Tail,FVector Side,FLinearColor Color)
{
    const FLinearColor Clear=Ink(Color,0.);
    Quad(At,Head,At+Side,Tail,Color,Clear,Clear,Clear);
    Quad(At,Tail,At-Side,Head,Color,Clear,Clear,Clear);
}

void FBogFeedback::DrawTrailDisc(FVector At,FVector AxisX,FVector AxisY,double InnerScale,FLinearColor InnerColor,FLinearColor OuterColor,int32 Sides)
{
    FVector Prev=AxisX;
    for(int32 I=1;I<=Sides;++I)
    {
        const double Angle=UE_TWO_PI*I/Sides;
        const FVector Next=AxisX*FMath::Cos(Angle)+AxisY*FMath::Sin(Angle);
        Quad(At+Prev*InnerScale,At+Next*InnerScale,At+Next,At+Prev,InnerColor,OuterColor);
        Prev=Next;
    }
}

int32 FBogFeedback::DrawTrailParticles(const FRibbon& Trail,FVector Eye,FLinearColor RaceColor,double Now)
{
    int32 Drawn=0;
    RaceColor=TrailColor(RaceColor);
    for(const FTrailParticle& Particle:Trail.Particles)
    {
        if(QuadCount>=QuadLimit) break;
        const double Age=FMath::Max(0.,Now-Particle.Born);
        const double LifeLeft=1.-Age/Particle.Life;
        const double Drag=FMath::Exp(-3.4*Age);
        const FVector Position=Particle.Position+Particle.Velocity*((1.-Drag)/3.4)+Up*(.5*Particle.Gravity*Age*Age);
        if(FVector::DistSquared(Eye,Position)>FMath::Square(1600.)) continue;

        const bool bMote=Particle.Kind==ETrailParticle::Mote;
        const bool bArc=Particle.Kind==ETrailParticle::Arc;
        const double Flicker=.71+.29*FMath::Sin(Particle.Phase+Age*(bArc?103.:31.));
        const double Alpha=Particle.Intensity*Eased(Age/.016)*Eased(LifeLeft)*(bMote||bArc?Flicker:1.);
        if(Alpha<.025) continue;
        const double Size=Particle.Size*(.62+.38*LifeLeft);

        const FVector View=(Eye-Position).GetSafeNormal(UE_SMALL_NUMBER,Front);
        const FVector Right=FVector::CrossProduct(Up,View).GetSafeNormal(UE_SMALL_NUMBER,Across);
        const FVector ScreenUp=FVector::CrossProduct(View,Right);
        const FVector Velocity=Particle.Velocity*Drag+Up*(Particle.Gravity*Age);
        const double Angle=Particle.Phase+Age*8.;
        const FVector Axis=bMote?Right*FMath::Cos(Angle)+ScreenUp*FMath::Sin(Angle):
            FVector::VectorPlaneProject(Velocity,View).GetSafeNormal(UE_SMALL_NUMBER,Right);
        const FVector Side=FVector::CrossProduct(View,Axis);
        const FLinearColor Tint=FMath::Lerp(RaceColor,FLinearColor::White,Particle.Highlight);
        const FLinearColor Color=Ink(Tint,Alpha);
        const FLinearColor Clear=Ink(Tint,0.);
        switch(Particle.Kind)
        {
        case ETrailParticle::Star:
        {
            const double Twinkle=.68+.32*FMath::Sin(Particle.Phase+Age*24.);
            const FVector Long=(Right*FMath::Cos(Angle*.43)+ScreenUp*FMath::Sin(Angle*.43))*(Size*Twinkle);
            const FVector Short=FVector::CrossProduct(View,Long);
            DrawTrailFlare(Position,Position+Long*1.4,Position-Long*1.4,Short*.24,Color);
            DrawTrailFlare(Position,Position+Short,Position-Short,Long*.22,Color);
            break;
        }
        case ETrailParticle::Shard:
        {
            const FVector Long=(Right*FMath::Cos(Angle)+ScreenUp*FMath::Sin(Angle))*(Size*1.46);
            const FVector Short=FVector::CrossProduct(View,Long)*(.18+.48*FMath::Abs(FMath::Cos(Angle*1.5)));
            const FVector Ridge=Position+Short*.17+Long*.22;
            const FLinearColor Facet=Ink(Tint,Alpha*.33);
            Quad(Ridge,Position-Long,Position+Short,Position+Long,Color,Facet,Color,Color);
            Quad(Ridge,Position+Long,Position-Short,Position-Long,Color,Color,Facet,Facet);
            break;
        }
        case ETrailParticle::Ring:
        {
            const double Radius=Particle.Size*(.72+2.03*(1.-LifeLeft));
            DrawTrailDisc(Position,Right*Radius,ScreenUp*(Radius*.83),FMath::Max(.70,1.-.9/Radius),Color,Clear);
            break;
        }
        case ETrailParticle::Ghost:
        {
            const double Radius=Particle.Size*(.88+.12*LifeLeft);
            const FVector Center=Position+View*.35;
            DrawTrailDisc(Center,Right*Radius,ScreenUp*Radius,0.,Color,Ink(RaceColor,Alpha*.20));
            const FVector Glint=Center+ScreenUp*(Radius*.43)-Right*(Radius*.24);
            DrawTrailFlare(Glint,Glint+Right*(Radius*.28),Glint-Right*(Radius*.25),ScreenUp*(Radius*.11),Color);
            break;
        }
        case ETrailParticle::Cloud:
        {
            const double Radius=Particle.Size*(.9+1.34*(1.-LifeLeft));
            DrawTrailDisc(Position,Axis*(Radius*1.36),Side*Radius,0.,Color,Clear,8);
            break;
        }
        case ETrailParticle::Arc:
        {
            const double Bend=FMath::Sin(Particle.Phase)>0.?1.:-1.;
            const FVector Corner=Position+Side*(Size*.98*Bend);
            Ribbon(Position-Axis*(Size*2.3),Corner,.09,.39,Eye,Clear,Color);
            Ribbon(Corner,Position+Axis*(Size*2.8)-Side*(Size*.71*Bend),.39,.07,Eye,Color,Clear);
            break;
        }
        case ETrailParticle::Spark:
        case ETrailParticle::Mote:
        {
            const FVector Head=Position+Axis*(Size*(bMote?1.26:1.65));
            const FVector Tail=Position-Axis*(Size*(bMote?1.26:2.2+3.7*LifeLeft));
            const FVector Width=Side*(Size*(bMote?.92:.67));
            DrawTrailFlare(Position,Head,Tail,Width,Color);
            break;
        }
        }
        ++Drawn;
    }
    return Drawn;
}

void FBogFeedback::DrawGravityWell(const APachinkoMachine& Machine,FVector Eye,const FBogItemZone& Zone,double Remaining,
    TConstArrayView<FVector> BallPositions)
{
    const FVector Center=Machine.RacePoint(Zone.Map.X,Zone.Map.Y,Zone.Depth+1.);
    if(FVector::DistSquared(Eye,Center)>FMath::Square(800.)) return;
    const FVector Normal=Machine.BoardNormal();
    const double Radius=(Machine.RacePoint(Zone.Map.X+BogWellRadius,Zone.Map.Y,Zone.Depth+1.)-Center).Size();
    const double Age=BogWellDuration-Remaining;
    const double Burst=FMath::Exp(-Age*8.);
    const double Close=Eased(1.-Remaining/.28);
    const FLinearColor Edge(.69f,.31f,1.f), Core(.83f,.69f,1.f);
    const auto At=[&](double R,double Angle,double Rise=0.)
    {
        return Center+(Across*FMath::Cos(Angle)-BoardUp*FMath::Sin(Angle))*R+Normal*Rise;
    };
    const auto Band=[&](double R,double Width,int32 Segments,FLinearColor Outer,FLinearColor Inner)
    {
        for(int32 I=0;I<Segments;++I)
        {
            const double A=I*UE_TWO_PI/Segments, B=(I+1)*UE_TWO_PI/Segments;
            Quad(At(R,A),At(R,B),At(R-Width,B),At(R-Width,A),Outer,Inner);
        }
    };

    Band(Radius,1.8,48,Ink(Edge,.47+.33*Burst+.20*Close),Ink(Violet,.08));
    for(int32 I=0;I<2;++I)
    {
        const double Phase=FMath::Frac(Age*1.23+.5*I);
        const double R=Radius*FMath::Lerp(.95,.13,Phase);
        const double Fade=Eased(Phase*7.)*Eased((1.-Phase)*4.);
        Band(R,1.5,32,Ink(Violet,.31*Fade),FLinearColor::Transparent);
    }
    if(Close>0.)
        Band(Radius*FMath::Lerp(.10,.92,1.-Close),2.2,32,Ink(Core,.64),Ink(Violet,.10));

    constexpr int32 Motes=16;
    for(int32 I=0;I<Motes;++I)
    {
        const double Phase=FMath::Frac(Age*(1.28+.05*(I%3))+.618*I);
        const double Fade=Eased(Phase*9.)*Eased((1.-Phase)*6.);
        const auto Spiral=[&](double T)
        {
            return At(Radius*FMath::Lerp(.96,.09,T),I*2.40+T*1.55+Age*.35,1.4+2.8*T);
        };
        const FVector Head=Spiral(Phase), Mid=Spiral(FMath::Max(0.,Phase-.07)), Tail=Spiral(FMath::Max(0.,Phase-.14));
        Ribbon(Head,Mid,.66,.40,Eye,Ink(Core,.86*Fade),Ink(Edge,.54*Fade));
        Ribbon(Mid,Tail,.40,.05,Eye,Ink(Edge,.54*Fade),FLinearColor::Transparent);
    }

    constexpr int32 Arms=3, Segments=8;
    for(int32 Arm=0;Arm<Arms;++Arm)
    {
        const double Angle=Arm*UE_TWO_PI/Arms+Age*7.2;
        const auto CorePoint=[&](double T){return At(FMath::Lerp(2.,13.,T),Angle-T*2.15,3.6+2.*(1.-T));};
        for(int32 I=0;I<Segments;++I)
        {
            const double A=double(I)/Segments, B=double(I+1)/Segments;
            Ribbon(CorePoint(A),CorePoint(B),FMath::Lerp(1.3,.24,A),FMath::Lerp(1.3,.24,B),Eye,
                Ink(Core,(1.-A)*(.76+.24*Burst)),Ink(Edge,(1.-B)*.70));
        }
    }

    // The short streaks are emitted only for marbles that received the pull this tick.
    for(int32 I=0;I<BallPositions.Num();++I)
    {
        if(!(Zone.Affected&(1u<<I))) continue;
        const FVector Ball=BallPositions[I]+Normal*3.1;
        const FVector Delta=FVector::VectorPlaneProject(Center-Ball,Normal);
        const FVector Inward=Delta.GetSafeNormal();
        const double Reach=FMath::Min(23.,Delta.Size()*.94);
        const double Phase=FMath::Frac(Age*4.3+.22*I);
        const double Head=Reach*FMath::Lerp(.25,1.,Phase);
        const double Tail=FMath::Max(0.,Head-Reach*.55);
        Ribbon(Ball+Inward*Head,Ball+Inward*Tail,.88,.20,Eye,Ink(Core,.84),FLinearColor::Transparent);
    }
}

void FBogFeedback::DrawBombBlast(const FPulse& Pulse,FVector Eye,double Age)
{
    const auto At=[&](double Radius,double Angle)
    {
        return Pulse.At+Radius*(Pulse.AxisX*FMath::Cos(Angle)+Pulse.AxisY*FMath::Sin(Angle));
    };
    const auto Band=[&](double Radius,double Width,FLinearColor Edge,FLinearColor Inner)
    {
        constexpr int32 Segments=48;
        for(int32 I=0;I<Segments;++I)
        {
            const double A=I*UE_TWO_PI/Segments, B=(I+1)*UE_TWO_PI/Segments;
            Quad(At(Radius,A),At(Radius,B),At(Radius-Width,B),At(Radius-Width,A),Edge,Inner);
        }
    };
    const double Travel=1.-FMath::Square(1.-FMath::Clamp(Age/.27,0.,1.));
    const double RangeGlow=Eased(1.-Age/Pulse.Life);
    Band(Pulse.Radius,1.9,Ink(Gold,RangeGlow*.85),Ink(Pulse.Color,RangeGlow*.21));
    const double WaveGlow=Eased(1.-Age/.43);
    if(WaveGlow>0.)
        Band(FMath::Lerp(5.,Pulse.Radius,Travel),FMath::Lerp(4.2,1.3,Travel),
            Ink(Warm,WaveGlow*.97),Ink(Pulse.Color,WaveGlow*.42));
    const double Core=Eased(1.-Age/.16);
    if(Core>0.)
        Band(9.+18.*Age,8.,Ink(Warm,Core),Ink(Pulse.Color,Core*.72));
    for(int32 I=0;I<14 && WaveGlow>0.;++I)
    {
        const double Angle=I*UE_TWO_PI/14.+.08*FMath::Sin(I*4.);
        const double Radius=FMath::Lerp(4.,Pulse.Radius*(.60+.03*(I%6)),Travel);
        Ribbon(At(Radius,Angle),At(FMath::Max(0.,Radius-12.-I%4),Angle),1.05,.10,Eye,
            Ink(Warm,WaveGlow*.94),FLinearColor::Transparent);
    }
}

void FBogFeedback::DrawSmashTarget(FVector Attacker,FVector Target,FVector Eye,double Now)
{
    const FVector Lift=APachinkoMachine::BoardNormal()*2.8;
    Attacker+=Lift;
    Target+=Lift;
    const FVector Delta=Target-Attacker;
    const double Length=Delta.Size();
    if(Length<1.) return;
    const FVector Direction=Delta/Length, Side=FVector::CrossProduct(Lift,Direction).GetSafeNormal();
    const FLinearColor Amber(1.f,.36f,.06f);
    const auto Arc=[&](double Angle)
    {
        return Target+12.*(Across*FMath::Cos(Angle)+BoardUp*FMath::Sin(Angle));
    };
    for(int32 Mark=0;Mark<4;++Mark)
    {
        const double Angle=Mark*UE_HALF_PI+Now*2.35;
        for(int32 Segment=0;Segment<4;++Segment)
            Ribbon(Arc(Angle+.14*Segment),Arc(Angle+.14*(Segment+1)),.62,.62,Eye,Ink(Amber,.88),Ink(Warm,.67));
    }
    const double End=Length-9.;
    if(End<=8.) return;
    Ribbon(Attacker+Direction*End,Attacker+Direction*8.,.31,.21,Eye,Ink(Amber,.34),Ink(Amber,.22));
    for(int32 I=0;I<3;++I)
    {
        const double Phase=FMath::Frac(Now*4.3+I/3.);
        const FVector Tip=Attacker+Direction*FMath::Lerp(8.,End,Phase);
        const FVector Wing=Tip-Direction*4.;
        const double Brightness=Eased(Phase*8.)*Eased((1.-Phase)*6.);
        Ribbon(Tip,Wing+Side*2.0,.54,.35,Eye,Ink(Warm,Brightness),Ink(Amber,Brightness*.59));
        Ribbon(Tip,Wing-Side*2.0,.54,.35,Eye,Ink(Warm,Brightness),Ink(Amber,Brightness*.59));
    }
}

void FBogFeedback::Draw(UProceduralMeshComponent& Mesh,UPointLightComponent* Light,const APachinkoMachine& Machine,
    FVector Eye,FLinearColor (&Colors)[BogRunnerCount],double Now,double Countdown,bool Counting,TConstArrayView<FBogItemPlacement> Items,
    TConstArrayView<FBogItemZone> Zones,double RaceTime,TConstArrayView<FVector> BallPositions,TConstArrayView<int32> SmashTargets)
{
    QuadCount=0;
    QuadLimit=EffectQuadCapacity;
    const int32 MountedVertexCount=Vertices.Num();
    for(const auto& Zone:Zones)
        if(Zone.Kind==EBogItem::Well && Zone.Until>RaceTime && QuadCount<QuadLimit)
            DrawGravityWell(Machine,Eye,Zone,Zone.Until-RaceTime,BallPositions);
    for(int32 I=0;I<SmashTargets.Num();++I)
        if(BallPositions.IsValidIndex(SmashTargets[I]))
            DrawSmashTarget(BallPositions[I],BallPositions[SmashTargets[I]],Eye,Now);
    const bool won=Now-CrownAt<9.;
    const double elapsed=Now-StageAt;
    const int signal=FMath::Clamp(FMath::CeilToInt(Countdown),1,3);
    const double Go=FMath::Clamp(1.-(Now-GoAt)/.85,0.,1.);
    for(int sign:{-1,1}){
        // Thin inlaid lamps on the case, aligned to the side posts.
        for(int p=0;p<14;++p){
            const double Y=55.+p*45.;
            const double idle=.10+.04*FMath::Sin(Now*2.4-p*.57);
            const double wave=FMath::Exp(-FMath::Square((p-13.+elapsed*19.)*.56))*(elapsed<1.2?.69:0.);
            const double victory=won?.42+.28*FMath::Sin(Now*7.-p*.53):0.;
            const auto c=Ink(won?FLinearColor::LerpUsingHSV(Gold,CrownColor,.24f):StageColor,idle+wave+victory+Go*.3);
            const FVector P=Machine.Board(300.+sign*407.,Y,Machine.CabinetFrontDepth+7.);
            Quad(P-Across*4.0+Up*.9,P+Across*4.0+Up*.9,P+Across*4.0-Up*.9,P-Across*4.0-Up*.9,c,c);
        }
        for(int i=0;i<3;++i){
            const FVector A=Machine.Board(300.+sign*(385.+i*20.),-58.,57.)+ApronOffset;
            const FVector B=A+Across*(sign*5.)+Up*9.;
            const double e=Counting?(i==3-signal?.91:.13):won?.72:Go*.92+.13;
            const auto c=Ink(Counting?Warm:won?Gold:Mint,e);
            Quad(A-Across*1.1,A+Across*1.1,B+Across*1.1,B-Across*1.1,c,c);
        }
    }
    if(won){
        const auto c=Ink(Gold,.48+.22*FMath::Sin(Now*6.3));
        for(int k=0;k<17;++k){const double a=k*UE_TWO_PI/17.+Now*.44;
            FVector P=Machine.Board(300.,-175.,15.)+ApronOffset*.5+FVector(4.,62.*FMath::Cos(a),9.*FMath::Sin(a));
            Ribbon(P,P+Across*(.75+1.05*FMath::Sin(a))+Up*3.3,1.1,.2,Eye,c,Ink(c,0));}
    }
    double light=0; FVector LightPos=FVector::ZeroVector;FLinearColor LightColor=Gold;
    for(const auto& P:Pulses){
        if(P.bBlast)
        {
            const double Age=Now-P.Born;
            DrawBombBlast(P,Eye,Age);
            const double Flash=Eased(1.-Age/.25)*.76;
            if(Flash>light){light=Flash;LightPos=P.At;LightColor=Warm;}
            continue;
        }
        const FVector c=P.At;
        const double age=(Now-P.Born)/P.Life,fall=FMath::Square(1.-age),radius=FMath::Lerp(3.,P.Radius,1.-FMath::Square(1.-age)),w=.40+1.16*fall;
        const FLinearColor br=Ink(P.Color,fall*P.Strength),fade=Ink(P.Color,fall*P.Strength*.18);
        for(int k=0;k<24;++k){
            auto spoke=[&](int j){const double a=j*UE_TWO_PI/24.;return P.AxisX*FMath::Cos(a)+P.AxisY*FMath::Sin(a);};
            FVector a=spoke(k),b=spoke(k+1);
            Quad(c+a*(radius-w),c+b*(radius-w),c+b*(radius+w),c+a*(radius+w),br,fade);
        }
        if(fall*P.Strength>light){light=fall*P.Strength;LightPos=c;LightColor=P.Color;}
    }
    for(const auto& S:Sparks){
        double t=Now-S.Born,m=1.-t/S.Life;
        FVector p=S.At+S.Velocity*((1.-FMath::Exp(-2.8*t))/2.8)+S.Gravity*(t*t*.5);
        if(S.Foil){
            double a=S.Spin*t+S.Size;const FVector u=Across*FMath::Cos(a)+Up*FMath::Sin(a),v=Across*-FMath::Sin(a)+Up*FMath::Cos(a);
            const double w=S.Size*(.20+.70*FMath::Abs(FMath::Sin(a*1.8)));
            FLinearColor c=Ink(S.Color,.85*FMath::Min(1.,m*2.));
            Quad(p-u*S.Size,p+v*w,p+u*S.Size*.89,p-v*w,c,Ink(S.Color,c.A*.32));
        }else{
            FLinearColor c=Ink(S.Color,m*.92);
            const FVector trail=S.Velocity.GetSafeNormal()*FMath::Min(14.,(S.Velocity.Size()*.066)*m+1.);
            Ribbon(p,p-trail,S.Size*.68,S.Size*.08,Eye,c,Ink(S.Color,0));
        }
    }
    if(Light){
        if(won&&Now-CrownAt<1.65){LightPos=FVector(130.,0,176.)+ApronOffset;LightColor=Warm;light=FMath::Max(light,.80*(1.-(Now-CrownAt)/1.65));}
        if(light>.06){Light->SetWorldLocation(LightPos+Front*42.);Light->SetLightColor(LightColor);Light->SetIntensity(light*2450.);}
        Light->SetVisibility(light>.06);
    }
    for(const auto& Item:Items)
    {
        if(Item.Kind!=EBogItem::Wind || !Item.Actor.IsValid() || QuadCount>=QuadLimit) continue;
        const FVector Origin=Item.Actor->GetActorLocation();
        if(FVector::DistSquared(Eye,Origin)>FMath::Square(800.)) continue;
        const FBogWindField Field=Machine.BoardWind(Item.Map,Item.Angle,Item.Depth,Machine.PlacedWindFanHalfSize());
        constexpr int32 Streaks=6;
        const double Outlet=Field.OutletDistance;
        const double OutletHalfWidth=Field.HalfWidth*.52;
        for(int32 I=0;I<Streaks;++I)
        {
            const double Age=FMath::Frac(Now*(1.35+.04*I)+.371*I);
            const double Reach=FMath::Lerp(Outlet,Field.Reach,Age);
            const double Lane=2.*I/(Streaks-1)-1.;
            const auto Point=[&](double Distance)
            {
                const double Spread=FMath::Lerp(OutletHalfWidth,Field.HalfWidth*.63,(Distance-Outlet)/(Field.Reach-Outlet));
                return Origin+Field.Direction*Distance+Field.Side*(Lane*Spread)+Machine.BoardNormal()*(2.4+.9*FMath::Sin(I*2.4));
            };
            const double Fade=Eased(Age*7.)*Eased((1.-Age)*5.);
            const FVector Head=Point(Reach), Tail=Point(FMath::Max(Outlet,Reach-15.-I));
            Ribbon(Head,Tail,.31,.05,Eye,Ink(FLinearColor(.42f,.93f,1.f),Fade*.70),FLinearColor::Transparent);
        }
    }
    // Trails have their own geometry budget so a packed start does not hide later lanes.
    QuadLimit=QuadCapacity;
    int32 DrawnParticles=0;
    for(int32 I=0;I<BogRunnerCount;++I)
    {
        DrawTrail(Tails[I],I,Eye,Colors[I],Now);
        DrawnParticles+=DrawTrailParticles(Tails[I],Eye,Colors[I],Now);
    }
    PeakTrailParticles=FMath::Max(PeakTrailParticles,DrawnParticles);
    UpdateMesh(Mesh,MountedVertexCount);
}

void FBogFeedback::DrawPreview(UProceduralMeshComponent& Mesh,FVector Eye,FLinearColor Color,double Now)
{
    QuadCount=0;
    QuadLimit=EffectQuadCapacity;
    const int32 MountedVertexCount=Vertices.Num();
    DrawTrail(Tails[0],0,Eye,Color,Now);
    DrawTrailParticles(Tails[0],Eye,Color,Now);
    UpdateMesh(Mesh,MountedVertexCount);
}

void FBogFeedback::UpdateMesh(UProceduralMeshComponent& Mesh,int32 MountedVertexCount)
{
    for(int k=4*QuadCount;k<4*PriorQuads;++k){Vertices[k]=FVector::ZeroVector;VertexColors[k]=FLinearColor::Transparent;}
    PriorQuads=QuadCount;
    DrawnPeak=FMath::Max(DrawnPeak,QuadCount);
    if(Vertices.Num()!=MountedVertexCount) CreateMeshSection(Mesh);
    else Mesh.UpdateMeshSection_LinearColor(0,Vertices,{}, {},VertexColors,{},false);
}
