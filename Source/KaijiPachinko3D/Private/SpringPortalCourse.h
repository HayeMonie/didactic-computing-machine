#pragma once

#include "CoreMinimal.h"
#include "BogRaceRoster.h"
#include "GameFramework/Actor.h"
#include "SpringPortalCourse.generated.h"

class APlayerController;
class APachinkoMachine;
class UCameraComponent;
class UPointLightComponent;
class UProceduralMeshComponent;
class USpringPortalCourseDefinition;
class UStaticMeshComponent;

UCLASS()
class ASpringPortalCourse final : public AActor
{
    GENERATED_BODY()

public:
    ASpringPortalCourse();
    static const USpringPortalCourseDefinition* LoadDefinition();
    bool Build(APachinkoMachine& Models,const USpringPortalCourseDefinition& Setup,bool bPreview);
    void Frame(APlayerController& Player, double DeltaSeconds, bool bRecordDemo=false);
    void ResetRace();
    bool MoveRaceBall(int32 Runner,UPrimitiveComponent& Body,const FVector& Previous,double DeltaSeconds,double BallRadius);
    bool HasRaceBall(int32 Runner) const;
    bool HasReleasedRaceBall(int32 Runner) const;
    void AnimateCourse(double DeltaSeconds);
    FVector RaceViewAnchor() const;
    double GetRaceViewHeight() const;
    FVector PortalLocation(bool bExit) const;
    double GetPortalHalfSize() const;
    int32 GetFanCount() const { return WindRotors.Num(); }
    void WindGuide(int32 FanIndex, FVector& Top, FVector& Bottom) const;
    double GetAnimationTime() const { return LightClock; }

    enum class EPhase { Ready, Rolling, Cleared };
    EPhase GetPhase() const { return Phase; }
    double GetElapsed() const { return Preview.Elapsed; }
    int32 GetHits() const { return Preview.Hits; }

#if WITH_DEV_AUTOMATION_TESTS
    bool RunAudit();
#endif

private:
    struct FSpring
    {
        FVector2D Center, Inward;
    };
    struct FMarbleMotion
    {
        FVector2D Position=FVector2D::ZeroVector, Velocity=FVector2D::ZeroVector;
        double Elapsed=0., Accumulator=0., Radius=8.;
        int32 Hits=0;
        bool bThroughPortal=false;
    };
    enum class ERaceTransit : uint8 { Approaching, InChamber, Released };
    struct FRaceTransit
    {
        FMarbleMotion Motion;
        FVector2D FeedFrom=FVector2D::ZeroVector, FeedTo=FVector2D::ZeroVector;
        double FeedTime=0.;
        ERaceTransit State=ERaceTransit::Approaching;
        TEnumAsByte<ECollisionEnabled::Type> Collision=ECollisionEnabled::QueryAndPhysics;
    };

    void Reset();
    void Launch();
    void Advance(FMarbleMotion& Motion,double DeltaSeconds,double Steering) const;
    void Step(FMarbleMotion& Motion,double Steering) const;
    double DownwardWind(const FVector2D& Point) const;
    void UpdatePreviewMarble();
    FVector ToWorld(const FVector2D& Point) const;

    UPROPERTY() TObjectPtr<const USpringPortalCourseDefinition> Definition;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Marble;
    UPROPERTY() TObjectPtr<UPointLightComponent> EntranceLight;
    UPROPERTY() TObjectPtr<UPointLightComponent> ExitLight;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> WindRotors;
    TArray<FSpring> Springs;
    FMarbleMotion Preview;
    FRaceTransit RaceBalls[BogRunnerCount];
    EPhase Phase=EPhase::Ready;
    double LightClock=0., ExitFlashUntil=0.;
};
