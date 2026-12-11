#pragma once
#include "CoreMinimal.h"

enum class EPachinkoCameraMode : uint8
{
    FrontArcade = 0,   // 正面全景立式街机视角
    Orbit3D = 1,       // 360度自由环绕3D视角
    CruxMacro = 2,     // 底部三层旋转圆盘特写视角
    FollowLeader = 3   // 追球特写视角
};

enum class EBallStage : uint8
{
    LaunchTube = 0,    // 右侧发射上升管
    NailForest = 1,    // 立式钉子森林
    DemonChute = 2,    // 穿过Tripo恶魔拱门下降通道
    CruxTier1 = 3,     // 第1层旋转圆盘 (赤铜审判盘)
    CruxTier2 = 4,     // 第2层旋转圆盘 (黑金炼狱盘)
    CruxTier3 = 5,     // 第3层旋转圆盘 (帝王终局盘)
    JackpotCup = 6,    // 终极黄金王冠大奖池 (获胜)
    DrainRecycle = 7   // 废孔排出并准备重发
};

struct FPachinkoRacer
{
    int32 Id = 0;
    FString Name;
    FString Title;
    FLinearColor PrimaryColor = FLinearColor::White;
    FLinearColor AccentColor = FLinearColor::Yellow;
    float Odds = 3.5f;

    // 实时统计
    int32 LaunchWaves = 0;
    int32 BogGateEntries = 0;
    int32 Tier2Entries = 0;
    int32 Tier3Entries = 0;
    int32BestStageReached = 0;
    int32 Wins = 0;
    int32 FinishOrder = 0; // 0 = 未完赛, 1 = 冠军, 2 = 亚军...
    double FinishTime = 0.0;
};

struct FPachinkoBall
{
    int32 BallId = 0;
    int32 RacerId = 0;       // 0..7 对应8位选手, -1 表示银色爆射支援钢珠(可协助堵住废孔)
    bool bSupportBall = false;
    EBallStage Stage = EBallStage::LaunchTube;

    FVector Pos = FVector::ZeroVector;
    FVector Vel = FVector::ZeroVector;
    FRotator Spin = FRotator::ZeroRotator;
    float Radius = 5.4f;
    float StageTimer = 0.0f;
    int32 CloggedTier = -1;
    int32 CloggedHoleIdx = -1;
    TArray<FVector> Trail;
};

struct FPachinkoNail
{
    FVector2D BoardYZ = FVector2D::ZeroVector; // Y: 左右 [-155..155], Z: 高度 [75..335]
    float Radius = 2.2f;
    float Length = 22.0f;
    bool bGoldGateNail = false; // 守门钉 (Ichijo's Gatekeeper Nails)
};

struct FPachinkoWindmill
{
    FVector2D CenterYZ = FVector2D::ZeroVector;
    float ArmRadius = 26.0f;
    float AngleDeg = 0.0f;
    float AngularSpeedDeg = 140.0f;
    int32 Blades = 6;
};

struct FCruxHole
{
    float LocalAngleDeg = 0.0f;  // 在圆盘局部坐标上的角度
    float OrbitRadius = 31.0f;   // 距圆盘中心的半径
    float HoleRadius = 7.4f;
    bool bTrueHole = false;      // true = 通往下一层/大奖的真孔, false = 排球废孔
    float GuardLipHeight = 0.0f; // 真孔周边的坡度护唇阻力
    int32 ClogCount = 0;         // 当前堵在此废孔里的球数
    int32 MaxClogCapacity = 2;   // 达到容量后废孔被填满，后续球直接从上面滚过!
};

struct FCruxTierPlate
{
    int32 TierIndex = 0;         // 0, 1, 2
    FString PlateName;
    FVector Center = FVector::ZeroVector; // 3D 世界坐标中心
    float OuterRadius = 56.0f;
    float RimHeight = 12.0f;
    float CurrentAngleDeg = 0.0f;
    float RotationSpeedDeg = 52.0f;
    float TiltPitchDeg = 8.5f;   // 向真孔/前方的倾斜度
    FLinearColor PlateColor = FLinearColor(0.22f, 0.14f, 0.09f, 1.0f);
    FLinearColor RimColor = FLinearColor(0.85f, 0.65f, 0.24f, 1.0f);
    TArray<FCruxHole> Holes;

    FVector GetHoleWorldPos(int32 HoleIndex) const
    {
        if (!Holes.IsValidIndex(HoleIndex)) return Center;
        const FCruxHole& H = Holes[HoleIndex];
        const float Rad = FMath::DegreesToRadians(CurrentAngleDeg + H.LocalAngleDeg);
        return Center + FVector(FMath::Cos(Rad) * H.OrbitRadius, FMath::Sin(Rad) * H.OrbitRadius, 0.0f);
    }
};

struct FPachinkoEventItem
{
    double TimeSeconds = 0.0;
    FString Text;
    FLinearColor Color = FLinearColor::White;
};

class FPachinkoSim
{
public:
    FPachinkoSim();

    void ResetMatch(int32 InPresetIndex = 0, uint32 InSeed = 6219);
    void TickSimulation(float DeltaSeconds);
    void TriggerFeverSupportBurst(int32 Count = 6);
    void LaunchRacerWave();

    // 玩家交互配置
    int32 SelectedBetRacerId = 0;
    int32 PlayerCredits = 1000;
    int32 CurrentBetAmount = 100;
    bool bBetSettled = false;
    int32 LastPayoutDelta = 0;

    int32 PresetIndex = 0;           // 0: 标准沼泽, 1: 一条死守钉阵, 2: 开司倾斜爆破
    bool bEnableHoleClogging = true; // 废孔堵球溢流机制
    float MachineTiltDeg = 0.8f;     // 机身倾角微调 (-3.0 ~ +3.5 度)
    float CruxSpeedMultiplier = 1.0f;
    float SimSpeedMultiplier = 1.0f;
    bool bPaused = false;

    // 比赛状态
    double ElapsedTime = 0.0;
    bool bMatchFinished = false;
    int32 ChampionRacerId = INDEX_NONE;
    TArray<int32> PodiumRacerIds;

    // 实体结构数据
    TArray<FPachinkoRacer> Racers;
    TArray<FPachinkoBall> Balls;
    TArray<FPachinkoNail> Nails;
    TArray<FPachinkoWindmill> Windmills;
    TArray<FCruxTierPlate> CruxTiers;
    TArray<FPachinkoEventItem> EventFeed;

    // 役物双翼状态
    float GateWingAngleDeg = 0.0f;
    bool bGateWingsOpen = true;

    // 辅助计算：钉板平面上的坐标转换到3D世界坐标 (背板带8度后倾)
    static FVector BoardYZToWorld(FVector2D YZ, float DepthOffsetFromBoard = 0.0f);
    int32 GetLeadingBallIndex() const;
    FString GetPresetName(int32 Idx) const;

private:
    FRandomStream Rng;
    int32 NextBallUid = 1;
    double NextAutoWaveTime = 0.0;

    void BuildNailsAndCrux();
    void SpawnSingleBall(int32 RacerId, bool bSupport);
    void StepBallInLaunchTube(FPachinkoBall& B, float Dt);
    void StepBallInNailForest(FPachinkoBall& B, float Dt);
    void StepBallInDemonChute(FPachinkoBall& B, float Dt);
    void StepBallInCruxTier(FPachinkoBall& B, int32 TierIdx, float Dt);
    void StepBallInJackpotCup(FPachinkoBall& B, float Dt);
    void StepBallInDrainRecycle(FPachinkoBall& B, float Dt);
    void PushEvent(const FString& Msg, FLinearColor Color);
};
