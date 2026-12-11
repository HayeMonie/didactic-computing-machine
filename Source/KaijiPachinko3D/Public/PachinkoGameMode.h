#pragma once

#include "CoreMinimal.h"
#include "BogRaceRoster.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "PachinkoMachine.h"
#include "PachinkoFeedback.h"
#include "BogRogueCards.h"
#include "BogSkillCards.h"
#include "BogInfiniteItems.h"
#include "PachinkoGameMode.generated.h"

class ACameraActor;
class APlayerController;
class UMaterialInstanceDynamic;
class USphereComponent;
class UBoxComponent;
class UStaticMeshComponent;
class SBogMarbleWorkshop;
class SBogCourseEditor;
class ABogCourseEditorScene;
class ASpringPortalCourse;
class UTextureRenderTarget2D;
class USceneCaptureComponent2D;
class UTexture2D;

enum class EBogRacePhase : uint8 { Build, Countdown, Racing, Results };
struct FPachinkoRunner
{
    const TCHAR* Name=nullptr;
    FLinearColor Color;
    double Progress=0;
    double FinishTime=-1;
    int32 Stage=0, Rank=0, Fork=0, Contacts=0;
    bool bDNF=false;
    FString CustomName, ShortName, Motto;
    FBogMarbleSpec Spec;
    const TCHAR* Label()const{return CustomName.IsEmpty()?Name:*CustomName;}
    const TCHAR* ShortLabel()const{return CustomName.IsEmpty()?Name:*ShortName;}
};

struct FBogPlaced
{
    EBogProp Kind=EBogProp::Empty;
    int32 Angle=0;
};

USTRUCT()
struct FPachinkoRaceBall
{
    GENERATED_BODY()
    UPROPERTY(Transient) TObjectPtr<UPrimitiveComponent> Body;
    int32 Runner=0, Point=2, Checks=0;
    uint32 UsedProps=0;
    double BrakedUntil=0;
    FVector Previous=FVector::ZeroVector;
    double LastImpact=-100;
    bool bHitCourseObstacle=false;
    EBogCrownPort CrownPort=EBogCrownPort::None;
    uint8 CrownObstacleHits=0;
    bool HasCrownMark() const { return CrownPort==EBogCrownPort::Gold; }
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Visual;
    int LastCell=0;
    UPROPERTY(Transient) TObjectPtr<USphereComponent> Sphere;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Skin;
};

struct FBogEvent
{
    FString Title, Detail;
    FLinearColor Color;
};

UCLASS()
class APachinkoGameMode final : public AGameModeBase
{
    GENERATED_BODY()
public:
    APachinkoGameMode();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;

