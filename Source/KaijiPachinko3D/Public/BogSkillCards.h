#pragma once
#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"

enum class EBogSkillKind : uint8 { Advance, Counter, Scene };
enum class EBogSkillPhase : uint8 { Locked, Ready, Aiming, Active, Used };

struct FBogSkillDef
{
    int32 Id;
    EBogSkillKind Kind;
    bool bNeedsTarget;
    bool bNeedsLocation;
    const TCHAR* Name;
    const TCHAR* Condition;
    const TCHAR* Action;
    FLinearColor Accent;
};

constexpr int32 BogSkillCardCount = 30;
const FBogSkillDef& BogSkillCard(int32 Id);
const TCHAR* BogSkillKindName(EBogSkillKind Kind);
