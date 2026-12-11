#pragma once

#include "BogInfiniteItems.h"
#include "CoreMinimal.h"
#include "BogRaceRoster.h"
#include "MarbleWorkshop.h"

class APachinkoMachine;
class UProceduralMeshComponent;
class UPointLightComponent;

enum class EBogCue : uint8 { Start, Spring, Wind, Jet, Glue, Return, Sector, Lead, Finish, Crown, Well, Pig, Bomb, SmashLock, SmashHit, Flip };

// All positions are in the simulation world unless marked as fixed cabinet coordinates.
// This keeps every trace pinned to the board when the visible window moves.
struct FBogFeedback
{
private:
    static constexpr int32 MaxTrailParticles=28;
    enum class ETrailParticle : uint8 { Spark, Mote, Arc, Star, Shard, Ring, Ghost, Cloud };
    struct FTrailParticle
    {
        FVector Position, Velocity;
        double Born, Life, Size, Gravity, Phase;
        float Intensity, Highlight;
        ETrailParticle Kind;
    };

    struct FSample { FVector Position; double Time; };
    struct FRibbon
    {
        TArray<FSample, TInlineAllocator<32>> Points;
        TArray<FTrailParticle> Particles;
        double Speed=0, Jet=0, EmissionCarry=0;
        EBogTrailStyle Style=EBogTrailStyle::Comet;
        FVector LastPosition=FVector::ZeroVector;
    };
    FRibbon Tails[BogRunnerCount];

public:
    struct FLabel { FVector At; FString Text; FLinearColor Color; double Start, Life; };
    struct FSpark { FVector At, Velocity, Gravity; FLinearColor Color; double Born, Life, Size, Spin; bool Foil; };
    struct FPulse { FVector At, AxisX, AxisY; FLinearColor Color; double Born, Life, Radius, Strength; bool bBlast=false; };
    struct FKick { double Start, Power; bool Heavy; };

    TArray<FLabel> Labels;
    TArray<FSpark> Sparks;
    TArray<FPulse> Pulses;
    TArray<FKick> Kicks;
    FRandomStream ArtRandom{43941};
    double CrownAt=-100, GoAt=-100, StageAt=-100;
    FLinearColor CrownColor=FLinearColor::White, StageColor=FLinearColor::White;
    int32 Stage=0;
    double StrikeAt[BogRunnerCount]{}, HeavyAt[BogRunnerCount]{}, LastRumble=-100, LastSpring=-100;
    double PeakShake=0;
    int32 ImpactCount=0, HeavyCount=0, TailFrames=0, DrawnPeak=0, PeakTrailParticles=0;

    void Reset(int32 Seed);
    void Impact(FVector Point, FVector Normal, FVector Velocity, FLinearColor Color, double Strength, bool Heavy, bool Rim, double Now);
    void Cue(EBogCue Kind, FVector At, FLinearColor Color, double Now, int32 Index=0);
    void Sample(int32 Index,FVector Pos,EBogTrailStyle Style,double Radius,double Speed,bool Jet,bool Active,double Now,double Dt);
    void Trim(double Now);
    FVector CameraImpulse(double Now) const;
    void Mount(UProceduralMeshComponent& Mesh);
    void DrawPreview(UProceduralMeshComponent& Mesh,FVector Eye,FLinearColor Color,double Now);
    void Draw(UProceduralMeshComponent& Mesh, UPointLightComponent* Light, const APachinkoMachine& Machine, FVector Eye, FLinearColor (&Colors)[BogRunnerCount],
        double Now, double Countdown, bool Counting,TConstArrayView<FBogItemPlacement> Items,
        TConstArrayView<FBogItemZone> Zones,double RaceTime,TConstArrayView<FVector> BallPositions,TConstArrayView<int32> SmashTargets);

private:
    static constexpr int32 EffectQuadCapacity=1024;
    static constexpr int32 TrailSegments=16;
    static constexpr int32 QuadCapacity=EffectQuadCapacity+BogRunnerCount*(TrailSegments*6+MaxTrailParticles*2);
    FRandomStream TrailRandom{43942};
    TArray<FVector> Vertices;
    TArray<FLinearColor> VertexColors;
    int32 QuadCount=0, PriorQuads=0, QuadLimit=EffectQuadCapacity;
    void CreateMeshSection(UProceduralMeshComponent& Mesh);
    void UpdateMesh(UProceduralMeshComponent& Mesh,int32 MountedVertexCount);
    void EmitTrailParticles(FRibbon& Trail,int32 Ball,FVector From,FVector To,double Radius,double Travel,double Now,double Dt);
    int32 DrawTrailParticles(const FRibbon& Trail,FVector Eye,FLinearColor Color,double Now);
    void DrawTrailFlare(FVector At,FVector Head,FVector Tail,FVector Side,FLinearColor Color);
    void DrawTrailDisc(FVector At,FVector AxisX,FVector AxisY,double InnerScale,FLinearColor InnerColor,FLinearColor OuterColor,int32 Sides=12);
    void DrawTrail(const FRibbon& Trail,int32 Ball,FVector Eye,FLinearColor Color,double Now);
    void Ribbon(FVector Head,FVector Tail,double HeadW,double TailW,FVector Eye,FLinearColor HeadCol,FLinearColor TailCol);
    void DrawGravityWell(const APachinkoMachine& Machine,FVector Eye,const FBogItemZone& Zone,double Remaining,
        TConstArrayView<FVector> BallPositions);
    void DrawBombBlast(const FPulse& Pulse,FVector Eye,double Age);
    void DrawSmashTarget(FVector Attacker,FVector Target,FVector Eye,double Now);
    void Quad(FVector A,FVector B,FVector C,FVector D,FLinearColor Top,FLinearColor Bottom);
    void Quad(FVector A,FVector B,FVector C,FVector D,FLinearColor CA,FLinearColor CB,FLinearColor CC,FLinearColor CD);
    void Burst(FVector At, FVector Axis, FLinearColor Color, int32 Num, double Power, double Now, bool Foil=false);
    void Ring(FVector At,FVector Right,FVector Up,FLinearColor Color,double Radius,double Life,double Strength,double Now);
};