    TArray<FPachinkoRunner> Runners;
    UPROPERTY(Transient) TArray<FPachinkoRaceBall> Balls;
    TArray<FBogPlaced> Props;
    TArray<int32> Finishers;
    TArray<FBogEvent> Events;
    EBogRacePhase Phase=EBogRacePhase::Build;
    EBogProp Tool=EBogProp::Boost;
    int32 Selected=0, Slot=0, Hover=INDEX_NONE, CameraMode=0, Leader=INDEX_NONE;
    int32 Winner=INDEX_NONE, PropHits=0, Overtakes=0, Contacts=0, Passes=0;
    double RaceTime=0, Countdown=0, Clock=0, ResultsAt=0, WinnerAt=-1;
    bool bTrial=false, bVideo=false;
    FString Status;
    FLinearColor StatusColor;
    int32 UseBudget() const;
    int32 CountPlaced() const;
    APachinkoMachine* GetMachine() const { return Machine; }
private:
    friend class APachinkoHUD;
    UPROPERTY(Transient) TObjectPtr<ASpringPortalCourse> SpringPortalCourse;
    UPROPERTY(Transient) TObjectPtr<ASpringPortalCourse> FinaleSpringPortalCourse;
    void InstallFinaleSpringPortalCourse();
    bool IsInFinaleSpringPortal(int32 Runner) const;
    bool OpenSpringPortalCourse();
    void TickSpringPortalCourse(float DeltaSeconds);
    FBogInfiniteItems Items;
    void SetInfiniteItems(bool bEnabled);
    void ResetItemRound(bool bAdvance);
    void BuildCoursePickups();
    void StartItemRace();
    void SettleItemRace();
    void ItemBuildInput(APlayerController& PC);
    void ItemRaceInput(APlayerController& PC);
    bool PlaceItem(const FBogItemPlacement& Item);
    bool WithdrawItem(int32 Index);
    bool ValidItemSpot(const FBogItemPlacement& Item,FString& Error,bool bCheckPassage) const;
    bool ItemPassageOpen(const FBogItemPlacement& Item) const;
    double ItemDepth(const FVector2D& Map) const;
    FVector ItemWorld(const FVector2D& Map,double Depth) const;
    AActor* SpawnPlacedItem(const FBogItemPlacement& Item);
    void ItemStep(double Dt);
    bool ItemMotion(int32 Runner,double Dt);
    void ItemContact(int32 Runner,UPrimitiveComponent* Other,const FVector& Impulse,const FHitResult& Hit);
    void ApplyItem(int32 Runner,const FBogItemPlacement& Item);
    void CueItem(int32 Runner,EBogItem Kind,const TCHAR* Detail);
    void UpdateItemBody(int32 Runner);
    bool CastItemSkill(int32 Runner,int32 Slot);
    int32 ItemTarget(int32 Runner,bool bBehind=false) const;
#if WITH_DEV_AUTOMATION_TESTS
    bool RunItemAudit();
#endif
    FBogRogueRace Rogue;
    struct FSkillSample { double At; FVector P,V,Spin; };
    struct FSkillRuntime
    {
        int32 Card=0, Owner=INDEX_NONE, Target=INDEX_NONE, Charge=0, Side=1;
        int32 Feature=INDEX_NONE, Layer=INDEX_NONE, Hits=0;
        EBogSkillPhase Phase=EBogSkillPhase::Locked;
        double At=0., Until=0., SecondAt=0., EffectStep=0., SpeedCap=0.;
        FVector Location=FVector::ZeroVector, From=FVector::ZeroVector, Direction=FVector::ZeroVector;
        FVector Ghost=FVector::ZeroVector;
        TWeakObjectPtr<UPrimitiveComponent> OwnerBody, TargetBody;
        float Mass=0.f, TargetMass=0.f, Damping=0.f;
        ECollisionResponse Collision=ECR_Block;
        uint8 Affected=0;
        bool bSecondUsed=false, bFieldTriggered=false, bAimPoint=false;
    };
    FSkillRuntime Skill;
    int32 CrownRunner=INDEX_NONE;
    double CrownSkillNoticeUntil=0.;
    bool bCrownNudgeUsed=false, bCrownNudgeAudit=false;
    bool CrownNudgeTarget(FVector& Target) const;
    bool TryCrownNudge();
    TArray<FSkillSample> SkillHistory;
    int32 SkillPending=0, SkillChoices[3]={}, SkillFocus=0, SkillShowcase=0, SkillFixture=0;
    bool bSkillSweep=false,bSkillDraftAudit=false,bSkillFixturePlaced=false;
    int32 SkillAuditPicked=0;
    void InitSkill();
    void OfferSkillCards();
    bool PickSkillCard(int32 Choice);
    void ReleaseSkillCard();
    void ClearSkillCard();
    bool SkillResultsInput(APlayerController& PC);
    void SkillUpdateInput(APlayerController& PC);
    void SkillTick(float Dt);
    bool SkillActivate();
    void SkillCancel();
    void SkillCycleTarget();
    bool SkillValidTarget(int32 Target) const;
    bool SkillAimPoint(FVector& Out,bool bUseCursor,APlayerController* PC=nullptr) const;
    bool SkillLegalPosition(int32 Runner,const FVector& P,const FVector* From=nullptr) const;
    bool SkillExecute(int32 Target,const FVector& Location);
    void SkillExpire();
    void SkillEffect(const TCHAR* What,int32 Target=INDEX_NONE);
    void SetupSkillFixture();
    void FinishSkillSweep();
    int32 RogueChoices[3]={}, RogueFocus=0, RoguePending=0;
    int32 RogueShowcase=0, RogueTestOwner=0, RogueAuditPicked=0;
    bool bRogueLoopAudit=false, bRogueOff=false, bRogueFollow=false;
    bool bRogueContactFixture=false;
    bool bRogueClip=false, bRogueClipFlushed=false;
    int32 RogueClipTick=-1, RoguePreviewTarget=INDEX_NONE;
    double RogueClipAt=-1.;
    struct FRogueCapturedFrame { double Clock; TArray64<uint8> Jpeg; };
    TArray<FRogueCapturedFrame> RogueCapturedFrames;
    void FlushRogueClip();
    UPROPERTY(Transient) TObjectPtr<UBoxComponent> RogueDice;
    UPROPERTY(Transient) TObjectPtr<USphereComponent> RogueShadow;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> RogueShadowSkin;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> RogueOriginalSkin;
    UPROPERTY(Transient) TObjectPtr<UPhysicalMaterial> RogueOriginalContact;
    void InitRogue();
    void OfferRogueCards();
    bool PickRogueCard(int32 Slot);
    bool RogueResultsInput(APlayerController& PC);
    void ReleaseRogueCard(bool bTest);
    void ClearRogueCard();
    void TickRogue(double Dt);
    void HitRogue(int32 Runner,UPrimitiveComponent* Other,const FVector& ImpactNormal,double Strength);
    void ReturnRogue(int32 Runner,const FVector& Entry);
    bool RogueAlive(int32 I) const;
    int32 RogueNearest(int32 I,bool bAhead,double MaxDistance=1.e8) const;
    void RogueProc(int32 Target,int32 Partner,const TCHAR* Detail,double Seconds=0);
    void RogueResize(int32 I,double Scale,double MassScale);
    void RogueSetDice(int32 I,bool bOn);
    void RogueExpire();
    void RogueStartShadow();
    void RogueEndShadow();
    void RogueImpulse(int32 I,const FVector& Change);
    double RogueDownSpeed(int32 I) const;
    FVector RogueSafeLane(double X,double Y,double Depth,int32 Runner) const;
    void RogueMove(int32 Runner,const FVector& P,const FVector& V);
    void PlaceRogueContactFixture(int32 Target,const FVector& P,const FVector& V);
    TSharedPtr<SBogMarbleWorkshop> WorkshopScreen,RetiringWorkshop;
    TSharedPtr<SBogCourseEditor> CourseEditorScreen,RetiringCourseEditor;
    UPROPERTY(Transient) TObjectPtr<ABogCourseEditorScene> CourseEditorScene;
    bool OpenCourseEditor();
    void CloseCourseEditor(bool bRestoreInput=true);
    UPROPERTY() TObjectPtr<UMarbleWorkshopSave> Workshop;
    UPROPERTY() TObjectPtr<AActor> Studio;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> PreviewSphere;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> PreviewTrailMesh;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> PreviewCapture;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> PreviewTarget;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PreviewMID;
    TUniquePtr<FBogFeedback> PreviewTrail;
    double PreviewTrailAt=0.;
    UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> RaceComponents;
    FLinearColor DefaultColors[BogRunnerCount];
    bool bWorkshopRosterChanged=false,bWorkshopCapture=false,bWorkshopAudit=false;
    bool bShowWorkshopOnLaunch=true;
    int WorkshopStep=0;
    void InitWorkshop();
    void ResolveWorkshopRoster();
    void MakeWorkshopStudio();
    void OpenWorkshop();
    void CloseWorkshop();
    void TickWorkshopDemo();
    void BeginWorkshopBench();void TickWorkshopBench(double Dt);void WorkshopPersistenceTest();
    UPROPERTY() TObjectPtr<USphereComponent> BenchBodies[10]{};
    FBogMarbleStats BenchProperties[10];
    double WorkshopBenchTime=0.,BenchBouncePeak[2]{};
    FVector BenchDir,BenchNorm;
    bool bBenchmarkLogged=false;
    FBogFeedback FX;
    bool bFeedback=false, bImpactMotion=true;
    int32 CountdownCue=0;
    FVector CleanEye=FVector::ZeroVector;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> FeedbackMesh;
    UPROPERTY() TObjectPtr<class UPointLightComponent> BurstLight;
    void SetupFeedback();
    void DrawFeedback(float Dt);
    void FeedbackCue(EBogCue Kind,FVector Where,FLinearColor Color,int32 Index=0);
    void FeedbackContact(int32 Runner,UPrimitiveComponent* Self,UPrimitiveComponent* Other,double Impulse,const FHitResult& Hit);
    void FeedbackRumble(float Strength,float Span);
    UPROPERTY() TObjectPtr<APachinkoMachine> Machine;
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BallMaterials[BogRunnerCount];
    UPROPERTY() TObjectPtr<UPhysicalMaterial> BallContact;
    FRandomStream Random;
    TMap<int32,double> PairCooldown;
    TMap<int32,int32> PairPositions;
    FDelegateHandle CaptureHandle;
    FString VideoDir;
    FVector CameraFocus=FVector::ZeroVector;
    FVector PreviousLeaderPosition=FVector::ZeroVector;
    int32 LockedCameraRunner=INDEX_NONE;
    double WinPulseUntil=0, LastOvertakeAt=-1, LastContactAt=-1, SmokeDelay=0;
    float OrbitYaw=28, OrbitPitch=20;
    double OrbitZoom=1.,OrbitCenter=.5;
    float FollowYaw=0.f, FollowPitch=0.f;
    double FollowZoom=1.;
    bool bWasOverview=false;
    int32 Seed=6219, Round=0, ActiveSeed=0, Scenario=0, SmokeCount=0, SmokeRuns=0, SmokeFails=0;
    int32 PendingLeader=INDEX_NONE, VideoStep=0, FrameNumber=0, LastMarker=INDEX_NONE, MoveSource=INDEX_NONE;
    double PendingSince=0;
    bool bAB=false, bGlass=false, bPaletteDragging=false, bNoViewport=false;

