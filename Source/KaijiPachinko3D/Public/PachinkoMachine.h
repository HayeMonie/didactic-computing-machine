#pragma once
#include "CoreMinimal.h"
#include "BogRaceRoster.h"
#include "GameFramework/Actor.h"
#include "MarbleWorkshop.h"
#include "PachinkoMachine.generated.h"
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPhysicalMaterial;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UTexture2D;
class UTextRenderComponent;
struct FBogWindField
{
    FVector Origin,Direction,Side;
    double OutletDistance,Reach,HalfWidth;

    FVector Outlet() const { return Origin+Direction*OutletDistance; }
    FVector End() const { return Origin+Direction*Reach; }

    bool Contains(const FVector& World,double Margin=0.) const
    {
        const FVector Offset=World-Origin;
        const double Along=Offset.Dot(Direction);
        return Along>=OutletDistance-Margin && Along<=Reach+Margin &&
            FMath::Abs(Offset.Dot(Side))<=HalfWidth+Margin;
    }
};

enum class EBogProp : uint8 { Empty, Boost, Brake, Guide, Hop, Bumper, Phase, Trigger, Cushion };
enum class EBogRaceFeature : uint8 { Peg, Arm, Belt, Ramp, Gate };
enum class EBogCrownPort : uint8 { None, Blue, Gold, Center };
const TCHAR* BogPropName(EBogProp Prop);
int32 BogPropCost(EBogProp Prop);
struct FBogSlot
{
    FVector Center, Forward, Right;
    int32 Stage=0,Key=0,Mask=0;
    FString Label;
};
struct FBoardMover
{
    USceneComponent* Pivot=nullptr;
    int Id=0;
    bool Pin=false;
};
UCLASS()
class APachinkoMachine final : public AActor
{
    GENERATED_BODY()
public:
    APachinkoMachine();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void PostRegisterAllComponents() override;
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    void Build();
    void SetStartingGate(bool Open);
    void SetGlassVisible(bool Visible);
    void SetSlotCursor(int32 Active,bool Visible);
    void SetProp(int32 At,EBogProp Kind,int32 Angle);
    void SetCourseProps(int32 Seed);
    bool HasNearbyPropSocket(FVector2D Map,double Distance) const;
    static bool ClearsCourseWalls(FVector2D From,FVector2D To,double Radius);
    static bool HasOpenPickupApproach(FVector2D Map);
    void Contact(UPrimitiveComponent* Part,int Runner);
    bool IsProp(UPrimitiveComponent* Part,int32& At) const;
    static FVector Board(double X,double Y,double Depth=0);
    static FVector BoardNormal();
    static FVector Coordinate(FVector P);
    bool IsCabinetOccluding(const FVector& Eye,const FVector& Point) const;
    FVector KeepRaceCameraClear(const FVector& Target,const FVector& Offset) const;
    static FVector Entry(double lane,double jitter);
    static bool Goal(FVector From,FVector To,double& Fraction);
    static double Boundary(int N);
    static const TCHAR* Zone(int N);
    static constexpr float BallRadius=3.05f;
    static constexpr double WidthScale=2.;
    static constexpr double CabinetFrontDepth=298.;
    static constexpr double CabinetApronExtension=150.;
    TArray<FBogSlot> Slots;
    int LoadedTripo=0;
    static int CellCount();
    static int CellAt(double Y);
    static double CellStart(int Index);
    static const TCHAR* CellName(int Index);
    static const TCHAR* CellDisplayName(int Index);
    static const TCHAR* CellHint(int Index);
    static double GoalDistance();
    static FVector RacePoint(double X,double Y,double Depth);
    int32 RaceLayer(const FVector& World) const;
    FVector RacePort(int32 Layer,bool bSide) const;
    FVector RaceSidePort(int32 Layer,const FVector& From) const;
    EBogCrownPort CrossCrownPort(const FVector& From,const FVector& To,double& Fraction) const;
    int32 CrownObstacleTier(const UPrimitiveComponent* Part) const;
    static double CrownRunoutStart();
    static double CrownSpringStart();
    static double CrownFinishStart();
    static const TCHAR* CrownFinishStage(double Y);
    double ChaseSwitchRemaining() const;
    bool ChaseSwitchDiverted() const {return bSwitchDiverted;}
    bool SpringFlightActive() const;
    bool SpringResultRecent() const {return MotorTime-SpringLandedAt<1.05;}
    bool CrownNudgeTarget(const FVector& World,FVector& Target) const;
    int32 RaceFeatureId(UPrimitiveComponent* Part) const;
    bool SkillWind(const FVector& World,double Margin,int32& Id,FVector& Point,FVector& Wind) const;
    bool SkillOverloadPoint(const FVector& World,double Radius,int32& Id,FVector& Point) const;
    bool SkillFork(const FVector& World,FVector& Left,FVector& Right) const;
    FVector SkillFixturePoint(int32 Card) const;
    void SetSkillWind(int32 Id,double Seconds);
    void SetSkillOverload(int32 Id,double Seconds);
    void SetSkillDiskSlow(int32 Layer,double Seconds);
    void SetSkillRoute(int32 Side,double Seconds);
    void ClearSkillMechanisms();
    bool NearRaceFeature(const FVector& World,EBogRaceFeature Kind,double Distance,FVector& Point,int32& Id) const;
    static int32 RaceTerrain(double Y);
    void SlowRaceDisk(double Seconds);
    void BoostRaceArm(int32 Id,double Seconds);
    void SetRaceGlider(int32 I){RogueGlider=I;}
    UMaterialInterface* GhostMaterial() const { return Glass; }
    void SetRunnerStats(int I,const FBogMarbleStats& Stats){PhysicsProfiles[I]=Stats;}
    const FBogMarbleStats& RunnerStats(int I)const{return PhysicsProfiles[I];}
    double RunnerRadius(int I)const{return PhysicsProfiles[I].Radius();}
    double RunnerMass(int I)const{return PhysicsProfiles[I].Mass();}
    void Landing(UPrimitiveComponent*,UPrimitiveComponent*,int,const FVector&);
    void CoinStep(UPrimitiveComponent* Body,int Runner,FVector Prev,FVector Now,double Dt);
    void Drum(UPrimitiveComponent* Body,UPrimitiveComponent* Target,int Runner);
    UMaterialInterface* RacerMaterial() const {return Lacquer;}
    UMaterialInterface* BandMaterial() const {return Metal;}
#if WITH_DEV_AUTOMATION_TESTS
    bool AuditArmGeometry() const;
#endif
    static double PlacedWindFanHalfSize();
    static FBogWindField BoardWind(FVector2D Map,double Degrees,double Depth,double FanHalfSize=0.);
    static void AttachWindRange(AActor& Owner,USceneComponent& Parent,
        const FVector& Center,const FVector& HalfFlow,const FVector& HalfSide,bool bShowDirection=false);
    static void AttachBoardWindRange(AActor& Owner,USceneComponent& Parent,const FBogWindField& Field);
    class UProceduralMeshComponent* AttachTripoItemModel(AActor& ItemActor,USceneComponent& Parent,FName Asset,
        double HalfSize,const FQuat& Rotation,FName TextureAsset=NAME_None,const TCHAR* Subdirectory=TEXT("InfiniteItems"));
private:
    int32 RogueArm=INDEX_NONE, RogueGlider=INDEX_NONE;
    double RogueDiskUntil=0, RogueDiskLag=0, RogueArmUntil=0;
    TMap<int32,double> RogueArmLag;
    int32 SkillVent=INDEX_NONE, SkillMechanism=INDEX_NONE, SkillDisk=INDEX_NONE, SkillRoute=0;
    double SkillVentUntil=0.,SkillOverloadUntil=0.,SkillDiskUntil=0.,SkillRouteUntil=0.;
    double SkillDiskLag[4]={};
    TMap<int32,double> SkillArmOffset;
    double RaceArmTime(int32 Id) const;
    FBogMarbleStats PhysicsProfiles[BogRunnerCount];
    UPROPERTY() TObjectPtr<UMaterialInterface> Metal;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<UMaterialInstanceDynamic>> TripoItemMaterials;
    UPROPERTY() TObjectPtr<UMaterialInterface> Lacquer;
    UPROPERTY() TObjectPtr<UMaterialInterface> Lamps;
    UPROPERTY() TObjectPtr<UMaterialInterface> Glass;
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> TripoTextures;
    UPROPERTY() TArray<TObjectPtr<UPhysicalMaterial>> Contacts;
    UPROPERTY() TObjectPtr<USceneComponent> GlassPanel;
    TArray<FBox> CabinetOccluders;
    UPROPERTY() TObjectPtr<USceneComponent> StartGate;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> SlotMarkers;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> Props;
    UPROPERTY() TMap<int32,TObjectPtr<USceneComponent>> PropWindRotors;
    bool ShowSockets=true;
    int32 ActiveSocket=INDEX_NONE;
    TArray<FBoardMover> Movers;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Gfx;
    TArray<int32> StaticInstanceCounts;
    void UpdateCourseVisuals(bool bBuildStatic);
    void SetPropInSlot(int32 Slot,EBogProp Kind,int32 Angle);
    TOptional<int32> CoursePropSeed;
    TBitArray<> CourseWindHits[BogRunnerCount];
    TArray<FVector2D> SlotCoords;
    TArray<EBogProp> Kinds;
    TArray<int32> Angles;
    TMap<TWeakObjectPtr<UPrimitiveComponent>,int32> PropParts;
    TArray<double> LastStroke;
    TArray<double> NextAllowed;
    TWeakObjectPtr<USceneComponent> BuildMarker;
    bool bBuilt=false,bRunning=false;
    double MotorTime=0;int UsedItems=0,FieldHits[BogRunnerCount]={};double GlueTo[BogRunnerCount]={},JetAt[BogRunnerCount]={},JetTo[BogRunnerCount]={},ZoneTo[16]={};
    void FieldItems(UPrimitiveComponent*,int,FVector,double);
public:
    int FieldMask(int i)const{return FieldHits[i];}
    bool BallHasJet(int i)const{return JetTo[i]>MotorTime;}
    double LastSpringTime(int i)const{return LastDrum[i];}
private:
    TArray<UPrimitiveComponent*> CruxBodies;
    FTransform PreviousCrownDisk;
    UPROPERTY(Transient) TObjectPtr<UPrimitiveComponent> CrownObstacles[3];
    TWeakObjectPtr<USceneComponent> ChaseTongue;
    TWeakObjectPtr<UMaterialInstanceDynamic> ChaseLamp;
    TWeakObjectPtr<USceneComponent> JumpPads[2];
    TWeakObjectPtr<UMaterialInstanceDynamic> JumpLamps[2];
    enum class EChaseRoute : uint8 { Approaching, Direct, Pressure, Detour };
    enum class EJumpPhase : uint8 { Approaching, Flight, Landed };
    struct FRunoutBall
    {
        int8 Lane=-1;
        EChaseRoute Chase=EChaseRoute::Approaching;
        EJumpPhase Jump=EJumpPhase::Approaching;
        double EntrySpeed=0.;
    };
    FRunoutBall RunoutBalls[BogRunnerCount];
    int32 RunoutEntries=0;
    double SwitchStartedAt=-1., SwitchDuration=0., SpringLandedAt=-10.;
    double SpringFiredAt[2]={-10.,-10.};
    bool bSwitchDiverted=false;
    void BuildCrownRunout();
    void ResetCrownRunout();
    void DriveCrownRunout();
    void StepCrownRunout(UPrimitiveComponent& Ball,int32 Runner,const FVector& Map,const FVector& Velocity);
    TArray<int> BeltIds; USceneComponent* LidPivot=nullptr; USceneComponent* RatPivot=nullptr;
    FVector Locations[BogRunnerCount]={}; uint32 DrivenMask[BogRunnerCount]={}; double LastDrum[BogRunnerCount]={};
    double TriggerAt=-1; bool LidClosed=false; int RatMask=0,RatTouch=0,RatSign=1,RatPending=0;
    TMap<TWeakObjectPtr<UPrimitiveComponent>,int> RefIDs; TArray<TArray<int>> FloorBins; USceneComponent* Lids[2]={}; bool Closed[2]={};
    FVector PrevVel[BogRunnerCount]={};double Idle[BogRunnerCount]={},Landed[BogRunnerCount]={};void EnableLid(int,bool);
    void BuildLand();
    bool bBench=false;double BenchAge=0;FVector BenchTan,BenchNorm,BenchOrigin[2];class USphereComponent* BenchBalls[2]={};void StartBench();void StepBench(double);
    void BuildCrux(); void DriveDisks(); void UpdateSwitches(); double BeltSpeed(int Id)const;
    void ReleaseStalledCrownBall(UPrimitiveComponent& Body,int32 Runner,const FVector& Velocity,double Dt);
    void BuildHall();
    void BuildCabinet();
    void MakeBoard();
    void Animate();
    USceneComponent* MakePin(double X,double Y,double Radius,FLinearColor C,int Material,bool Halo);
    USceneComponent* MakeBlade(double X,double Y,double Length,double Radius,double Angle,FLinearColor C,int Material);
    bool AddSculpture(const FString& Name,FVector Location,double HalfSize);
};
