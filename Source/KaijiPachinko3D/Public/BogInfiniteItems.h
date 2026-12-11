#pragma once

#include "CoreMinimal.h"
#include "BogRaceRoster.h"

enum class EBogItem : uint8
{
    Spring, Disc, Triangle, Box, Bar, Wind,
    Cage, Bomb, Glue, Well, Pig, Banana, Puff,
    Jet, Bubble, Battery, Power, Smash, Crash, Candy, Flip, Count
};
enum class EBogItemGroup : uint8 { Fixed, Bad, Good, Candy };
enum class EBogCandy : uint8
{
    Weight, Bounce, Slick, Accel, Turn, Top, Control, Impact, Spring, Adapt, Anchor, Count
};
enum class EBogItemSkill : uint8 { Boost, Jump, Stabilize, Count };

struct FBogItemDef
{
    EBogItemGroup Group;
    const TCHAR* Name;
    const TCHAR* Detail;
    const TCHAR* Model;
    int32 Cost;
    double Radius;
    int32 AngleStep=0;
    bool bSolid=false;

    bool IsSolid() const { return bSolid; }
};

const FBogItemDef& BogItem(EBogItem Kind);
const TCHAR* BogCandyName(EBogCandy Attr);
const TCHAR* BogItemSkillName(EBogItemSkill Skill);

inline FVector2D BogItemAngleAxis(double Degrees)
{
    const double Radians=FMath::DegreesToRadians(Degrees);
    return {FMath::Cos(Radians),FMath::Sin(Radians)};
}

constexpr double BogWindReach=135.;
constexpr double BogWindHalfWidth=46.;
constexpr double BogWindModelScale=3.;
constexpr double BogWellRadius=150.;
constexpr double BogWellDuration=3.;
constexpr double BogBombRadius=130.;

struct FBogItemPlacement
{
    EBogItem Kind=EBogItem::Spring;
    FVector2D Map=FVector2D::ZeroVector;
    double Depth=0.;
    int32 Angle=0;
    EBogCandy Attr=EBogCandy::Weight;
    int32 Sign=1;
    bool bUsed=false;
    TWeakObjectPtr<AActor> Actor;
};

struct FBogItemZone
{
    EBogItem Kind;
    FVector2D Map;
    double Until;
    double Depth;
    int32 Excluded=INDEX_NONE;
    uint16 Affected=0;
};

struct FBogItemBall
{
    int32 Attr[int32(EBogCandy::Count)]={};
    double Cage=0., Ghost=0., Glue=0., Pig=0., Confuse=0., Immune=0.;
    double Banana=-1., BananaSpeed=0., Puff=0.;
    double JetAt=0., JetUntil=0., Bubble=0., Power=0.;
    double SmashAt=0., SmashUntil=0., SmashSlow=0.;
    double CrashUntil=0., CrashJump=-1., CrashSlow=0.;
    double SkillReady[2]={};
    double SpringAt=-1.;
    FVector CagePoint=FVector::ZeroVector, JumpFrom=FVector::ZeroVector, JumpTo=FVector::ZeroVector;
    int32 PuffLayers=0, SmashTarget=INDEX_NONE;
    bool bReflectUsed=false, bNextCooldown=false, bBatteryBoost=false, bPinned=false, bGhosting=false;
    bool bJumpContact=false;
    double LastSize=0.;
    TWeakObjectPtr<AActor> CageVisual;
};

struct FBogItemStar
{
    FVector2D Map;
    double Depth;
    bool bTaken=false;
};

struct FBogInfiniteItems
{
    bool bEnabled=false;
    int32 Round=1, Points=50, RawCost=0, CandyCount=0, StarCount=3, StarsWon=0;
    int32 Owner=INDEX_NONE, Group=0, Angle=0, Sign=1, Perk=0;
    double PrepUntil=0., PreviewDepth=0.;
    bool bSettled=false, bPreview=false, bPreviewValid=false;
    FVector2D Preview=FVector2D::ZeroVector;
    EBogItem Tool=EBogItem::Spring;
    EBogCandy Attr=EBogCandy::Weight;
    EBogItemSkill Equipped[2]={EBogItemSkill::Boost,EBogItemSkill::Jump};
    TArray<FBogItemPlacement> Placements;
    TArray<FBogItemZone> Zones;
    TArray<FBogItemStar> Stars;
    TArray<FBogItemBall> Balls;
    TArray<FVector2D> Routes[BogRunnerCount];
    double LastPairContact[BogRunnerCount][BogRunnerCount]={};

    int32 Allowance() const { return 20+5*(Round-1); }
    int32 FreeLeft() const { return FMath::Max(0,Allowance()-RawCost); }
    int32 Bill(int32 Cost,int32 Candies) const { return FMath::Max(0,Cost-Allowance())+Candies; }
    int32 Paid() const { return Bill(RawCost,CandyCount); }
    int32 Cost(EBogItem Kind) const
    {
        const auto& Def=BogItem(Kind);
        return Def.Group==EBogItemGroup::Candy?Def.Cost:FMath::Max(0,Def.Cost-FreeLeft());
    }
};