    UFUNCTION() void OnBallHit(UPrimitiveComponent* Self,AActor* Other,UPrimitiveComponent* OtherComp,
        FVector NormalImpulse,const FHitResult& Hit);
    UPROPERTY() TObjectPtr<AActor> ProbeActor;
    UPROPERTY() TObjectPtr<AActor> ProbeFixture;
    UPROPERTY() TObjectPtr<USphereComponent> ProbeBody;
    bool bProbe=false,ProbeFallLogged=false,ProbeBounceLogged=false;
    double ProbeAge=0,ProbePrevV=0;
    struct FChime {double Phase=0,Hz=500,Gain=.1,Pan=0,Decay=.12,Bite=0;};
    TArray<FChime> Chimes; TArray<int16> CoinMix; TArray<double> CaptureTimes; double CameraTop=0.,CameraTravelVelocity=0.,FilteredSpeed=0.,CamChase=0.,ChaseVelocity=0.;bool BayAcquired=false;
    FVector EyeVelocity=FVector::ZeroVector,FocusVelocity=FVector::ZeroVector;
    uint32 DiskSeen=0; FString CameraTrace; double ReleaseClock=0; double AudioLast[BogRunnerCount]={}; int64 AudioSamples=0;
    UPROPERTY() TObjectPtr<class USoundWaveProcedural> CoinStream;
    UPROPERTY() TObjectPtr<class UAudioComponent> CoinSpeaker;
    void CoinSound(double Hz,double Gain,double Pan,double Decay);void CoinMixTick();
    void StartProbe();
    void SampleProbe(double Dt);
    void CaptureFrame(int32 Width,int32 Height,const TArray<FColor>& Pixels);
    void UpdateCamera(float Dt);
    bool IsInCameraShot(const FVector& Point) const;
    void UpdateInput(APlayerController& PC,float Dt);
    void UpdateVideo();
    void UpdatePhysics(float Dt);
    void CountPasses();
    void BuildReady(bool bNewSeed);
    void StartCountdown(bool bTest);
    void Release();
    void ResolveResults();
    bool Place(int32 At, EBogProp Kind, int32 Angle=0);
    void ApplyScenario(int32 Layout);
    void ApplyTo(int32 Target);
    void PushEvent(FString Title,FString Detail,FLinearColor Color);
    void SetStatus(const FString& Text,bool bValid=true);
};

UCLASS()
class APachinkoHUD final : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    void DrawItemMode(const APachinkoGameMode& Mode,APlayerController& PC);
    void DrawSpringPortalCourse(const ASpringPortalCourse& Course,APlayerController& PC);
    void DrawSpringPortalWind(const ASpringPortalCourse& Course,APlayerController& PC,float Scale);
    UPROPERTY(Transient) TObjectPtr<class UFont> WorkshopCanvasFont;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> FateIllustrations;
    bool FateArtRequested[BogRogueCardCount+1]={};
    UTexture2D* FateIllustration(int32 CardId);
};
