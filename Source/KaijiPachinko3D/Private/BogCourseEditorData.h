#pragma once

#include "CoreMinimal.h"
#include "BogInfiniteItems.h"
#include "GameFramework/SaveGame.h"
#include "BogCourseEditorData.generated.h"

UENUM()
enum class EBogCoursePart : uint8
{
    Start, Finish, Belt, Disk, Jump, Rail,
    Peg, Arm, Slider, Flipper, Ice, Gravel, Gate, Tube, Fork, Crown, PortalIn, PortalOut, SpringChute,
    ItemSpring, ItemDisc, ItemTriangle, ItemBox, ItemBar, ItemWind, ItemCage, ItemBomb, ItemGlue, ItemWell, ItemPig, ItemBanana, ItemPuff, ItemJet, ItemBubble, ItemBattery, ItemPower, ItemSmash, ItemCrash, ItemCandy, ItemFlip,
    Count
};

enum class EBogCourseCategory : uint8 { All, Track, Obstacle, Effect };
enum class EBogCourseShape : uint8 { Segment, Circle, Triangle, Box, Tube, Fork, Crown, Chute, Zone };

USTRUCT()
struct FBogCoursePart
{
    GENERATED_BODY()

    UPROPERTY(SaveGame) EBogCoursePart Kind = EBogCoursePart::Rail;
    UPROPERTY(SaveGame) FVector2D Position = FVector2D::ZeroVector;
    UPROPERTY(SaveGame) double Angle = 0.;
    UPROPERTY(SaveGame) double Size = 120.;
    UPROPERTY(SaveGame) double Power = 0.;
    UPROPERTY(SaveGame) int32 Option = 0;
    // Keep the legacy screen-plane fields so older SaveGames load at zero depth.
    UPROPERTY(SaveGame) double Depth = 0.;
    UPROPERTY(SaveGame) double RotateX = 0.;
    UPROPERTY(SaveGame) double RotateZ = 0.;

    bool IsSpatial() const { return Depth != 0. || RotateX != 0. || RotateZ != 0.; }
    FQuat SceneTilt() const;
    FQuat TrialTilt() const;
    FVector TrialPosition() const { return FVector(Position.X, Position.Y, Depth); }

    bool operator==(const FBogCoursePart& Other) const
    {
        return Kind == Other.Kind && Position == Other.Position && Angle == Other.Angle &&
            Size == Other.Size && Power == Other.Power && Option == Other.Option &&
            Depth == Other.Depth && RotateX == Other.RotateX && RotateZ == Other.RotateZ;
    }
};

USTRUCT()
struct FBogCustomCourse
{
    GENERATED_BODY()

    UPROPERTY(SaveGame) FGuid Id;
    UPROPERTY(SaveGame) FString Name;
    UPROPERTY(SaveGame) TArray<FBogCoursePart> Parts;
    UPROPERTY(SaveGame) FVector2D CanvasPosition = FVector2D::ZeroVector;
    UPROPERTY(SaveGame) FVector2D Dimensions = FVector2D(800., 800.);

    bool IsValid() const;
    bool IsSpatial() const;
    FVector2D PositionLimits() const;
    FVector2D ClampLocal(FVector2D Position) const;
    FBox2D CanvasBounds() const;
    void Resize(FVector2D NewDimensions, FVector2D NewCenter);
    static FBogCustomCourse Blank();
    static FBogCustomCourse Example();
    static FBogCustomCourse LayeredExample();
};

USTRUCT()
struct FBogCourseWorkspace
{
    GENERATED_BODY()

    UPROPERTY(SaveGame) FGuid Id;
    UPROPERTY(SaveGame) FString Name;
    UPROPERTY(SaveGame) TArray<FBogCustomCourse> Machines;

    bool IsValid() const;
    static FBogCourseWorkspace WithMachine(FBogCustomCourse Machine);
};

UCLASS()
class UBogCourseLibrary final : public USaveGame
{
    GENERATED_BODY()
public:
    static constexpr int32 MaxCourses = 30;
    static constexpr int32 MaxPublished = 512;

    UPROPERTY(SaveGame) int32 Version = 1;
    UPROPERTY(SaveGame) int64 Revision = 0;
    // Retain the v1 property name so existing SaveGames can become single-machine workspaces.
    UPROPERTY(SaveGame) TArray<FBogCustomCourse> Courses;
    UPROPERTY(SaveGame) TArray<FBogCourseWorkspace> Workspaces;
    UPROPERTY(SaveGame) TArray<FBogCustomCourse> Published;

    static UBogCourseLibrary* Load(const FString& SlotBase);
    bool WriteWorkspace(FBogCourseWorkspace& Draft, bool bCopy, const FString& SlotBase, FText& Error);
    bool Publish(const FBogCustomCourse& Machine, const FString& SlotBase, FText& Error);
    bool ImportPublished(FBogCustomCourse Course, const FString& SlotBase, FGuid& LevelId, bool& bAlreadyImported, FText& Error);

private:
    bool WriteSnapshot(TArray<FBogCourseWorkspace> NewWorkspaces, TArray<FBogCustomCourse> NewPublished,
        const FString& SlotBase, FText& Error);
};

