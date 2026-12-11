#pragma once

#include "CoreMinimal.h"
#include "BogRaceRoster.h"
#include "Engine/EngineTypes.h"

struct FBogRogueCardDef
{
    int32 Id;
    bool bDebuff;
    const TCHAR* Name;
    const TCHAR* Tag;
    const TCHAR* Trigger;
    const TCHAR* Effect;
    FLinearColor Accent;
};

const FBogRogueCardDef& BogRogueCard(int32 Id);
inline constexpr int32 BogRogueCardCount = 30;
inline constexpr ECollisionChannel BogMarbleChannel = ECC_GameTraceChannel1;

inline FBox2D BogDraftRect(int32 Id, float W, float H)
{
    const float S = FMath::Clamp(H/900.f,.68f,1.35f);
    const float Gap = 10*S, L = FMath::Max(18*S,(W-1060*S)*.5f);
    const float Width = (W-2*L-2*Gap)/3;
    const FVector2D P(L+Id*(Width+Gap),H-220*S);
    return FBox2D(P,P+FVector2D(Width,162*S));
}

struct FBogRogueTrap
{
    FVector Point;
    double Until;
};

struct FBogRogueRace
{
    int32 Card=0, Owner=INDEX_NONE, Hits=0, Target=INDEX_NONE, Partner=INDEX_NONE;
    int32 HardHits=0, SavedLayer=INDEX_NONE, ArmId=INDEX_NONE;
    uint8 UsedLayers=0;
    double At=-100, Until=0, LastContact=0, LastCount=-1, Stuck=0, NextTrap=0, GateY=0, ArmedAt=0;
    double Cooldown[BogRunnerCount]={};
    FVector From=FVector::ZeroVector, To=FVector::ZeroVector, SavedVelocity=FVector::ZeroVector;
    TArray<FBogRogueTrap> Traps;
    FString Detail;
    bool bArmed=false, bSpawned=false, bImpact=false;
};