struct FBogCoursePartInfo
{
    const TCHAR* Name;
    const TCHAR* Description;
    const TCHAR* SizeLabel;
    const TCHAR* PowerLabel;
    double SizeMin, SizeMax, PowerMin, PowerMax;
    FLinearColor Color;
    EBogCourseCategory Category = EBogCourseCategory::Track;
    EBogCourseShape Shape = EBogCourseShape::Segment;
    double DefaultSize = 120.;
    double DefaultPower = 0.;
    double DefaultAngle = 0.;
    bool bAngle = true;
    const TCHAR* SearchTerms = TEXT("");
};

namespace BogCourse
{
constexpr double DefaultMachineSize = 800.;
constexpr double MinMachineSize = 100.;
constexpr double MaxMachineSize = 1.e7;
constexpr double MachinePadding = 30.;
constexpr double CabinetRim = 24.;
constexpr int32 MaxMachines = 64;
constexpr double MarbleRadius = 9.;
constexpr double SurfaceHalfWidth = 7.;
constexpr double MaxPartDepth = 5000.;
constexpr double FinishHalfDepth = 14.;
constexpr int32 MaxParts = 66;
constexpr int32 MaxNameLength = 32;

struct FCanvasView
{
    FVector2D Center = FVector2D::ZeroVector;
    double HalfSpan = 480.;

    FVector2D ToWorld(FVector2D UnitPoint) const { return Center + UnitPoint * HalfSpan; }
    FVector2D ToUnit(FVector2D WorldPoint) const { return (WorldPoint - Center) / HalfSpan; }
    void Zoom(double Steps, FVector2D Anchor);
    void Frame(const FBox2D& Bounds);
    double GridStep() const;
};

// The capture and Slate overlay share this orthographic camera. Scene axes
// are (-depth, horizontal, height) so the original front view stays intact.
struct FOrbitView
{
    bool bEnabled = false;
    double Yaw = 28.;
    double Pitch = -18.;
    double Depth = 0.;

    FRotator Rotation() const { return bEnabled ? FRotator(Pitch, Yaw, 0.) : FRotator::ZeroRotator; }
    FVector Center(const FCanvasView& View) const { return {bEnabled ? -Depth : 0., View.Center.X, View.Center.Y}; }
    FVector2D Project(FVector Point, const FCanvasView& View) const;
    FVector RayOrigin(FVector2D Unit, const FCanvasView& View) const;
};

const FBogCoursePartInfo& Info(EBogCoursePart Kind);
TOptional<EBogItem> ItemType(EBogCoursePart Kind);
FBogCoursePart MakePart(EBogCoursePart Kind, FVector2D Position);
FVector2D Direction(const FBogCoursePart& Part, double ExtraAngle = 0.);
FVector2D ClampMachineSize(FVector2D Dimensions);
bool HitPart(const FBogCoursePart& Part, FVector2D Point);
FBogCoursePart MovingPart(const FBogCoursePart& Part, double Time, bool bSwitched);

struct FSegment
{
    FVector2D A, B;
};
using FSegments = TArray<FSegment, TInlineAllocator<10>>;
FSegments Segments(const FBogCoursePart& Part);

struct FTrialBall
{
    // The integrator keeps the original horizontal and vertical indices. Z is depth here.
    FVector Position = FVector::ZeroVector;
    FVector Velocity = FVector::ZeroVector;
    double FinishTime = -1.;
    bool bMissed = false;
    double PortalReady = 0.;
    double PuffRadius = 0.;
    FVector JetImpulse = FVector::ZeroVector;
    FBogItemBall Effects;

    bool IsActive() const { return FinishTime < 0. && !bMissed; }
    double Radius() const { return MarbleRadius + PuffRadius; }
};

class FTrial
{
public:
    enum class EState { Ready, Running, Finished, Missed, TimedOut };

    void Reset(const FBogCustomCourse& Course);
    void Launch(const FBogCustomCourse& Course, int32 BallCount = 1);
    void Advance(const FBogCustomCourse& Course, double DeltaSeconds);
    void Boost();
    int32 FinishedCount() const;
    bool IsConsumed(int32 PartIndex) const;
    bool IsSwitched(int32 PartIndex) const;
    int32 PortalExit(int32 PartIndex) const;

    EState State = EState::Ready;
    TArray<FTrialBall, TInlineAllocator<3>> Balls;
    double Elapsed = 0.;

private:
    struct FPartState
    {
        bool bUsed = false;
        bool bSwitched = false;
        int32 PortalLink = INDEX_NONE;
        double SwitchReadyAt = 0.;
        double ZoneUntil = 0.;
        int32 Owner = INDEX_NONE;
        double JumpReady[3] = {};
    };

    void Step(const FBogCustomCourse& Course, double Dt);
    void LinkPortals(const FBogCustomCourse& Course);
    void StepBall(const FBogCustomCourse& Course, int32 BallIndex, double Dt);
    void ApplyItem(const FBogCoursePart& Part, int32 PartIndex, EBogItem Item, int32 BallIndex);
    void ApplyBallEffects(FTrialBall& Ball, int32 BallIndex, double Dt);
    int32 LeadingTarget(int32 BallIndex) const;
    void ResolveBallContacts();
    TArray<FPartState> Parts;
    double Accumulator = 0.;
    bool bSpatial = false;
};
}
