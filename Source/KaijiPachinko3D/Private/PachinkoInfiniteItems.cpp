#include "BogWorkshopSkin.h"
#include "PachinkoGameMode.h"

#include "BogEnduranceCourse.h"
#include "CanvasItem.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"
#include "SBogMarbleWorkshop.h"

namespace
{
constexpr double Unit=.49;
constexpr double WindStrengthMultiplier=2.36;
constexpr double SpringBonusSpeed=540.*Unit;
constexpr double BombStrengthMultiplier=1.25;
const FName PigHeadTag(TEXT("InfinitePigHead"));
const FName PigShellTag(TEXT("InfinitePigShell"));
void DestroyCageVisual(FBogItemBall& State)
{
    if(auto* Visual=State.CageVisual.Get()) Visual->Destroy();
    State.CageVisual.Reset();
}
constexpr ECollisionChannel MarbleChannel=ECC_GameTraceChannel1;
const FLinearColor GroupColors[]={{.22f,.72f,.96f},{1.f,.40f,.32f},{.36f,.91f,.62f},{.90f,.52f,.86f}};
const FLinearColor Gold(1.f,.76f,.35f);
const TCHAR* GroupNames[]={TEXT("常驻"),TEXT("减益"),TEXT("增益"),TEXT("糖果")};
const FBogItemDef Catalog[]={
    {EBogItemGroup::Fixed,TEXT("弹簧柱"),TEXT("碰撞时额外弹开弹珠"),TEXT("Spring"),1,22,0,true},
    {EBogItemGroup::Fixed,TEXT("圆柱"),TEXT("圆形实体障碍"),TEXT("Disc"),1,20,0,true},
    {EBogItemGroup::Fixed,TEXT("三角块"),TEXT("斜边导向，可旋转"),TEXT("Triangle"),1,26,15,true},
    {EBogItemGroup::Fixed,TEXT("方块"),TEXT("方形实体障碍，可旋转"),TEXT("Box"),1,26,15,true},
    {EBogItemGroup::Fixed,TEXT("挡板"),TEXT("长条导流障碍，可旋转"),TEXT("Bar"),1,48,15,true},
    {EBogItemGroup::Fixed,TEXT("吹风"),TEXT("风区内持续施力，重球受影响较小"),TEXT("Wind"),2,44,45},
    {EBogItemGroup::Bad,TEXT("困笼"),TEXT("定身 1.35 秒，前 1 秒避开弹珠碰撞"),TEXT("Cage"),2,20},
    {EBogItemGroup::Bad,TEXT("炸弹"),TEXT("向外推开 130 范围内的弹珠"),TEXT("Bomb"),2,18},
    {EBogItemGroup::Bad,TEXT("减速胶"),TEXT("直击减速 80%，并留下减速区"),TEXT("Glue"),3,20},
    {EBogItemGroup::Bad,TEXT("引力区"),TEXT("定身 0.5 秒，吸引周围弹珠 3 秒"),TEXT("Well"),3,20},
    {EBogItemGroup::Bad,TEXT("变猪符"),TEXT("4.5 秒内禁用技能，技巧降至 65%"),TEXT("Pig"),3,20},
    {EBogItemGroup::Bad,TEXT("香蕉皮"),TEXT("先加速再限速，走位混乱 3 秒"),TEXT("Banana"),2,18},
    {EBogItemGroup::Bad,TEXT("膨胀符"),TEXT("体型增加、减速，可叠 3 层"),TEXT("Puff"),3,18},
    {EBogItemGroup::Good,TEXT("喷射糖"),TEXT("短延迟后冲刺，推进强化 1.5 秒"),TEXT("Jet"),2,18},
    {EBogItemGroup::Good,TEXT("护身泡泡"),TEXT("3 秒内抵消一次直接触发的减益"),TEXT("Bubble"),3,18},
    {EBogItemGroup::Good,TEXT("能量电池"),TEXT("主技能当前冷却减半，或缩短下次冷却"),TEXT("Battery"),2,18},
    {EBogItemGroup::Good,TEXT("强击药水"),TEXT("7 秒内增加 50% 撞击推力"),TEXT("Power"),2,18},
    {EBogItemGroup::Good,TEXT("超级肘击"),TEXT("冲向领先对手，命中重创并推开周围弹珠"),TEXT("Smash"),3,20},
    {EBogItemGroup::Good,TEXT("坠机"),TEXT("追上领先对手后跳砸，范围内弹珠被弹起"),TEXT("Crash"),3,20},
    {EBogItemGroup::Candy,TEXT("属性糖果"),TEXT("拾取者选定属性本局 +1 或 -1"),TEXT("Candy"),1,14},
    {EBogItemGroup::Bad,TEXT("折向片"),TEXT("横向速度瞬间反转，下落速度保持"),TEXT("Flip"),2,18}
};
static_assert(UE_ARRAY_COUNT(Catalog)==int32(EBogItem::Count));
TConstArrayView<EBogItem> ItemsInGroup(int32 Group)
{
    static const auto Groups=[]
    {
        TArray<TArray<EBogItem>> Result;
        Result.SetNum(UE_ARRAY_COUNT(GroupNames));
        for(int32 I=0;I<int32(EBogItem::Count);++I)
            Result[int32(Catalog[I].Group)].Add(EBogItem(I));
        return Result;
    }();
    return Groups[Group];
}
const TCHAR* CandyNames[]={TEXT("体重"),TEXT("弹性"),TEXT("顺滑"),TEXT("加速"),TEXT("转向"),
    TEXT("极速"),TEXT("操控"),TEXT("冲撞"),TEXT("弹跳"),TEXT("适应"),TEXT("定力")};
const TCHAR* SkillNames[]={TEXT("喷射"),TEXT("跃升"),TEXT("定向")};
const TCHAR* PerkNames[]={TEXT("无"),TEXT("反射"),TEXT("韧性"),TEXT("抗压")};
constexpr double SkillCooldown[]={6.,8.,5.};

FVector Along(FVector2D Axis)
{
    return (APachinkoMachine::Board(Axis.X,Axis.Y)-APachinkoMachine::Board(0.,0.))/Unit;
}

FVector2D MapXY(const FVector& World)
{
    const FVector Map=APachinkoMachine::Coordinate(World);
    return {Map.X,Map.Y};
}

struct FItemPiece
{
    FVector2D Center, Axis;
    double HalfLength, Radius;
};

TArray<FItemPiece,TInlineAllocator<4>> SolidPieces(const FBogItemPlacement& Item)
{
    TArray<FItemPiece,TInlineAllocator<4>> Pieces;
    if(!BogItem(Item.Kind).IsSolid()) return Pieces;
    if(Item.Kind==EBogItem::Spring || Item.Kind==EBogItem::Disc)
    {
        Pieces.Add({Item.Map,{1.,0.},0.,BogItem(Item.Kind).Radius});
        return Pieces;
    }
    if(Item.Kind==EBogItem::Bar)
    {
        Pieces.Add({Item.Map,BogItemAngleAxis(Item.Angle),46.,5.});
        return Pieces;
    }
    const int32 Sides=Item.Kind==EBogItem::Triangle?3:4;
    const double Start=Item.Angle+(Sides==3?-90.:45.);
    for(int32 Side=0;Side<Sides;++Side)
    {
        const auto A=Item.Map+26.*BogItemAngleAxis(Start+360.*Side/Sides);
        const auto B=Item.Map+26.*BogItemAngleAxis(Start+360.*(Side+1)/Sides);
        Pieces.Add({(A+B)*.5,(B-A).GetSafeNormal(),(B-A).Size()*.5,4.});
    }
    return Pieces;
}

struct FItemPanel
{
    float Scale,X,Y,W;
    FItemPanel(float Width,float Height)
    {
        Scale=FMath::Clamp(FMath::Min(Height/810.f,Width/900.f),.48f,1.32f);
        W=270*Scale;
        X=Width-W-14*Scale;
        Y=16*Scale;
    }
    FBox2D Box(float Left,float Top,float Width,float Height) const
    {
        return {{X+Left*Scale,Y+Top*Scale},{X+(Left+Width)*Scale,Y+(Top+Height)*Scale}};
    }
    FBox2D Tab(int32 Index) const { return Box(8+64*Index,80,62,34); }
    FBox2D Row(int32 Index,int32 Count) const
    {
        const float Step=FMath::Min(37.f,259.f/Count);
        return Box(8,121+Step*Index,254,Step-3.f);
    }
    FBox2D Option(int32 Index) const { return Box(8+85*Index,411,82,31); }
    FBox2D Skill(int32 Index) const { return Box(8+127*Index,450,124,31); }
    FBox2D Perk() const { return Box(8,487,137,28); }
    FBox2D Star(int32 Index) const { return Box(149+81*Index,487,32,28); }
};

int32 PerkFor(const FBogInfiniteItems& Items,int32 Runner)
{
    if(!Items.bEnabled) return 0;
    return Runner==Items.Owner?Items.Perk:(Runner+1)%4;
}

double AttrFactor(const FBogItemBall& Ball,EBogCandy Attr,double Now)
{
    const int32 I=int32(Attr);
    const double Delta=Ball.Attr[I]-6.;
    const double Pig=I>=int32(EBogCandy::Accel) && Ball.Pig>Now?.65:1.;
    return FMath::Max(.25,(1.+.08*Delta)*Pig);
}

bool CrossesPickup(FVector2D From,FVector2D To,FVector2D Center,double Radius,double& Time)
{
    // A swept circle catches pickups between Chaos frames. Earliest entry wins.
    const FVector2D Offset=From-Center, Step=To-From;
    const double C=Offset.SizeSquared()-Radius*Radius;
    if(C<=0.) { Time=0.;return true; }
    const double A=Step.SizeSquared(), B=FVector2D::DotProduct(Offset,Step);
    const double D=B*B-A*C;
    if(A<UE_SMALL_NUMBER || B>=0. || D<0.) return false;
    Time=(-B-FMath::Sqrt(D))/A;
    return Time>=0. && Time<=1.;
}
}

const FBogItemDef& BogItem(EBogItem Kind) { return Catalog[int32(Kind)]; }
const TCHAR* BogCandyName(EBogCandy Attr) { return CandyNames[int32(Attr)]; }
const TCHAR* BogItemSkillName(EBogItemSkill Skill) { return SkillNames[int32(Skill)]; }

void APachinkoGameMode::SetInfiniteItems(bool bEnabled)
{
    if(Items.bEnabled==bEnabled) return;
    ResetItemRound(false);
    Items.bEnabled=bEnabled;
    for(int32 I=0;I<Props.Num();++I)
        Machine->SetProp(I,bEnabled?EBogProp::Empty:Props[I].Kind,bEnabled?0:Props[I].Angle);
    BuildReady(false);
    if(bEnabled) ResetItemRound(false);
}

void APachinkoGameMode::ResetItemRound(bool bAdvance)
{
    if(!Items.bSettled) Items.Points+=Items.Paid();
    if(bAdvance && Items.bSettled) ++Items.Round;
    for(const auto& Placed:Items.Placements)
        if(auto* Actor=Placed.Actor.Get()) Actor->Destroy();
    Items.Placements.Reset();
    Items.Zones.Reset();
    Items.Stars.Reset();
    Items.Balls.Reset();
    Items.RawCost=Items.CandyCount=Items.StarsWon=0;
    Items.Owner=INDEX_NONE;
    Items.bSettled=Items.bPreview=false;
    Items.PrepUntil=Clock+120.;
    if(Items.bEnabled) SetStatus(TEXT("选道具后点击赛道。右键已放道具可撤回。"));
}

FVector APachinkoGameMode::ItemWorld(const FVector2D& Map,double Depth) const
{
    return Machine->RacePoint(Map.X,Map.Y,Depth);
}

double APachinkoGameMode::ItemDepth(const FVector2D& Map) const
{
    if(Map.Y>=Machine->CrownFinishStart() || Map.Y<Machine->Boundary(6)) return 9.6;
    if(Map.Y<Machine->CrownRunoutStart()) return 26.;
    const double T=FMath::Clamp((Map.Y-Machine->CrownRunoutStart()-880.)/180.,0.,1.);
    return FMath::Lerp(26.,9.6,T);
}

bool APachinkoGameMode::ValidItemSpot(const FBogItemPlacement& Item,FString& Error,bool bCheckPassage) const
{
    const auto& Def=BogItem(Item.Kind);
    if(!FMath::IsFinite(Item.Map.X) || !FMath::IsFinite(Item.Map.Y) ||
       Item.Map.X<24. || Item.Map.X>576. || Item.Map.Y<230. || Item.Map.Y>Machine->GoalDistance()-90.)
    {
        Error=TEXT("请选择起点与终点保护区之间的赛道位置");
        return false;
    }
    if(FinaleSpringPortalCourse && Item.Map.Y>=LongRun::SpringPortalSection && Item.Map.Y<LongRun::FinishApron)
    {
        Error=TEXT("传送槽是固定机关，请在它上游布置道具");
        return false;
    }
    const double VisualRadius=Item.Kind==EBogItem::Wind?Machine->PlacedWindFanHalfSize():Def.Radius*Unit*.95;
    if(!Machine->ClearsCourseWalls(Item.Map,Item.Map,VisualRadius+3.))
    {
        Error=TEXT("道具需要放在赛道的开放区域");
        return false;
    }
    for(const auto& Old:Items.Placements)
    {
        if(FVector2D::DistSquared(Old.Map,Item.Map)<FMath::Square(BogItem(Old.Kind).Radius+Def.Radius+4.))
        {
            Error=TEXT("与已放道具重叠");
            return false;
        }
    }
    if(!Def.IsSolid()) return true;

    FCollisionQueryParams Query(SCENE_QUERY_STAT(ItemClearance),false);
    for(const auto& Ball:Balls) if(IsValid(Ball.Body)) Query.AddIgnoredActor(Ball.Body->GetOwner());
    for(const auto& P:SolidPieces(Item))
    {
        const FVector Center=ItemWorld(P.Center,Item.Depth);
        const FQuat Q=FRotationMatrix::MakeFromXZ(Along(P.Axis),Machine->BoardNormal()).ToQuat();
        const double Margin=(P.Radius+38.)*Unit;
        const FCollisionShape Shape=FCollisionShape::MakeBox(FVector(P.HalfLength*Unit+Margin,Margin,1.5));
        if(GetWorld()->OverlapBlockingTestByChannel(Center,Q,MarbleChannel,Shape,Query))
        {
            Error=TEXT("实体障碍需与地形及其他实体留出 38 的净距");
            return false;
        }
    }
    if(bCheckPassage && !ItemPassageOpen(Item))
    {
        Error=TEXT("实体障碍会切断这一段可通行路线");
        return false;
    }
    return true;
}

void APachinkoGameMode::ItemBuildInput(APlayerController& PC)
{
    const auto Press=[&](const FKey& Key){return PC.WasInputKeyJustPressed(Key);};
    const auto Choose=[&](EBogItem Kind)
    {
        Items.Tool=Kind;
        Items.Group=int32(BogItem(Items.Tool).Group);
        Items.Angle=0;
    };
    constexpr int32 Count=int32(EBogItem::Count);
    if(Press(EKeys::PageUp)) Choose(EBogItem((int32(Items.Tool)+Count-1)%Count));
    if(Press(EKeys::PageDown)) Choose(EBogItem((int32(Items.Tool)+1)%Count));
    const int32 Step=BogItem(Items.Tool).AngleStep;
    if(Step && Press(EKeys::Q)) Items.Angle=(Items.Angle+360-Step)%360;
    if(Step && Press(EKeys::E)) Items.Angle=(Items.Angle+Step)%360;
    const auto ChangeAttr=[&](int32 Direction)
    {
        constexpr int32 N=int32(EBogCandy::Count);
        Items.Attr=EBogCandy((int32(Items.Attr)+N+Direction)%N);
    };
    if(Items.Tool==EBogItem::Candy)
    {
        if(Press(EKeys::LeftBracket)) ChangeAttr(-1);
        if(Press(EKeys::RightBracket)) ChangeAttr(1);
        if(Press(EKeys::F)) Items.Sign=-Items.Sign;
    }
    if(Press(EKeys::Enter) || Press(EKeys::SpaceBar))
    {
        StartCountdown(false);
        return;
    }

    int32 W=0,H=0;float X=0,Y=0;
    PC.GetViewportSize(W,H);
    Items.bPreview=false;
    if(W<=0 || H<=0 || !PC.GetMousePosition(X,Y)) return;
    const FItemPanel Panel(W,H);
    const FVector2D Cursor(X,Y);
    const bool bPick=Press(EKeys::LeftMouseButton), bWithdraw=Press(EKeys::RightMouseButton) || Press(EKeys::Delete);
    if(Panel.Box(0,0,270,569).IsInsideOrOn(Cursor))
    {
        if(!bPick) return;
        for(int32 Group=0;Group<4;++Group)
            if(Panel.Tab(Group).IsInsideOrOn(Cursor)) { Choose(ItemsInGroup(Group)[0]);return; }
        const auto Tools=ItemsInGroup(Items.Group);
        for(int32 Row=0;Row<Tools.Num();++Row)
            if(Panel.Row(Row,Tools.Num()).IsInsideOrOn(Cursor)) { Choose(Tools[Row]);return; }

        if(Panel.Option(0).IsInsideOrOn(Cursor))
        {
            if(Items.Tool==EBogItem::Candy) ChangeAttr(-1);
            else if(Step) Items.Angle=(Items.Angle+360-Step)%360;
        }
        if(Panel.Option(1).IsInsideOrOn(Cursor) && Items.Tool==EBogItem::Candy) Items.Sign=-Items.Sign;
        if(Panel.Option(2).IsInsideOrOn(Cursor))
        {
            if(Items.Tool==EBogItem::Candy) ChangeAttr(1);
            else if(Step) Items.Angle=(Items.Angle+Step)%360;
        }
        for(int32 I=0;I<2;++I) if(Panel.Skill(I).IsInsideOrOn(Cursor))
        {
            do Items.Equipped[I]=EBogItemSkill((int32(Items.Equipped[I])+1)%int32(EBogItemSkill::Count));
            while(Items.Equipped[I]==Items.Equipped[1-I]);
        }
        if(Panel.Perk().IsInsideOrOn(Cursor)) Items.Perk=(Items.Perk+1)%4;
        if(Panel.Star(0).IsInsideOrOn(Cursor)) Items.StarCount=FMath::Max(1,Items.StarCount-1);
        if(Panel.Star(1).IsInsideOrOn(Cursor)) Items.StarCount=FMath::Min(6,Items.StarCount+1);
        if(Panel.Box(8,522,254,40).IsInsideOrOn(Cursor)) StartCountdown(false);
        return;
    }
    if(Cursor.Y>H-52*Panel.Scale) return;
    for(int32 I=Items.Placements.Num()-1;I>=0;--I)
    {
        const auto& Placed=Items.Placements[I];
        FVector2D Marker;
        if(PC.ProjectWorldLocationToScreen(ItemWorld(Placed.Map,Placed.Depth),Marker) &&
           FVector2D::DistSquared(Marker,Cursor)<FMath::Square(FMath::Max(12.,18.*Panel.Scale)))
        {
            if(bWithdraw || bPick) WithdrawItem(I);
            return;
        }
    }
    FVector Origin,Ray;
    if(!PC.DeprojectScreenPositionToWorld(X,Y,Origin,Ray)) return;
    const double WithNormal=Ray.Dot(Machine->BoardNormal());
    if(FMath::Abs(WithNormal)<.02) return;
    const double OriginDepth=Machine->Coordinate(Origin).Z;
    double Depth=9.6;
    FVector2D Map;
    for(int32 I=0;I<3;++I)
    {
        const double Distance=(Depth-OriginDepth)/WithNormal;
        if(Distance<=0.) return;
        Map=MapXY(Origin+Ray*Distance);
        Depth=ItemDepth(Map);
    }
    if(Map.X<0. || Map.X>600. || Map.Y<65. || Map.Y>Machine->GoalDistance()+90.) return;
    FBogItemPlacement Item;
    Item.Kind=Items.Tool;Item.Map=Map;Item.Depth=Depth;
    Item.Angle=Items.Angle;Item.Attr=Items.Attr;Item.Sign=Items.Sign;
    FString Error;
    Items.bPreview=true;
    Items.Preview=Map;Items.PreviewDepth=Depth;
    Items.bPreviewValid=Items.Cost(Item.Kind)<=Items.Points &&
        (Item.Kind!=EBogItem::Candy || Items.CandyCount<3) && ValidItemSpot(Item,Error,false);
    if(bPick) PlaceItem(Item);
}

void APachinkoGameMode::BuildCoursePickups()
{
    FRandomStream Picker(ActiveSeed^0x24C1A843);
    TArray<FBogItemPlacement> Required;
    for(int32 I=0;I<int32(EBogItem::Count);++I)
    {
        if(Catalog[I].Group==EBogItemGroup::Fixed) continue;

        const int32 Variants=Catalog[I].Group==EBogItemGroup::Candy?int32(EBogCandy::Count):1;
        for(int32 Attr=0;Attr<Variants;++Attr)
        {
            auto& Item=Required.AddDefaulted_GetRef();
            Item.Kind=EBogItem(I);
            Item.Attr=EBogCandy(Attr);
            Item.Sign=Picker.RandRange(0,1)==0?-1:1;
        }
    }
    for(int32 I=Required.Num()-1;I>0;--I)
        Required.Swap(I,Picker.RandRange(0,I));

    constexpr int32 BandsPerAct=6;
    constexpr int32 Acts=UE_ARRAY_COUNT(LongRun::Names);
    const FQuat BoardPlane=FRotationMatrix::MakeFromXZ(Machine->BoardNormal(),-Along({0.,1.})).ToQuat();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(CoursePickupClearance),false);
    int32 Covered=0,PerAct[Acts]={};
    for(int32 Band=0;Band<BandsPerAct;++Band)
    {
        for(int32 Act=0;Act<Acts;++Act)
        {
            // The last act starts with enclosed discs and the runout. Place its pickups on the open switchbacks.
            const double Start=Act==Acts-1?LongRun::FinishCourse:FMath::Max(230.,LongRun::Bounds[Act]);
            const double End=Act==Acts-1?LongRun::SpringPortalSection:LongRun::Bounds[Act+1];
            const double Span=(End-Start)/BandsPerAct;
            FBogItemPlacement Item=Required[Covered<Required.Num()?Covered:Picker.RandRange(0,Required.Num()-1)];
            const auto& Def=BogItem(Item.Kind);
            const double Clearance=Def.Radius*Unit+3.;
            const FCollisionShape Shape=FCollisionShape::MakeBox(FVector(1.5,Clearance,Clearance));
            for(int32 Attempt=0;Attempt<72;++Attempt)
            {
                Item.Map={Picker.FRandRange(65.,535.),Start+(Band+Picker.FRandRange(.10,.90))*Span};
                Item.Depth=ItemDepth(Item.Map);
                FString Error;
                if(Machine->HasNearbyPropSocket(Item.Map,Clearance+17.) || !ValidItemSpot(Item,Error,false) ||
                    !Machine->HasOpenPickupApproach(Item.Map) ||
                    GetWorld()->OverlapBlockingTestByChannel(ItemWorld(Item.Map,Item.Depth),BoardPlane,MarbleChannel,Shape,Query))
                    continue;

                Item.Actor=SpawnPlacedItem(Item);
                if(!Item.Actor.IsValid()) continue;
                Items.Placements.Add(Item);
                ++PerAct[Act];
                Covered=FMath::Min(Covered+1,Required.Num());
                UE_LOG(LogTemp,Verbose,TEXT("COURSE PICKUP seed=%d act=%d kind=%s attr=%d sign=%+d x=%.1f y=%.1f"),
                    ActiveSeed,Act+1,Def.Model,int32(Item.Attr),Item.Sign,Item.Map.X,Item.Map.Y);
                break;
            }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("COURSE PICKUPS seed=%d props=%d coverage=%d/%d acts=%d,%d,%d,%d,%d,%d,%d"),
        ActiveSeed,Items.Placements.Num(),Covered,Required.Num(),PerAct[0],PerAct[1],PerAct[2],PerAct[3],PerAct[4],PerAct[5],PerAct[6]);
    for(int32 I=Covered;I<Required.Num();++I)
        UE_LOG(LogTemp,Error,TEXT("COURSE PICKUP MISSING seed=%d kind=%s attr=%d"),
            ActiveSeed,BogItem(Required[I].Kind).Model,int32(Required[I].Attr));
}

void APachinkoGameMode::StartItemRace()
{
    Items.Owner=Items.bEnabled?Selected:INDEX_NONE;
    Items.Balls.SetNum(Balls.Num());
    for(int32 I=0;I<Balls.Num();++I)
    {
        auto& A=Items.Balls[I];
        const auto& Stats=Machine->RunnerStats(I);
        for(int32& Value:A.Attr) Value=6;
        A.Attr[int32(EBogCandy::Weight)]=Stats.Get(FBogMarbleStats::Weight);
        A.Attr[int32(EBogCandy::Bounce)]=Stats.Get(FBogMarbleStats::Bounce);
        A.Attr[int32(EBogCandy::Slick)]=Stats.Get(FBogMarbleStats::Slick);
        A.Attr[int32(EBogCandy::Accel)]=Stats.Get(FBogMarbleStats::Accel);
        A.Attr[int32(EBogCandy::Turn)]=Stats.Get(FBogMarbleStats::Turn);
        A.Attr[int32(EBogCandy::Top)]=Stats.Get(FBogMarbleStats::Top);
        A.Attr[int32(EBogCandy::Adapt)]=Stats.Get(FBogMarbleStats::Adapt);
        A.SkillReady[0]=3.+.32*I;
        A.SkillReady[1]=4.+.22*I;
        A.LastSize=Stats.Get(FBogMarbleStats::Size);
        for(double& Last:Items.LastPairContact[I]) Last=-10.;
    }
    if(!Items.bEnabled) return;

    FCollisionQueryParams Query(SCENE_QUERY_STAT(ItemStarSpot),false);
    for(const auto& Ball:Balls) if(IsValid(Ball.Body)) Query.AddIgnoredActor(Ball.Body->GetOwner());
    const auto Open=[&](const FVector2D& Map)
    {
        return Map.X>=24. && Map.X<=576. &&
            !GetWorld()->OverlapBlockingTestByChannel(ItemWorld(Map,ItemDepth(Map)),FQuat::Identity,
                MarbleChannel,FCollisionShape::MakeSphere(9.),Query);
    };
    const double Length=(Machine->GoalDistance()-320.)/Items.StarCount;
    for(int32 Segment=0;Segment<Items.StarCount;++Segment)
    {
        const double Begin=230.+Segment*Length, End=Begin+Length;
        FVector2D Best=FVector2D::ZeroVector;
        int32 MaxVotes=-1;
        for(const auto& Route:Items.Routes) for(const auto& Map:Route)
        {
            if(Map.Y<Begin || Map.Y>=End || !Open(Map)) continue;
            int32 Votes=0;
            for(const auto& Other:Items.Routes)
                Votes+=Other.ContainsByPredicate([&](const auto& P){return FVector2D::DistSquared(Map,P)<FMath::Square(90.);});
            if(Votes>MaxVotes) { Best=Map;MaxVotes=Votes; }
        }
        if(MaxVotes<0)
        {
            constexpr double Lanes[]={300.,230.,370.,157.,443.,85.,515.};
            for(double Offset:{.5,.4,.6,.3,.7,.2,.8,.1,.9})
            {
                for(double Lane:Lanes)
                {
                    const FVector2D Sample(Lane,Begin+Length*Offset);
                    if(Open(Sample)) { Best=Sample;MaxVotes=0;break; }
                }
                if(MaxVotes>=0) break;
            }
        }
        if(MaxVotes>=0) Items.Stars.Add({Best,ItemDepth(Best)});
    }
    for(auto& Route:Items.Routes) Route.Reset();
    UE_LOG(LogTemp,Display,TEXT("INFINITE START round=%d points=%d free=%d placed=%d stars=%d"),
        Items.Round,Items.Points,Items.FreeLeft(),Items.Placements.Num(),Items.Stars.Num());
}

void APachinkoGameMode::SettleItemRace()
{
    if(Items.bSettled) return;
    Items.bSettled=true;
    for(int32 I=0;I<Items.Balls.Num();++I)
    {
        auto& State=Items.Balls[I];
        DestroyCageVisual(State);
        if(State.Pig<=0.) continue;
        State.Pig=0.;
        if(IsValid(Balls[I].Body)) UpdateItemBody(I);
    }
    if(!Items.bEnabled) return;

    Items.Points+=Items.StarsWon*5;
    SetStatus(FString::Printf(TEXT("星星奖励 +%d 分 · 当前积分 %d"),Items.StarsWon*5,Items.Points));
    UE_LOG(LogTemp,Display,TEXT("INFINITE RESULT round=%d spent=%d stars=%d points=%d"),
        Items.Round,Items.Paid(),Items.StarsWon,Items.Points);
}

int32 APachinkoGameMode::ItemTarget(int32 Runner,bool bBehind) const
{
    const FVector Own=Balls[Runner].Body->GetComponentLocation();
    const double OwnY=Machine->Coordinate(Own).Y;
    int32 Best=INDEX_NONE;double Cost=TNumericLimits<double>::Max();
    for(int32 I=0;I<Balls.Num();++I)
    {
        if(I==Runner || !RogueAlive(I)) continue;
        const auto P=Balls[I].Body->GetComponentLocation();
        const double Y=Machine->Coordinate(P).Y;
        if(bBehind && (Y>=OwnY || Items.Balls[I].Cage>RaceTime)) continue;
        const double Next=bBehind?FVector::DistSquared(Own,P):-Y;
        if(Next<Cost) { Best=I;Cost=Next; }
    }
    return Best;
}

void APachinkoGameMode::CueItem(int32 Runner,EBogItem Kind,const TCHAR* Detail)
{
    const auto Color=GroupColors[int32(BogItem(Kind).Group)];
    PushEvent(FString::Printf(TEXT("%s · %s"),Runners[Runner].ShortLabel(),BogItem(Kind).Name),Detail,Color);
    if(Kind!=EBogItem::Well && Kind!=EBogItem::Pig && Kind!=EBogItem::Bomb && Kind!=EBogItem::Smash && Kind!=EBogItem::Flip)
    {
        const EBogCue Cue=Kind==EBogItem::Spring?EBogCue::Spring:
            (BogItem(Kind).Group==EBogItemGroup::Bad?EBogCue::Glue:EBogCue::Jet);
        FeedbackCue(Cue,Balls[Runner].Body->GetComponentLocation(),Color,Runner);
    }
    UE_LOG(LogTemp,Display,TEXT("INFINITE ITEM kind=%d ball=%d t=%.3f result=%s"),int32(Kind),Runner,RaceTime,Detail);
}

bool APachinkoGameMode::CastItemSkill(int32 Runner,int32 SkillSlot)
{
    if(!RogueAlive(Runner) || IsInFinaleSpringPortal(Runner)) return false;
    auto& S=Items.Balls[Runner];
    if(S.SkillReady[SkillSlot]>RaceTime || S.Pig>RaceTime || S.Cage>RaceTime ||
       S.CrashUntil>RaceTime || S.CrashJump>=0.) return false;
    const EBogItemSkill Equipped=Runner==Items.Owner?Items.Equipped[SkillSlot]:EBogItemSkill(SkillSlot);
    auto& B=*Balls[Runner].Body;
    const auto Down=Along({0.,1.}), Right=Along({1.,0.}).GetSafeNormal();
    if(Equipped==EBogItemSkill::Boost)
    {
        B.AddImpulse(Down*87.*AttrFactor(S,EBogCandy::Accel,RaceTime),NAME_None,true);
    }
    else if(Equipped==EBogItemSkill::Jump)
    {
        B.AddImpulse(-Down*98.*AttrFactor(S,EBogCandy::Spring,RaceTime),NAME_None,true);
    }
    else
    {
        const FVector V=B.GetPhysicsLinearVelocity();
        B.SetPhysicsLinearVelocity(V-Right*V.Dot(Right)*.78);
        B.AddImpulse(Down*45.,NAME_None,true);
    }
    S.SkillReady[SkillSlot]=RaceTime+SkillCooldown[int32(Equipped)]*(S.bNextCooldown?.6:1.);
    S.bNextCooldown=false;
    FeedbackCue(EBogCue::Jet,B.GetComponentLocation(),GroupColors[2],Runner);
    return true;
}

void APachinkoGameMode::ItemRaceInput(APlayerController& PC)
{
    if(PC.WasInputKeyJustPressed(EKeys::SpaceBar)) CastItemSkill(Items.Owner,0);
    if(PC.WasInputKeyJustPressed(EKeys::F)) CastItemSkill(Items.Owner,1);
}

static bool UpdatePigMarbleVisual(FPachinkoRaceBall& Ball,APachinkoMachine& Machine,bool bPig)
{
    auto* Actor=Ball.Body->GetOwner();
    auto* PigHead=Actor->FindComponentByTag<UProceduralMeshComponent>(PigHeadTag);
    auto* Shell=Actor->FindComponentByTag<UStaticMeshComponent>(PigShellTag);
    if(bPig && !PigHead)
    {
        PigHead=Machine.AttachTripoItemModel(*Actor,*Ball.Body,TEXT("PigMarble"),1.,FQuat::Identity);
        if(PigHead)
        {
            PigHead->ComponentTags.Add(PigHeadTag);
            PigHead->SetVisibility(false);
        }
    }
    if(bPig && PigHead && !Shell && Ball.Skin && Ball.Skin->GetStaticMesh())
    {
        auto* Acrylic=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PachinkoMaterials/M_CrownRunoutPlastic.M_CrownRunoutPlastic"));
        auto* Material=Acrylic?Acrylic:Machine.GhostMaterial();
        if(Material)
        {
            Shell=NewObject<UStaticMeshComponent>(Actor);
            Actor->AddInstanceComponent(Shell);
            Shell->SetupAttachment(Ball.Body);
            Shell->SetStaticMesh(Ball.Skin->GetStaticMesh());
            Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Shell->SetGenerateOverlapEvents(false);
            Shell->SetCastShadow(false);
            Shell->SetVisibility(false);
            Shell->ComponentTags.Add(PigShellTag);
            if(auto* Finish=Shell->CreateDynamicMaterialInstance(0,Material))
            {
                Finish->SetVectorParameterValue(TEXT("Glaze"),FLinearColor(.39f,.65f,.79f));
                if(Acrylic) Finish->SetScalarParameterValue(TEXT("SurfaceOpacity"),.048f);
            }
            Shell->RegisterComponent();
        }
    }
    if(!PigHead || !Shell) return false;

    const double Radius=Ball.Sphere->GetScaledSphereRadius();
    const double MeshRadius=Shell->GetStaticMesh()->GetBounds().BoxExtent.X;
    Shell->SetWorldScale3D(FVector(Radius/MeshRadius));
    PigHead->SetWorldScale3D(FVector(Radius*.90));
    if(PigHead->IsVisible()==bPig) return false;
    if(bPig)
    {
        // Establish the pose on transformation, then inherit the physics body's rotation.
        const FVector Forward=Machine.BoardNormal()+Along({1.,0.})*.14;
        PigHead->SetWorldRotation(FRotationMatrix::MakeFromXZ(Forward,Along({0.,-1.})).ToQuat());
    }
    PigHead->SetVisibility(bPig);
    Shell->SetVisibility(bPig);
    if(Ball.Visual) Ball.Visual->SetVisibility(!bPig,true);
    return true;
}

void APachinkoGameMode::UpdateItemBody(int32 Runner)
{
    auto& Ball=Balls[Runner];
    auto& State=Items.Balls[Runner];
    const bool bPig=State.Pig>RaceTime;
    FBogMarbleStats Stats=Machine->RunnerStats(Runner);
    const auto Copy=[&](int32 Stat,EBogCandy Candy)
    {
        int32 Value=State.Attr[int32(Candy)];
        if(bPig && Stat>=FBogMarbleStats::Accel) Value=FMath::Max(1,FMath::RoundToInt(Value*.65));
        Stats.Points[Stat]=Value;
    };
    Copy(FBogMarbleStats::Weight,EBogCandy::Weight);Copy(FBogMarbleStats::Bounce,EBogCandy::Bounce);
    Copy(FBogMarbleStats::Slick,EBogCandy::Slick);Copy(FBogMarbleStats::Accel,EBogCandy::Accel);
    Copy(FBogMarbleStats::Turn,EBogCandy::Turn);Copy(FBogMarbleStats::Top,EBogCandy::Top);
    Copy(FBogMarbleStats::Adapt,EBogCandy::Adapt);
    Machine->SetRunnerStats(Runner,Stats);
    double Size=Stats.Get(FBogMarbleStats::Size);
    if(State.PuffLayers) Size=FMath::Max(Size,FMath::Min(30.,10.*FMath::Pow(1.5,State.PuffLayers)));
    const double Radius=(9.+Size*.75)*Unit;
    if(Size!=State.LastSize)
    {
        // Keep a sphere compatible with the 19.2 cm cabinet slot.
        Ball.Sphere->SetSphereRadius(FMath::Min(Radius,9.05),true);
        if(Ball.Visual) Ball.Visual->SetRelativeScale3D(FVector(Radius/Stats.Radius()));
        State.LastSize=Size;
    }
    if(UpdatePigMarbleVisual(Ball,*Machine,bPig))
        FeedbackCue(EBogCue::Pig,Ball.Body->GetComponentLocation(),FLinearColor(1.f,.38f,.61f),Runner);
    const double Mass=.6+Stats.Get(FBogMarbleStats::Weight)*.12+Size*.12;
    Ball.Body->SetMassOverrideInKg(NAME_None,Mass*(State.bPinned?50.:1.),true);
    auto* Material=NewObject<UPhysicalMaterial>(Ball.Body);
    Material->Restitution=Stats.Restitution();
    Material->Friction=Stats.Friction();
    Material->bOverrideRestitutionCombineMode=true;
    Material->RestitutionCombineMode=EFrictionCombineMode::Multiply;
    Ball.Body->SetPhysMaterialOverride(Material);
}

void APachinkoGameMode::ApplyItem(int32 Runner,const FBogItemPlacement& Item)
{
    auto& S=Items.Balls[Runner];auto& B=*Balls[Runner].Body;
    const double Now=RaceTime;
    const int32 Perk=PerkFor(Items,Runner);
    const double Resist=Perk==3?.7:1., Tough=Perk==2?.5:1.;
    const auto Cage=[&](double Duration,double Ghost)
    {
        if(S.Immune>Now) return false;
        S.Cage=FMath::Max(S.Cage,Now+Duration*Resist*Tough);
        S.Ghost=FMath::Max(S.Ghost,Now+Ghost);
        S.CagePoint=B.GetComponentLocation();
        S.CrashUntil=0.;S.CrashJump=-1.;
        S.bPinned=true;
        B.SetEnableGravity(false);
        B.SetPhysicsLinearVelocity(FVector::ZeroVector);
        B.SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        B.SetMassOverrideInKg(NAME_None,B.GetMass()*50.,true);
        return true;
    };
    switch(Item.Kind)
    {
    case EBogItem::Cage:
        if(Cage(1.35,1.))
        {
            if(auto* Visual=Item.Actor.Get())
            {
                DestroyCageVisual(S);
                S.CageVisual=Visual;
                Visual->SetActorLocation(S.CagePoint);
            }
        }
        break;
    case EBogItem::Bomb:
        FeedbackCue(EBogCue::Bomb,ItemWorld(Item.Map,ItemDepth(Item.Map)),FLinearColor(1.f,.24f,.05f),Runner);
        for(int32 I=0;I<Balls.Num();++I) if(RogueAlive(I) && Items.Balls[I].Cage<=Now)
        {
            auto& Other=*Balls[I].Body;
            const FVector2D D=MapXY(Other.GetComponentLocation())-Item.Map;
            const double Dist=D.Size();
            if(Dist>BogBombRadius+Balls[I].Sphere->GetScaledSphereRadius()/Unit) continue;
            const double Mass=FMath::Max(.8,double(Other.GetMass()));
            const double R=PerkFor(Items,I)==3?.7:1.;
            const double V=FMath::Min(1600.,1800.*(1.-.45*FMath::Min(1.,Dist/BogBombRadius))/Mass)*Unit*R*BombStrengthMultiplier;
            const FVector Push=Along(Dist>1.?D/Dist:FVector2D(0.,-1.))*V/
                AttrFactor(Items.Balls[I],EBogCandy::Anchor,Now);
            Other.SetPhysicsLinearVelocity(Other.GetPhysicsLinearVelocity()+Push);
        }
        break;
    case EBogItem::Glue:
        if(S.Immune<=Now)
        {
            S.Glue=FMath::Max(S.Glue,Now+2.*Resist*Tough);
            B.SetPhysicsLinearVelocity(B.GetPhysicsLinearVelocity()*.2);
        }
        Items.Zones.Add({EBogItem::Glue,Item.Map,Now+3.5,ItemDepth(Item.Map)});
        break;
    case EBogItem::Well:
    {
        const double Depth=ItemDepth(Item.Map);
        Cage(.5,0.);
        Items.Zones.Add({EBogItem::Well,Item.Map,Now+BogWellDuration,Depth,Runner});
        FeedbackCue(EBogCue::Well,ItemWorld(Item.Map,Depth),FLinearColor(.66f,.25f,1.f),Runner);
        break;
    }
    case EBogItem::Pig:
        if(S.Immune<=Now)
        {
            S.Pig=Now+4.5*Resist*Tough;
            UpdateItemBody(Runner);
        }
        break;
    case EBogItem::Banana:
        if(S.Immune<=Now)
        {
            S.Confuse=FMath::Max(S.Confuse,Now+3.*Resist*Tough);
            S.Banana=Now;S.BananaSpeed=0.;
        }
        break;
    case EBogItem::Puff:
        if(S.Immune<=Now && S.PuffLayers<3)
        {
            ++S.PuffLayers;
            S.Puff=Now+(4.5+(S.PuffLayers-1)*.5)*Resist;
            UpdateItemBody(Runner);
        }
        break;
    case EBogItem::Flip:
    {
        const FVector Right=Along({1.,0.}).GetSafeNormal();
        const FVector Velocity=B.GetPhysicsLinearVelocity();
        const double Lateral=Velocity.Dot(Right);
        B.SetPhysicsLinearVelocity(Velocity-Right*(2.*Lateral));
        FeedbackCue(EBogCue::Flip,B.GetComponentLocation(),FLinearColor(.35f,.81f,1.f),
            FMath::IsNearlyZero(Lateral)?0:(Lateral>0.?-1:1));
        break;
    }
    case EBogItem::Jet: S.JetAt=Now+.2;break;
    case EBogItem::Bubble: S.Bubble=Now+3.;break;
    case EBogItem::Battery:
        if(!Items.bEnabled) S.bBatteryBoost=true;
        if(S.SkillReady[0]-Now>.3) S.SkillReady[0]=Now+(S.SkillReady[0]-Now)*.5;
        else S.bNextCooldown=true;
        break;
    case EBogItem::Power: S.Power=Now+7.;break;
    case EBogItem::Smash: S.SmashAt=Now+.25;break;
    case EBogItem::Crash:
        if(S.CrashJump>=0.) B.SetEnableGravity(true);
        S.CrashUntil=Now+3.;S.CrashJump=-1.;
        break;
    case EBogItem::Candy:
    {
        int32& Value=S.Attr[int32(Item.Attr)];
        Value=FMath::Clamp(Value+Item.Sign,1,12);
        UpdateItemBody(Runner);
        break;
    }
    default: break;
    }
}

bool APachinkoGameMode::ItemPassageOpen(const FBogItemPlacement& Item) const
{
    // Compare the routes through the affected strip before/after the new solid.
    // Keep the existing 3D geometry and already-placed pieces in the baseline query.
    constexpr int32 W=47,H=23;
    constexpr double Step=12.;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ItemPassage),false);
    for(const auto& Ball:Balls) if(IsValid(Ball.Body)) Query.AddIgnoredActor(Ball.Body->GetOwner());
    const auto Pieces=SolidPieces(Item);
    struct FReach { bool bThrough=false, bNearItem=false; };
    const auto Reach=[&](const TBitArray<>& Blocked)
    {
        FReach Result;
        TArray<int32,TInlineAllocator<W*H>> Queue;
        TBitArray<> Seen(false,W*H);
        const auto Visit=[&](int32 X,int32 Y)
        {
            if(X<0 || X>=W || Y<0 || Y>=H) return;
            const int32 I=Y*W+X;
            if(!Blocked[I] && !Seen[I]) { Seen[I]=true;Queue.Add(I); }
        };
        for(int32 X=0;X<W;++X) Visit(X,0);
        for(int32 Head=0;Head<Queue.Num();++Head)
        {
            const int32 X=Queue[Head]%W,Y=Queue[Head]/W;
            Result.bThrough|=Y==H-1;
            const FVector2D P(24.+Step*X,Item.Map.Y+Step*(Y-H/2));
            Result.bNearItem|=FVector2D::DistSquared(P,Item.Map)<=FMath::Square(Step*1.5);
            if(Result.bNearItem && Result.bThrough) break;
            Visit(X-1,Y);Visit(X+1,Y);Visit(X,Y-1);Visit(X,Y+1);
        }
        return Result;
    };
    bool bReachable=false;
    for(const double Radius:{17.,15.,13.,11.})
    {
        TBitArray<> Base(false,W*H), After(false,W*H);
        for(int32 I=0;I<W*H;++I)
        {
            const FVector2D P(24.+Step*(I%W),Item.Map.Y+Step*(I/W-H/2));
            Base[I]=GetWorld()->OverlapBlockingTestByChannel(ItemWorld(P,ItemDepth(P)),FQuat::Identity,
                MarbleChannel,FCollisionShape::MakeSphere(Radius*Unit),Query);
            After[I]=Base[I];
            for(const auto& Part:Pieces)
            {
                const double Pos=FMath::Clamp(FVector2D::DotProduct(P-Part.Center,Part.Axis),-Part.HalfLength,Part.HalfLength);
                if(FVector2D::DistSquared(P,Part.Center+Part.Axis*Pos)<FMath::Square(Radius+Part.Radius)) After[I]=true;
            }
        }
        const FReach Baseline=Reach(Base);
        bReachable|=Baseline.bNearItem;
        if(Baseline.bThrough && !Reach(After).bThrough) return false;
        if(Baseline.bThrough && Baseline.bNearItem) return true;
    }
    return bReachable;
}

AActor* APachinkoGameMode::SpawnPlacedItem(const FBogItemPlacement& Item)
{
    AActor* Actor=GetWorld()->SpawnActor<AActor>();
    if(!Actor) return nullptr;
    auto* Root=NewObject<USceneComponent>(Actor);
    Actor->SetRootComponent(Root);
    Actor->AddInstanceComponent(Root);
    Root->RegisterComponent();
    Actor->SetActorLocation(ItemWorld(Item.Map,Item.Depth));
    const auto& Def=BogItem(Item.Kind);
    const FVector Direction=Along(BogItemAngleAxis(Item.Angle));
    const FVector Normal=Machine->BoardNormal();
    UProceduralMeshComponent* Visual=nullptr;
    if(Item.Kind==EBogItem::Wind)
    {
        const double HalfSize=Machine->PlacedWindFanHalfSize();
        const FBogWindField Field=Machine->BoardWind(Item.Map,Item.Angle,FMath::Max(1.6,Item.Depth-8.),HalfSize);
        const FQuat Mount=FRotationMatrix::MakeFromXZ(Field.Direction,Normal).ToQuat();
        // Keep the back of the enlarged housing clear of the playfield.
        Actor->SetActorLocation(ItemWorld(Item.Map,FMath::Max(Item.Depth,HalfSize+1.)));
        Machine->AttachBoardWindRange(*Actor,*Root,Field);
        Visual=Machine->AttachTripoItemModel(*Actor,*Root,TEXT("WindHousing"),HalfSize,Mount,TEXT("Wind"));
        if(auto* Rotor=Machine->AttachTripoItemModel(*Actor,*Root,TEXT("WindRotor"),HalfSize,Mount))
        {
            Rotor->ComponentTags.Add(TEXT("InfiniteWindRotor"));
            auto* Spin=NewObject<URotatingMovementComponent>(Actor);
            Actor->AddInstanceComponent(Spin);
            Spin->RotationRate=FRotator(0.,0.,660.);
            Spin->SetUpdatedComponent(Rotor);
            Spin->RegisterComponent();
        }
    }
    else
    {
        const FQuat Mount=FRotationMatrix::MakeFromXY(Normal,Direction).ToQuat();
        Visual=Machine->AttachTripoItemModel(*Actor,*Root,FName(Def.Model),Def.Radius*Unit*.95,Mount);
    }
    if(Visual) Actor->Tags.Add(TEXT("InfiniteItemModel"));
    for(const auto& P:SolidPieces(Item))
    {
        UPrimitiveComponent* Body=nullptr;
        const bool bRound=P.HalfLength==0.;
        if(bRound)
        {
            auto* Capsule=NewObject<UCapsuleComponent>(Actor);
            Capsule->SetCapsuleSize(P.Radius*Unit,12.+P.Radius*Unit);
            Body=Capsule;
        }
        else
        {
            auto* Box=NewObject<UBoxComponent>(Actor);
            Box->SetBoxExtent({(P.HalfLength+P.Radius)*Unit,P.Radius*Unit,11.});
            Body=Box;
        }
        const FQuat Rotation=FRotationMatrix::MakeFromXZ(Along(P.Axis),Machine->BoardNormal()).ToQuat();
        Body->SetupAttachment(Root);
        Actor->AddInstanceComponent(Body);
        Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Body->SetCollisionResponseToAllChannels(ECR_Ignore);
        Body->SetCollisionResponseToChannel(MarbleChannel,ECR_Block);
        Body->SetGenerateOverlapEvents(false);
        Body->ComponentTags.Add(Item.Kind==EBogItem::Spring?TEXT("InfiniteSpring"):TEXT("InfiniteSolid"));
        auto* PM=NewObject<UPhysicalMaterial>(Body);
        PM->Restitution=Item.Kind==EBogItem::Spring?.91f:.55f;
        PM->Friction=.20f;
        PM->bOverrideRestitutionCombineMode=true;
        PM->RestitutionCombineMode=EFrictionCombineMode::Average;
        Body->SetPhysMaterialOverride(PM);
        Body->SetRelativeLocationAndRotation(ItemWorld(P.Center,Item.Depth)-Actor->GetActorLocation(),Rotation);
        Body->RegisterComponent();

        if(Visual) continue;
        auto* Mesh=NewObject<UStaticMeshComponent>(Actor);
        Actor->AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(Body);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,bRound?TEXT("/Engine/BasicShapes/Cylinder.Cylinder"):TEXT("/Engine/BasicShapes/Cube.Cube")));
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetRelativeScale3D({2.*(P.HalfLength+P.Radius)*Unit/100.,2.*P.Radius*Unit/100.,.18});
        auto* Paint=UMaterialInstanceDynamic::Create(Machine->RacerMaterial(),Mesh);
        if(Paint)
        {
            Paint->SetScalarParameterValue(TEXT("UseTint"),1.);
            Paint->SetVectorParameterValue(TEXT("Tint"),Item.Kind==EBogItem::Spring?FLinearColor(.30f,.87f,.65f):GroupColors[0]);
            Mesh->SetMaterial(0,Paint);
        }
        Mesh->RegisterComponent();
    }
    return Actor;
}

bool APachinkoGameMode::PlaceItem(const FBogItemPlacement& Item)
{
    if(!Items.bEnabled || Phase!=EBogRacePhase::Build) return false;
    const auto& Def=BogItem(Item.Kind);
    const bool bCandy=Def.Group==EBogItemGroup::Candy;
    if(bCandy && Items.CandyCount>=3) { SetStatus(TEXT("本局属性糖果已达 3 个"),false);return false; }
    const int32 Cost=Items.Cost(Item.Kind);
    if(Cost>Items.Points) { SetStatus(TEXT("积分不足"),false);return false; }
    FString Error;
    if(!ValidItemSpot(Item,Error,true)) { SetStatus(Error,false);return false; }
    FBogItemPlacement New=Item;
    New.Actor=SpawnPlacedItem(Item);
    if(!New.Actor.IsValid()) { SetStatus(TEXT("未能摆放这个道具"),false);return false; }
    Items.Points-=Cost;
    if(bCandy) ++Items.CandyCount; else Items.RawCost+=Def.Cost;
    Items.Placements.Add(New);
    SetStatus(FString::Printf(TEXT("已放置 %s · 实付 %d 分"),Def.Name,Cost));
    return true;
}

bool APachinkoGameMode::WithdrawItem(int32 Index)
{
    if(!Items.bEnabled || Phase!=EBogRacePhase::Build || !Items.Placements.IsValidIndex(Index)) return false;
    const int32 Paid=Items.Paid();
    const auto& Item=Items.Placements[Index];
    const auto& Def=BogItem(Item.Kind);
    if(Def.Group==EBogItemGroup::Candy) --Items.CandyCount; else Items.RawCost-=Def.Cost;
    if(auto* Actor=Item.Actor.Get()) Actor->Destroy();
    Items.Placements.RemoveAt(Index);
    const int32 Refund=Paid-Items.Paid();
    Items.Points+=Refund;
    SetStatus(FString::Printf(TEXT("已撤回 %s · 退回 %d 分"),Def.Name,Refund));
    return true;
}

void APachinkoGameMode::ItemStep(double Dt)
{
    const double Now=RaceTime;
    Items.Zones.RemoveAll([&](const auto& Z){return Z.Until<=Now;});
    for(auto& Zone:Items.Zones) Zone.Affected=0;
    struct FSegment { FVector2D From,To;double Radius=0.; };
    TArray<FSegment,TInlineAllocator<BogRunnerCount>> Segments;
    Segments.SetNum(Balls.Num());
    for(int32 I=0;I<Balls.Num();++I)
    {
        if(!RogueAlive(I) || IsInFinaleSpringPortal(I)) continue;
        const auto& Ball=Balls[I];
        auto& S=Segments[I];
        S={MapXY(Ball.Previous),MapXY(Ball.Body->GetComponentLocation()),Ball.Sphere->GetScaledSphereRadius()/Unit};
        const double Limit=100.+Ball.Body->GetPhysicsLinearVelocity().Size()*Dt/Unit;
        if(FVector2D::DistSquared(S.To,S.From)>Limit*Limit) S.From=S.To;
        if(Items.bEnabled)
        {
            auto& Route=Items.Routes[I];
            if(Route.IsEmpty() || S.To.Y>Route.Last().Y+44.) Route.Add(S.To);
        }
    }
    struct FTouch { double Time;int32 Item,Runner;bool bStar; };
    TArray<FTouch> Touches;
    for(int32 I=0;I<Balls.Num();++I)
    {
        const auto& S=Segments[I];
        if(S.Radius<=0. || Items.Balls[I].Cage>Now) continue;
        for(int32 K=0;K<Items.Placements.Num();++K)
        {
            const auto& P=Items.Placements[K];
            const auto& Def=BogItem(P.Kind);
            if(P.bUsed || Def.Group==EBogItemGroup::Fixed ||
               (Def.Group==EBogItemGroup::Bad && Items.Balls[I].Ghost>Now)) continue;
            double Time;
            if(CrossesPickup(S.From,S.To,P.Map,S.Radius+Def.Radius,Time)) Touches.Add({Time,K,I,false});
        }
        for(int32 K=0;K<Items.Stars.Num();++K)
        {
            const auto& Star=Items.Stars[K];
            double Time;
            if(!Star.bTaken && CrossesPickup(S.From,S.To,Star.Map,S.Radius+16.,Time)) Touches.Add({Time,K,I,true});
        }
    }
    Touches.Sort([](const auto& A,const auto& B)
    {
        if(A.Time!=B.Time) return A.Time<B.Time;
        if(A.bStar!=B.bStar) return !A.bStar;
        if(A.Item!=B.Item) return A.Item<B.Item;
        return A.Runner<B.Runner;
    });
    for(const auto& Touch:Touches)
    {
        const int32 I=Touch.Runner;
        auto& State=Items.Balls[I];
        if(State.Cage>Now) continue;
        if(Touch.bStar)
        {
            auto& Star=Items.Stars[Touch.Item];
            if(Star.bTaken) continue;
            Star.bTaken=true;
            const bool bMine=I==Items.Owner;
            if(bMine) ++Items.StarsWon;
            PushEvent(FString::Printf(TEXT("%s · 星星"),Runners[I].ShortLabel()),bMine?TEXT("结算 +5 分"):TEXT("已拾取"),Gold);
            continue;
        }
        auto& P=Items.Placements[Touch.Item];
        if(P.bUsed) continue;
        const bool bBad=BogItem(P.Kind).Group==EBogItemGroup::Bad;
        if(bBad && State.Ghost>Now) continue;
        P.bUsed=true;
        ++PropHits;
        if(bBad && State.Bubble>Now)
        {
            State.Bubble=0.;
            CueItem(I,P.Kind,TEXT("护身泡泡抵消"));
        }
        else if(bBad && PerkFor(Items,I)==1 && !State.bReflectUsed)
        {
            State.bReflectUsed=true;
            const int32 Other=ItemTarget(I,true);
            if(Other!=INDEX_NONE)
            {
                FBogItemPlacement Reflected=P;
                Reflected.Map=MapXY(Balls[Other].Body->GetComponentLocation());
                ApplyItem(Other,Reflected);
                CueItem(Other,P.Kind,TEXT("受到反射"));
            }
            else CueItem(I,P.Kind,TEXT("反射抵消"));
        }
        else
        {
            ApplyItem(I,P);
            CueItem(I,P.Kind,TEXT("触发"));
        }
        if(auto* Actor=P.Actor.Get())
        {
            const bool bOccupied=P.Kind==EBogItem::Cage && Items.Balls.ContainsByPredicate(
                [Actor](const FBogItemBall& Ball){return Ball.CageVisual.Get()==Actor;});
            if(!bOccupied) Actor->Destroy();
        }
    }
    for(int32 I=0;I<Items.Balls.Num();++I)
    {
        auto& S=Items.Balls[I];
        if(S.CageVisual.IsValid() && !RogueAlive(I)) DestroyCageVisual(S);
        if(S.Pig<=0. || S.Pig>Now) continue;
        S.Pig=0.;
        if(IsValid(Balls[I].Body)) UpdateItemBody(I);
    }
}

bool APachinkoGameMode::ItemMotion(int32 Runner,double Dt)
{
    const double Now=RaceTime;
    auto& S=Items.Balls[Runner];
    auto& B=*Balls[Runner].Body;
    const auto Down=Along({0.,1.}), Right=Along({1.,0.}).GetSafeNormal(), Face=Machine->BoardNormal();
    const int32 Perk=PerkFor(Items,Runner);
    const bool bGhost=S.Ghost>Now;
    if(S.bGhosting!=bGhost)
    {
        S.bGhosting=bGhost;
        B.SetCollisionResponseToChannel(MarbleChannel,bGhost?ECR_Ignore:ECR_Block);
    }
    if(S.PuffLayers && S.Puff<=Now) { S.PuffLayers=0;UpdateItemBody(Runner); }
    if(S.Cage>Now)
    {
        B.SetWorldLocation(S.CagePoint,false,nullptr,ETeleportType::TeleportPhysics);
        B.SetPhysicsLinearVelocity(FVector::ZeroVector);
        B.SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        return true;
    }
    if(S.bPinned)
    {
        DestroyCageVisual(S);
        S.bPinned=false;
        B.SetEnableGravity(true);
        UpdateItemBody(Runner);
        if(Perk==2) S.Immune=Now+2.;
    }
    const FVector P=B.GetComponentLocation();
    const FVector2D Map=MapXY(P);
    if(S.CrashUntil>0. && S.CrashJump<0.)
    {
        const int32 Target=ItemTarget(Runner);
        if(Target==INDEX_NONE || Now>=S.CrashUntil) S.CrashUntil=0.;
        else
        {
            const FVector Other=Balls[Target].Body->GetComponentLocation();
            const auto Delta=MapXY(Other)-Map;
            if(Delta.SizeSquared()>FMath::Square(180.))
                B.AddForce(Along(Delta.GetSafeNormal())*(700.*Unit),NAME_None,true);
            else
            {
                S.CrashJump=Now;S.JumpFrom=P;S.JumpTo=Other;
                B.SetEnableGravity(false);
            }
        }
    }
    if(S.CrashJump>=0.)
    {
        const double Age=Now-S.CrashJump;
        if(Age<.65)
        {
            const double Fraction=FMath::Min(1.,(Age+Dt)/.65);
            const FVector To=FMath::Lerp(S.JumpFrom,S.JumpTo,Fraction)-Down*(FMath::Sin(PI*Fraction)*120.*Unit);
            B.SetPhysicsLinearVelocity(((To-P)/FMath::Max(Dt,.001)).GetClampedToMaxSize(950.*Unit));
            return true;
        }
        S.CrashJump=-1.;S.CrashUntil=0.;
        B.SetEnableGravity(true);
        const FVector V=B.GetPhysicsLinearVelocity();
        B.SetPhysicsLinearVelocity(Right*V.Dot(Right)*.3+Down*(80.*Unit));
        for(int32 I=0;I<Balls.Num();++I)
        {
            if(I==Runner || !RogueAlive(I) ||
               FVector2D::DistSquared(Map,MapXY(Balls[I].Body->GetComponentLocation()))>FMath::Square(200.)) continue;
            auto& Target=Items.Balls[I];auto& Body=*Balls[I].Body;
            if(Target.bPinned)
            {
                DestroyCageVisual(Target);
                Target.Cage=0.;Target.bPinned=false;
                Body.SetEnableGravity(true);
                UpdateItemBody(I);
                if(PerkFor(Items,I)==2) Target.Immune=Now+2.;
            }
            Body.SetPhysicsLinearVelocity(Right*Body.GetPhysicsLinearVelocity().Dot(Right)*.7-Down*(430.*1.3*Unit));
            Target.CrashSlow=Now+(PerkFor(Items,I)==3?.7:1.);
            Target.bJumpContact=false;
        }
        CueItem(Runner,EBogItem::Crash,TEXT("落地震开"));
    }
    if(S.SmashAt>0. && Now>=S.SmashAt)
    {
        S.SmashAt=0.;S.SmashTarget=ItemTarget(Runner);
        if(S.SmashTarget!=INDEX_NONE)
        {
            S.SmashUntil=Now+1.2;
            FeedbackCue(EBogCue::SmashLock,Balls[S.SmashTarget].Body->GetComponentLocation(),FLinearColor(1.f,.37f,.11f),Runner);
        }
    }
    if(S.SmashUntil>Now && RogueAlive(S.SmashTarget))
    {
        const auto* Target=Balls[S.SmashTarget].Body.Get();
        const FVector Direction=Along((MapXY(Target->GetComponentLocation())-Map).GetSafeNormal());
        const double Speed=FMath::Clamp(Target->GetPhysicsLinearVelocity().Dot(Direction)+300.*Unit,820.*Unit,1340.*Unit);
        B.SetPhysicsLinearVelocity(Direction*Speed);
        B.AddForce(FVector(0.,0.,-.7*GetWorld()->GetGravityZ()),NAME_None,true);
    }
    else { S.SmashUntil=0.;S.SmashTarget=INDEX_NONE; }

    const FVector BeforeEffects=B.GetPhysicsLinearVelocity();
    FVector V=BeforeEffects;
    if(S.JetAt>0. && S.JetAt<=Now)
    {
        const FVector2D Axis(V.Dot(Right),FMath::Max(0.,V.Dot(Down)));
        V+=Along(Axis.SizeSquared()>FMath::Square(40.*Unit)?Axis.GetSafeNormal():FVector2D(0.,1.))*(300.*Unit);
        S.JetAt=0.;S.JetUntil=Now+1.5;
    }
    if(S.JetUntil>Now) B.AddForce(Down*(-GetWorld()->GetGravityZ()*.35),NAME_None,true);
    if(S.Glue>0. && S.Glue<=Now)
    {
        S.Glue=0.;
        if(Perk==2) S.Immune=Now+2.;
    }
    double Slow=S.Glue>Now?.8:0.;
    if(S.PuffLayers) Slow=FMath::Max(Slow,1.-FMath::Pow(Perk==2?.9:.8,S.PuffLayers));
    if(S.CrashSlow>Now)
    {
        if(S.bJumpContact && V.Dot(Down)>=0.) S.CrashSlow=0.;
        else Slow=FMath::Max(Slow,.3);
    }
    const double Tough=Perk==2?.5:1.;
    if(S.Immune<=Now)
    {
        if(S.SmashSlow>Now) Slow=FMath::Max(Slow,.9*Tough);
        for(auto& Zone:Items.Zones)
        {
            const FVector2D To=Zone.Map-Map;
            const double D=To.Size();
            if(Zone.Kind==EBogItem::Glue)
            {
                if(D<85.+.3*Balls[Runner].Sphere->GetScaledSphereRadius()/Unit)
                    Slow=FMath::Max(Slow,.4*Tough);
            }
            else if(Runner!=Zone.Excluded && D>=1. && D<=BogWellRadius)
            {
                const FVector Axis=Along(To/D);
                const double Acc=GetWorld()->GetGravityZ()*-2.*(1.15-.45*D/BogWellRadius)*Tough/
                    (FMath::Max(.8,double(B.GetMass()))*AttrFactor(S,EBogCandy::Anchor,Now));
                B.AddForce(Axis*Acc,NAME_None,true);
                if(Acc>0.) Zone.Affected|=uint16(1u<<Runner);
                const double Incoming=V.Dot(Axis);
                if(Incoming>560.*Unit) V-=Axis*(Incoming-560.*Unit);
                if(D<18.) V*=FMath::Exp(-3.*Dt);
            }
        }
    }
    if(S.Banana>=0.)
    {
        const double Age=Now-S.Banana;
        if(Age<.3) V*=FMath::Pow(1.15,Dt/.3);
        else if(Age<1.8)
        {
            if(S.BananaSpeed<=0.) S.BananaSpeed=FMath::Max(150.*Unit,V.Size());
            const double Factor=FMath::Max(.7,1.-.6*(Age-.3));
            V=V.GetClampedToMaxSize(S.BananaSpeed*(1.-(1.-Factor)*Tough));
        }
        else { S.Banana=-1.;S.BananaSpeed=0.; }
    }
    if(Slow>0.)
    {
        V*=FMath::Exp(-5.*Slow*Dt);
        B.AddForce(Down*(GetWorld()->GetGravityZ()*Slow),NAME_None,true);
    }
    const double Control=AttrFactor(S,EBogCandy::Control,Now);
    const double Turn=AttrFactor(S,EBogCandy::Turn,Now);
    if(S.Confuse>Now)
    {
        const double Lateral=V.Dot(Right);
        B.AddForce(Right*(-2.8*Lateral+FMath::Sin(Now*23.+Runner)*42.)*Control,NAME_None,true);
    }
    else if(Runner%3!=0)
    {
        // Some racers steer away from pending traps as they approach.
        for(const auto& Item:Items.Placements)
        {
            if(Item.bUsed || BogItem(Item.Kind).Group!=EBogItemGroup::Bad) continue;
            const FVector2D Delta=Item.Map-Map;
            if(Delta.Y<0. || Delta.Y>130. || FMath::Abs(Delta.X)>BogItem(Item.Kind).Radius+34.) continue;
            B.AddForce(Right*(Delta.X<0.?68.:-68.)*Control*Turn,NAME_None,true);
            break;
        }
    }
    if(S.Attr[int32(EBogCandy::Control)]!=6 && S.Confuse<=Now)
        B.AddForce(-Right*V.Dot(Right)*(Control-1.)*2.4,NAME_None,true);
    for(const auto& Wind:Items.Placements)
    {
        if(Wind.Kind!=EBogItem::Wind) continue;
        const FBogWindField Field=Machine->BoardWind(Wind.Map,Wind.Angle,Wind.Depth,Machine->PlacedWindFanHalfSize());
        if(!Field.Contains(P)) continue;
        const double Factor=1.+.3*FMath::Abs(V.GetSafeNormal().Dot(Field.Direction));
        const double FlowUnit=Field.Reach/BogWindReach;
        const double Acceleration=FMath::Min(1200.,900./FMath::Max(.3,double(B.GetMass())))*FlowUnit*Factor*WindStrengthMultiplier;
        FVector WindAccel=Field.Direction*(Acceleration/AttrFactor(S,EBogCandy::Anchor,Now));
        const double UpLimit=-GetWorld()->GetGravityZ()*.8;
        if(WindAccel.Z>UpLimit) WindAccel*=UpLimit/WindAccel.Z;
        B.AddForce(WindAccel,NAME_None,true);
    }
    if(S.Pig>Now || S.Attr[int32(EBogCandy::Top)]!=6)
    {
        const FVector Normal=Face*Face.Dot(V);
        V=Normal+(V-Normal).GetClampedToMaxSize(490.*AttrFactor(S,EBogCandy::Top,Now));
    }
    if(!V.Equals(BeforeEffects,.001)) B.SetPhysicsLinearVelocity(V);
    if(!Items.bEnabled && S.bBatteryBoost && CastItemSkill(Runner,0)) S.bBatteryBoost=false;
    if(Items.bEnabled && Runner!=Items.Owner)
    {
        if(Slow<.5 && V.Dot(Down)>20.) CastItemSkill(Runner,0);
        if(V.SizeSquared()<FMath::Square(32.)) CastItemSkill(Runner,1);
    }
    return false;
}

void APachinkoGameMode::ItemContact(int32 Runner,UPrimitiveComponent* Other,const FVector& Impulse,const FHitResult& Hit)
{
    if(!Items.Balls.IsValidIndex(Runner) || !RogueAlive(Runner)) return;
    auto& S=Items.Balls[Runner];
    const double Now=RaceTime;
    if(S.CrashSlow>Now && Hit.ImpactNormal.Dot(-Along({0.,1.}))>.24) S.bJumpContact=true;
    if(Other->ComponentHasTag(TEXT("InfiniteSpring")) && S.Cage<=Now && Now-S.SpringAt>.11)
    {
        S.SpringAt=Now;
        const FVector Direction=FVector::VectorPlaneProject(Hit.ImpactNormal,Machine->BoardNormal()).GetSafeNormal();
        Balls[Runner].Body->AddImpulse(Direction*SpringBonusSpeed*AttrFactor(S,EBogCandy::Spring,Now),NAME_None,true);
        CueItem(Runner,EBogItem::Spring,TEXT("反弹"));
        ++PropHits;
    }
    if(Impulse.SizeSquared()<1.) return;
    const int32 Index=Balls.IndexOfByPredicate([&](const auto& Ball){return Ball.Body==Other;});
    if(!RogueAlive(Index) || Items.Balls[Index].Ghost>Now || S.Ghost>Now) return;
    const int32 First=FMath::Min(Runner,Index), Second=FMath::Max(Runner,Index);
    auto& Last=Items.LastPairContact[First][Second];
    if(Now-Last<.065) return;
    auto& Self=*Balls[Runner].Body;
    const double SelfMass=FMath::Max(.5,double(Self.GetMass()));
    const double OtherMass=FMath::Max(.5,double(Other->GetMass()));
    const double Strength=Impulse.Size()*(1./SelfMass+1./OtherMass)/Unit;
    const auto N=Along((MapXY(Other->GetComponentLocation())-MapXY(Self.GetComponentLocation())).GetSafeNormal());
    if(N.IsNearlyZero()) return;
    Last=Now;

    const auto ApplyImpact=[&](int32 Attacker,int32 Target,const FVector& Direction)
    {
        auto& A=Items.Balls[Attacker];auto& T=Items.Balls[Target];
        auto& AttackBody=*Balls[Attacker].Body;auto& TargetBody=*Balls[Target].Body;
        const double Base=Impulse.Size()/FMath::Max(.5,double(TargetBody.GetMass()));
        const double Power=A.Power>Now?1.5:1.;
        const double Impact=AttrFactor(A,EBogCandy::Impact,Now);
        if(A.SmashTarget==Target && A.SmashUntil>Now && Strength>=200.)
        {
            if(T.Cage<=Now) TargetBody.AddImpulse(Direction*Base*Power*Impact,NAME_None,true);
            T.SmashSlow=Now+1.;
            const auto Center=MapXY(TargetBody.GetComponentLocation());
            for(int32 I=0;I<Balls.Num();++I)
            {
                if(I==Attacker || I==Target || !RogueAlive(I) || Items.Balls[I].Cage>Now) continue;
                const double D=FVector2D::Distance(MapXY(Balls[I].Body->GetComponentLocation()),Center);
                if(D>150.+Balls[I].Sphere->GetScaledSphereRadius()/Unit) continue;
                const double Extra=1.25*Base*Power*Impact*(1.-.6*FMath::Min(1.,D/150.));
                Balls[I].Body->AddImpulse(Direction*Extra/FMath::Max(.8,double(Balls[I].Body->GetMass())),NAME_None,true);
            }
            A.SmashUntil=0.;A.SmashTarget=INDEX_NONE;
            AttackBody.SetPhysicsLinearVelocity(AttackBody.GetPhysicsLinearVelocity().GetClampedToMaxSize(420.*Unit));
            FeedbackCue(EBogCue::SmashHit,(AttackBody.GetComponentLocation()+TargetBody.GetComponentLocation())*.5,
                FLinearColor(1.f,.37f,.11f),Attacker);
            CueItem(Attacker,EBogItem::Smash,TEXT("撞击命中"));
            return true;
        }
        if(T.Cage<=Now && Strength>=60. && (Power!=1. || Impact!=1.))
            TargetBody.AddImpulse(Direction*(Power*Impact-1.)*Base,NAME_None,true);
        return false;
    };
    const bool bSelfSmash=S.SmashTarget==Index && S.SmashUntil>Now;
    const bool bOtherSmash=Items.Balls[Index].SmashTarget==Runner && Items.Balls[Index].SmashUntil>Now;
    if(bSelfSmash && ApplyImpact(Runner,Index,N)) return;
    if(bOtherSmash && ApplyImpact(Index,Runner,-N)) return;
    if(!bSelfSmash) ApplyImpact(Runner,Index,N);
    if(!bOtherSmash) ApplyImpact(Index,Runner,-N);
}

void APachinkoHUD::DrawItemMode(const APachinkoGameMode& Mode,APlayerController& PC)
{
    const auto& Items=Mode.Items;
    const bool bBuild=Mode.Phase==EBogRacePhase::Build, bRace=Mode.Phase==EBogRacePhase::Racing;
    const FItemPanel Panel(Canvas->SizeX,Canvas->SizeY);
    const float K=Panel.Scale;
    namespace Skin = BogWorkshopSkin;
    using Skin::EArt;
    const FLinearColor PanelColor=Skin::HudShade, RowColor(.020f,.033f,.044f,.96f);
    const FLinearColor TextColor=Skin::Paper, Muted=Skin::Muted;
    if(!WorkshopCanvasFont)
    {
        WorkshopCanvasFont=NewObject<UFont>(this);
        WorkshopCanvasFont->FontCacheType=EFontCacheType::Runtime;
    }
    const auto Text=[&](const FString& Value,FVector2D Position,float Size,FLinearColor Color,bool bBold=false,bool bShadow=false)
    {
        FCanvasTextItem Item(Position,FText::FromString(Value),BogWorkshopFont(FMath::Max(8,FMath::RoundToInt(Size*K)),bBold),Color);
        Item.Font=WorkshopCanvasFont;
        if(bShadow) Item.EnableShadow(FLinearColor::Black);
        Canvas->DrawItem(Item);
    };
    const auto Rect=[&](FBox2D Box,FLinearColor Color)
    {
        DrawRect(Color,Box.Min.X,Box.Min.Y,Box.GetSize().X,Box.GetSize().Y);
    };
    const auto Label=[&](const FString& Value,float X,float Y,float Size,FLinearColor Color,bool bBold=false)
    {
        Text(Value,Panel.Box(X,Y,1,1).Min,Size,Color,bBold);
    };
    const auto ProjectAnchor=[&](const FVector2D& Map,double Depth,FVector2D& Point)
    {
        return PC.ProjectWorldLocationToScreen(Mode.ItemWorld(Map,Depth),Point) &&
            Point.X>=16*K && Point.X<=Canvas->SizeX-16*K && Point.Y>=12*K && Point.Y<=Canvas->SizeY-62*K &&
            (!bBuild || !Panel.Box(0,0,270,569).IsInsideOrOn(Point));
    };
    const auto WorldLabel=[&](const FVector2D& Map,double Depth,FLinearColor Color,const TCHAR* Name)
    {
        FVector2D Point;
        if(ProjectAnchor(Map,Depth,Point))
            Text(Name,Point+FVector2D(-FCString::Strlen(Name)*6.5*K,9.*K),13,Color,true,true);
    };
    const auto Ring=[&](const FVector2D& Center,double Radius,double Depth,FLinearColor Color)
    {
        for(int32 J=0;J<24;++J)
        {
            FVector2D A,B;
            if(PC.ProjectWorldLocationToScreen(Mode.ItemWorld(Center+BogItemAngleAxis(15.*J)*Radius,Depth),A) &&
               PC.ProjectWorldLocationToScreen(Mode.ItemWorld(Center+BogItemAngleAxis(15.*(J+1))*Radius,Depth),B))
                Canvas->K2_DrawLine(A,B,1.4f*K,Color);
        }
    };
    for(const auto& It:Items.Placements)
    {
        const auto* Actor=It.Actor.Get();
        const auto& Def=BogItem(It.Kind);
        if(!It.bUsed && (bBuild || !Def.IsSolid()) && (!Actor || !Actor->ActorHasTag(TEXT("InfiniteItemModel"))))
            WorldLabel(It.Map,It.Depth,GroupColors[int32(Def.Group)],Def.Name);
    }
    for(const auto& Star:Items.Stars)
    {
        FVector2D Point;
        if(!Star.bTaken && ProjectAnchor(Star.Map,Star.Depth,Point))
            Text(TEXT("★"),Point-FVector2D(9.*K,11.*K),20,Gold,true,true);
    }
    if(bBuild && Items.bPreview)
    {
        const auto Color=Items.bPreviewValid?GroupColors[2]:GroupColors[1];
        const auto& Def=BogItem(Items.Tool);
        FVector2D A;
        if(ProjectAnchor(Items.Preview,Items.PreviewDepth,A))
        {
            if(Items.Tool==EBogItem::Wind)
            {
                const FBogWindField Field=Mode.Machine->BoardWind(Items.Preview,Items.Angle,Items.PreviewDepth,
                    Mode.Machine->PlacedWindFanHalfSize());
                const FVector Outlet=Field.Outlet(),FarEdge=Field.End(),Side=Field.Side*Field.HalfWidth;
                const FVector Corners[]={Outlet-Side,FarEdge-Side,FarEdge+Side,Outlet+Side};
                for(int32 I=0;I<4;++I)
                {
                    FVector2D Start,End;
                    if(PC.ProjectWorldLocationToScreen(Corners[I],Start) &&
                       PC.ProjectWorldLocationToScreen(Corners[(I+1)%4],End))
                        Canvas->K2_DrawLine(Start,End,1.3f*K,Color);
                }
                FVector2D Start,Tip;
                if(PC.ProjectWorldLocationToScreen(Outlet,Start) && PC.ProjectWorldLocationToScreen(FarEdge,Tip))
                    Canvas->K2_DrawLine(Start,Tip,2.4f*K,Color);
            }
            else
            {
                Ring(Items.Preview,Def.Radius,Items.PreviewDepth,Color);
                FVector2D B;
                if(Def.AngleStep && PC.ProjectWorldLocationToScreen(
                    Mode.ItemWorld(Items.Preview+BogItemAngleAxis(Items.Angle)*(Def.Radius+14.),Items.PreviewDepth),B))
                    Canvas->K2_DrawLine(A,B,2.4f*K,Color);
            }
        }
    }
    if(bRace)
    {
        for(const auto& Zone:Items.Zones)
        {
            if(Zone.Kind==EBogItem::Glue)
                Ring(Zone.Map,85.,Zone.Depth,FLinearColor(.66f,.49f,1.f,.58f));
            else
                Ring(Zone.Map,BogWellRadius,Zone.Depth+1.,FLinearColor(.91f,.44f,.84f,Mode.bFeedback?.24f:.62f));
        }
        for(int32 I=0;I<Items.Balls.Num();++I) if(Mode.RogueAlive(I))
        {
            const auto& State=Items.Balls[I];
            const FVector P=Mode.Machine->Coordinate(Mode.Balls[I].Body->GetComponentLocation());
            if(State.Bubble>Mode.RaceTime) Ring({P.X,P.Y},22.,P.Z,FLinearColor(.43f,.78f,1.f,.75f));
            if(State.Pig>Mode.RaceTime)
            {
                const double Radius=Mode.Balls[I].Sphere->GetScaledSphereRadius()/Unit;
                WorldLabel({P.X,P.Y+Radius*1.13},P.Z,GroupColors[1],TEXT("禁技"));
            }
            if(State.Cage>Mode.RaceTime) WorldLabel({P.X,P.Y},P.Z,GroupColors[1],TEXT("困住"));
        }
    }

    const int32 Seconds=FMath::CeilToInt(FMath::Max(0.,Items.PrepUntil-Mode.Clock));
    Skin::Draw(*Canvas,EArt::HudFrame,Panel.Box(0,0,270,bBuild?569:bRace?130:85),K,PanelColor);
    Label(FString::Printf(TEXT("无限道具   第 %d 局"),Items.Round),10,8,20,TextColor,true);
    if(!bBuild)
    {
        Label(FString::Printf(TEXT("积分 %d    星星 %d / +%d 分"),Items.Points,Items.StarsWon,Items.StarsWon*5),10,41,15,Gold,true);
        if(bRace && Items.Balls.IsValidIndex(Items.Owner))
        {
            const auto& State=Items.Balls[Items.Owner];
            for(int32 I=0;I<2;++I)
            {
                const double Left=FMath::Max(0.,State.SkillReady[I]-Mode.RaceTime);
                const bool bBlocked=State.Pig>Mode.RaceTime || State.Cage>Mode.RaceTime ||
                    State.CrashUntil>Mode.RaceTime || State.CrashJump>=0.;
                const FString Condition=bBlocked?TEXT("受控"):Left>0.?FString::Printf(TEXT("%.1f 秒"),Left):TEXT("可用");
                const auto Color=!bBlocked && Left<=0.?GroupColors[2]:Muted;
                Label(FString::Printf(TEXT("%s  %s   %s"),I==0?TEXT("空格"):TEXT("F"),
                    BogItemSkillName(Items.Equipped[I]),*Condition),10,69+24*I,15,Color);
            }
        }
        else Label(Mode.Phase==EBogRacePhase::Results?TEXT("R  下一局"):TEXT("Esc  取消锁定"),10,65,14,Muted);
        return;
    }

    Label(FString::Printf(TEXT("积分 %d   免费 %d/%d"),Items.Points,Items.FreeLeft(),Items.Allowance()),
        10,39,14,Gold,true);
    Label(FString::Printf(TEXT("%d 秒"),Seconds),211,39,13,Gold,true);
    Label(FString::Printf(TEXT("已放 %d   糖果 %d / 3   实付 %d"),Items.Placements.Num(),Items.CandyCount,Items.Paid()),
        10,59,14,Muted);
    for(int32 I=0;I<4;++I)
    {
        Skin::Draw(*Canvas,I==Items.Group?EArt::TabSelected:EArt::Tab,Panel.Tab(I),K,RowColor);
        Label(GroupNames[I],19+64*I,86,16,GroupColors[I],I==Items.Group);
    }
    const auto Tools=ItemsInGroup(Items.Group);
    for(int32 Row=0;Row<Tools.Num();++Row)
    {
        const auto Tool=Tools[Row];
        const auto& Def=BogItem(Tool);
        const bool bSelected=Tool==Items.Tool;
        const int32 Cost=Items.Cost(Tool);
        const bool bAvailable=Cost<=Items.Points && (Tool!=EBogItem::Candy || Items.CandyCount<3);
        const FBox2D Box=Panel.Row(Row,Tools.Num());
        Skin::Draw(*Canvas,bSelected?EArt::RosterSelected:EArt::RosterRow,Box,K,RowColor);
        Text(Def.Name,Box.Min+FVector2D(10.,5.)*K,16,bAvailable?TextColor:Muted,bSelected);
        Text(bAvailable?(Cost?FString::Printf(TEXT("%d 分"),Cost):TEXT("免费")):TEXT("不可放"),
            Box.Min+FVector2D(188.,5.)*K,14,bAvailable?Gold:Muted);
    }
    const auto& Def=BogItem(Items.Tool);
    const FString Detail=Def.Detail;
    Label(Detail.Left(16),10,380,13,TextColor);
    if(Detail.Len()>16) Label(Detail.Mid(16),10,397,13,TextColor);
    if(Items.Tool==EBogItem::Candy || Def.AngleStep)
    {
        for(int32 I:{0,2}) Rect(Panel.Option(I),RowColor);
        if(Items.Tool==EBogItem::Candy)
        {
            Rect(Panel.Option(1),RowColor);
            Label(TEXT("上一属性"),16,417,13,Muted);
            Label(FString::Printf(TEXT("%s %s"),BogCandyName(Items.Attr),Items.Sign>0?TEXT("+1"):TEXT("-1")),99,417,14,Gold);
            Label(TEXT("下一属性"),186,417,13,Muted);
        }
        else
        {
            Label(TEXT("Q  逆转"),16,417,13,Muted);
            Label(FString::Printf(TEXT("%d°"),Items.Angle),111,417,15,Gold);
            Label(TEXT("E  顺转"),186,417,13,Muted);
        }
    }
    for(int32 I=0;I<2;++I)
    {
        Rect(Panel.Skill(I),RowColor);
        Label(FString::Printf(TEXT("%s  %s"),I==0?TEXT("空格"):TEXT("F"),BogItemSkillName(Items.Equipped[I])),
            16+127*I,457,14,GroupColors[2]);
    }
    Rect(Panel.Perk(),RowColor);Rect(Panel.Star(0),RowColor);Rect(Panel.Star(1),RowColor);
    Label(FString::Printf(TEXT("天赋  %s"),PerkNames[Items.Perk]),16,493,14,Muted);
    Label(TEXT("-"),160,493,14,Gold,true);
    Label(FString::Printf(TEXT("星 %d"),Items.StarCount),185,493,13,Gold);
    Label(TEXT("+"),240,493,14,Gold,true);
    Skin::Draw(*Canvas,EArt::Primary,Panel.Box(8,522,254,40),K,FLinearColor(.031f,.095f,.044f,.98f));
    Label(TEXT("锁定并开赛   Enter"),67,531,16,Skin::Mint,true);
}

#if WITH_DEV_AUTOMATION_TESTS
bool APachinkoGameMode::RunItemAudit()
{
    int32 Failed=0, Checks=0;
    const auto Test=[&](bool bOK,const TCHAR* Label)
    {
        ++Checks;
        if(!bOK) ++Failed;
        UE_LOG(LogTemp,Display,TEXT("INFINITE AUDIT %s %s"),bOK?TEXT("PASS"):TEXT("FAIL"),Label);
    };
    Test(Items.Points==50 && Items.Allowance()==20 && Items.FreeLeft()==20,TEXT("opening allowance"));
    Test(Machine->AuditArmGeometry(),TEXT("arm length and backplate pivot remain fixed through rotation"));
    const auto Fixture=[&](EBogItem Kind,double X,double Y)
    {
        FBogItemPlacement P;
        P.Kind=Kind;P.Map={X,Y};P.Depth=ItemDepth(P.Map);
        return P;
    };
    const bool bRequireModels=FParse::Param(FCommandLine::Get(),TEXT("BogRequireItemModels"));
    for(int32 I=0;I<int32(EBogItem::Count);++I)
    {
        const auto Kind=EBogItem(I);
        bool bPlaced=false;
        const bool bSolid=BogItem(Kind).IsSolid();
        for(int32 K=0;K<180 && !bPlaced;++K)
        {
            const auto P=Fixture(Kind,60.+96.*(K%6),249.+111.*(K/6));
            FString Error;
            if(ValidItemSpot(P,Error,false)) bPlaced=PlaceItem(P);
        }
        const auto* Actor=bPlaced?Items.Placements.Last().Actor.Get():nullptr;
        Test(bPlaced && IsValid(Actor),
            *FString::Printf(TEXT("place catalog entry %d"),I));
        if(bRequireModels)
            Test(IsValid(Actor) && !Actor->GetComponentsByTag(UProceduralMeshComponent::StaticClass(),TEXT("InfiniteItemModel")).IsEmpty(),
                *FString::Printf(TEXT("load Tripo model %s"),BogItem(Kind).Model));
    }
    Test(Items.Placements.Num()==int32(EBogItem::Count) && Items.CandyCount==1 && Items.Points==50-Items.Paid(),
        TEXT("all types share the wallet"));
    Test(ItemsInGroup(int32(EBogItemGroup::Bad)).Contains(EBogItem::Flip),TEXT("flip is selectable among the hindrance items"));
    ResetItemRound(false);
    Test(Items.Points==50 && Items.Placements.IsEmpty(),TEXT("cancel refunds subtotal"));

    if(bRequireModels)
    {
        auto Wind=Fixture(EBogItem::Wind,383.,243.);
        Wind.Angle=45;
        const bool bPlaced=PlaceItem(Wind);
        auto* Actor=bPlaced?Items.Placements.Last().Actor.Get():nullptr;
        auto* Spin=Actor?Actor->FindComponentByClass<URotatingMovementComponent>():nullptr;
        auto* Rotor=Spin?Spin->UpdatedComponent.Get():nullptr;
        Test(Rotor && Rotor->ComponentHasTag(TEXT("InfiniteWindRotor")) && Spin->RotationRate.Roll!=0.,
            TEXT("wind rotates its blade mesh independently"));
        const FBogWindField Field=Machine->BoardWind(Wind.Map,Wind.Angle,Wind.Depth,Machine->PlacedWindFanHalfSize());
        Test(Rotor && Rotor->GetForwardVector().Dot(Field.Direction)>.999,
            TEXT("rotated wind model and force have the same axis"));
        Test(FMath::IsNearlyZero(Field.Direction.Dot(Field.Side)) &&
             Field.Contains(Field.End()-Field.Direction*.2+Field.Side*(Field.HalfWidth-.2)) &&
             !Field.Contains(Field.End()+Field.Direction*.2) &&
             !Field.Contains(Field.Outlet()+Field.Direction*.2+Field.Side*(Field.HalfWidth+.2)),
            TEXT("diagonal wind stops exactly at its rectangular boundary"));
        Test(Field.Contains(Field.Outlet()+Field.Direction*.2) && !Field.Contains(Field.Outlet()-Field.Direction*.2) &&
             !Field.Contains(Field.Origin) && !Field.Contains(Field.Origin-Field.Direction*Field.Reach*.5),
            TEXT("airflow starts at the outlet and never reaches behind the housing"));
        const auto Downhill=Machine->BoardWind(Wind.Map,90.,Wind.Depth,Machine->PlacedWindFanHalfSize());
        Test(Downhill.Contains(Machine->Board(Wind.Map.X,Wind.Map.Y+120.,Wind.Depth)),
            TEXT("downhill airflow reaches past the old distance"));
        if(bPlaced) WithdrawItem(0);
    }

    for(int32 I=0;I<7;++I) PlaceItem(Fixture(EBogItem::Glue,135.,360.+80.*I));
    PlaceItem(Fixture(EBogItem::Bomb,135.,920.));
    PlaceItem(Fixture(EBogItem::Candy,350.,360.));
    Test(Items.Points==46 && Items.Paid()==4 && Items.FreeLeft()==0,TEXT("20 free plus 4 paid"));
    const int32 Placed=Items.Placements.Num();
    Test(!PlaceItem(Fixture(EBogItem::Bomb,135.,440.)) && Items.Placements.Num()==Placed &&
        Items.Points==46,TEXT("overlap has no charge"));
    Test(!PlaceItem(Fixture(EBogItem::Wind,135.,10.)) && Items.Points==46,TEXT("protected start has no charge"));
    Test(WithdrawItem(0) && Items.Points==49 && Items.Paid()==1,TEXT("withdraw an initially free prop refunds 3"));
    Test(WithdrawItem(Items.Placements.Num()-1) && Items.Points==50,TEXT("withdraw candy refunds 1"));
    Test(PlaceItem(Fixture(EBogItem::Candy,360.,620.)) && PlaceItem(Fixture(EBogItem::Candy,360.,700.)) &&
        PlaceItem(Fixture(EBogItem::Candy,360.,780.)) && !PlaceItem(Fixture(EBogItem::Candy,360.,860.)) &&
        Items.CandyCount==3 && Items.Points==47,TEXT("candy limit survives unlimited items"));
    ResetItemRound(false);

    StartCountdown(false);
    Test(!PlaceItem(Fixture(EBogItem::Glue,200.,400.)) && !WithdrawItem(0),TEXT("countdown rejects edits"));
    Release();
    Test(Phase==EBogRacePhase::Racing && Items.Stars.Num()==3 && Items.Balls.Num()==BogRunnerCount,TEXT("live race builds stars and one state per runner"));
    if(Items.Balls.Num()!=6) return false;
    const auto Initial=Items.Balls;
    const auto Position=[&](int32 Runner,double X,double Y,double PrevY)
    {
        auto& Ball=Balls[Runner];
        Ball.Body->SetCollisionResponseToChannel(MarbleChannel,ECR_Block);
        Ball.Body->SetEnableGravity(true);
        Ball.Body->SetWorldLocation(ItemWorld({X,Y},9.6),false,nullptr,ETeleportType::TeleportPhysics);
        Ball.Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Ball.Previous=ItemWorld({X,PrevY},9.6);
    };
    const auto Trigger=[&](EBogItem Kind,const FVector& Velocity=FVector::ZeroVector)
    {
        RaceTime=10.;
        Items.Balls=Initial;
        Items.Zones.Reset();
        Items.Stars.Reset();
        Items.Perk=0;
        for(int32 I=0;I<Balls.Num();++I) Position(I,295.+34.*I,I==0?660.:1000.+30.*I,I==0?590.:1000.+30.*I);
        Balls[0].Body->SetPhysicsLinearVelocity(Velocity);
        Items.Placements={Fixture(Kind,295.,630.)};
        if(Kind==EBogItem::Cage && bRequireModels) Items.Placements[0].Actor=SpawnPlacedItem(Items.Placements[0]);
        ItemStep(.016);
        Test(Items.Placements[0].bUsed,*FString::Printf(TEXT("swept pickup %d"),int32(Kind)));
    };

    Trigger(EBogItem::Cage);
    Test(Items.Balls[0].Cage>11.3 && Items.Balls[0].Ghost==11. && ItemMotion(0,.016),TEXT("pin and ghost"));
    if(bRequireModels)
    {
        const auto Cage=Items.Balls[0].CageVisual;
        Test(Cage.IsValid() && Cage==Items.Placements[0].Actor &&
            Cage->GetActorLocation().Equals(Items.Balls[0].CagePoint),TEXT("occupied cage stays centered on its marble"));
        RaceTime=Items.Balls[0].Cage;
        ItemMotion(0,.016);
        Test(!Cage.IsValid() && !Items.Balls[0].bPinned && Balls[0].Body->IsGravityEnabled(),
            TEXT("cage disappears when gravity is restored"));
    }
    Trigger(EBogItem::Bomb);
    Test(Balls[0].Body->GetPhysicsLinearVelocity().SizeSquared()>1.,TEXT("blast velocity"));
    Position(1,295.+BogBombRadius-10.,630.,630.);
    Position(2,295.+BogBombRadius+50.,630.,630.);
    ApplyItem(0,Items.Placements[0]);
    Test(Balls[1].Body->GetPhysicsLinearVelocity().Dot(Along({1.,0.}))>100. &&
        Balls[2].Body->GetPhysicsLinearVelocity().IsNearlyZero(),TEXT("blast pushes inside its marked radius"));
    Trigger(EBogItem::Glue);
    Test(Items.Balls[0].Glue==12. && Items.Zones.Num()==1 && Items.Zones[0].Until==13.5,TEXT("glue direct and zone"));
    Trigger(EBogItem::Well);
    Test(Items.Balls[0].Cage==10.5 && Items.Zones.Num()==1 && Items.Zones[0].Excluded==0,TEXT("well excludes its trigger"));
    Position(1,345.,630.,630.);
    ItemMotion(0,.016);
    ItemMotion(1,.016);
    Test(Items.Zones.Num()==1 && Items.Zones[0].Affected==(1u<<1),TEXT("well marks only the marble it pulls"));
    RaceTime=10.+BogWellDuration;
    ItemStep(.016);
    Test(Items.Zones.IsEmpty(),TEXT("well stops force and visual feedback on expiry"));
    Trigger(EBogItem::Pig);
    const int32 BaseAccel=Initial[0].Attr[int32(EBogCandy::Accel)];
    Test(Items.Balls[0].Pig==14.5 && !CastItemSkill(0,0) &&
        Machine->RunnerStats(0).Get(FBogMarbleStats::Accel)==FMath::Max(1,FMath::RoundToInt(BaseAccel*.65)),TEXT("pig skills and derived stats"));
    auto* PigActor=Balls[0].Body->GetOwner();
    auto* PigHead=PigActor->FindComponentByTag<UProceduralMeshComponent>(PigHeadTag);
    auto* PigShell=PigActor->FindComponentByTag<UStaticMeshComponent>(PigShellTag);
    if(bRequireModels)
    {
        Test(PigHead && PigHead->IsVisible() && !Balls[0].Visual->IsVisible() &&
            PigHead->GetCollisionEnabled()==ECollisionEnabled::NoCollision,TEXT("pig head replaces the marble skin without adding collision"));
        bool bFitsShell=false;
        if(PigHead && PigShell && PigShell->GetStaticMesh() && PigShell->IsVisible())
        {
            const FVector Radii=PigShell->GetStaticMesh()->GetBounds().BoxExtent*PigShell->GetComponentScale();
            const double Radius=Balls[0].Sphere->GetScaledSphereRadius();
            const FProcMeshSection* HeadSection=PigHead->GetProcMeshSection(0);
            bFitsShell=Radii.Equals(FVector(Radius),.015) && HeadSection && PigShell->GetCollisionEnabled()==ECollisionEnabled::NoCollision;
            if(HeadSection)
                for(const FProcMeshVertex& Vertex:HeadSection->ProcVertexBuffer)
                    bFitsShell&=FVector::DistSquared(PigHead->GetComponentTransform().TransformPosition(Vertex.Position),
                        PigShell->GetComponentLocation())<FMath::Square(Radius);
        }
        Test(bFitsShell,TEXT("round pig shell matches collision radius and contains every head vertex"));
        bool bFollowsRotation=false;
        if(PigHead)
        {
            auto* Body=Balls[0].Body.Get();
            const FQuat BodyPose=Body->GetComponentQuat(), HeadPose=PigHead->GetComponentQuat();
            const FQuat Roll(Along({1.,0.}),UE_HALF_PI);
            Body->SetWorldRotation(Roll*BodyPose,false,nullptr,ETeleportType::TeleportPhysics);
            bFollowsRotation=PigHead->GetComponentQuat().Equals(Roll*HeadPose,1.e-4);
            Body->SetWorldRotation(BodyPose,false,nullptr,ETeleportType::TeleportPhysics);
        }
        Test(bFollowsRotation,TEXT("pig head inherits the rolling sphere's rotation"));
    }
    RaceTime=Items.Balls[0].Pig;
    ItemStep(.016);
    if(bRequireModels)
        Test(PigHead && !PigHead->IsVisible() && PigShell && !PigShell->IsVisible() &&
            Balls[0].Visual->IsVisible(),TEXT("pig head and shell expire and restore the marble skin"));
    Trigger(EBogItem::Banana);
    Test(Items.Balls[0].Banana==10. && Items.Balls[0].Confuse==13.,TEXT("banana and confusion"));
    Trigger(EBogItem::Puff);
    for(int32 I=0;I<3;++I) ApplyItem(0,Items.Placements[0]);
    Test(Items.Balls[0].PuffLayers==3 && Items.Balls[0].Puff==15.5,TEXT("puff stack and cap"));
    RaceTime=15.51;ItemMotion(0,.016);
    Test(Items.Balls[0].PuffLayers==0,TEXT("puff restores size"));
    Trigger(EBogItem::Jet);
    RaceTime=10.21;ItemMotion(0,.016);
    Test(Items.Balls[0].JetUntil>11.7 && Balls[0].Body->GetPhysicsLinearVelocity().SizeSquared()>1.,TEXT("delayed jet"));
    Trigger(EBogItem::Bubble);
    Items.Placements={Fixture(EBogItem::Pig,295.,630.)};
    ItemStep(.016);
    Test(Items.Balls[0].Bubble==0. && Items.Balls[0].Pig==0. && Items.Placements[0].bUsed,TEXT("bubble priority"));
    Trigger(EBogItem::Battery);
    Test(Items.Balls[0].bNextCooldown && CastItemSkill(0,1) &&
        FMath::IsNearlyEqual(Items.Balls[0].SkillReady[1],14.8),TEXT("battery shortens next successful cooldown"));
    Items.Balls[0].SkillReady[0]=18.;
    ApplyItem(0,Items.Placements[0]);
    Test(Items.Balls[0].SkillReady[0]==14.,TEXT("battery halves cooling main skill"));
    Trigger(EBogItem::Power);
    Test(Items.Balls[0].Power==17.,TEXT("power duration"));
    Trigger(EBogItem::Smash);
    const FVector Pursuit=Along((MapXY(Balls[5].Body->GetComponentLocation())-MapXY(Balls[0].Body->GetComponentLocation())).GetSafeNormal());
    Balls[5].Body->SetPhysicsLinearVelocity(Pursuit*(950.*Unit));
    RaceTime=10.26;ItemMotion(0,.016);
    const int32 Target=Items.Balls[0].SmashTarget;
    Test(Target==5,TEXT("smash acquires leading opponent"));
    Test(Balls[0].Body->GetPhysicsLinearVelocity().Dot(Pursuit)>950.*Unit,TEXT("smash closes on a moving leader"));
    if(Target!=INDEX_NONE)
    {
        ItemContact(0,Balls[Target].Body,FVector(1000.,0.,0.),FHitResult());
        Test(Items.Balls[0].SmashTarget==INDEX_NONE && Items.Balls[Target].SmashSlow>RaceTime,TEXT("smash hit ends dash"));
    }
    Trigger(EBogItem::Crash);
    Position(5,310.,731.,731.);
    for(int32 I=1;I<5;++I) Position(I,320.+25.*I,640.,640.);
    ItemMotion(0,.016);
    Test(Items.Balls[0].CrashJump==10.,TEXT("crash locks near leader"));
    RaceTime=10.66;ItemMotion(0,.016);
    Test(Items.Balls[0].CrashJump<0. && Items.Balls[5].CrashSlow>RaceTime,TEXT("crash lands and launches opponents"));
    Trigger(EBogItem::Candy);
    Test(Items.Balls[0].Attr[0]==FMath::Min(12,Initial[0].Attr[0]+1),TEXT("candy changes picker attributes"));
    const FVector Falling=Along({0.,1.})*158.+Machine->BoardNormal()*4.;
    for(int32 Side:{-1,1})
    {
        const FVector Lateral=Along({1.,0.})*(125.*Side);
        Trigger(EBogItem::Flip,Falling+Lateral);
        Test(Balls[0].Body->GetPhysicsLinearVelocity().Equals(Falling-Lateral,.02),
            TEXT("flip reverses only lateral velocity"));
        ItemStep(.016);
        Test(Balls[0].Body->GetPhysicsLinearVelocity().Equals(Falling-Lateral,.02),
            TEXT("flip is consumed and cannot reverse the same marble twice"));
    }

    Position(0,295.,660.,580.);Position(1,295.,650.,620.);
    Items.Placements={Fixture(EBogItem::Candy,295.,630.)};
    const int32 OtherWeight=Items.Balls[1].Attr[0];
    ItemStep(.016);
    Test(Items.Balls[1].Attr[0]==OtherWeight+1,TEXT("earliest swept contact wins"));
    Position(1,375.,650.,620.);
    Items.Stars={{FVector2D(295.,630.),9.6}};
    const int32 Before=Items.Points;
    ItemStep(.016);
    SettleItemRace();SettleItemRace();
    Test(Items.StarsWon==1 && Items.Points==Before+5,TEXT("owner star settles once"));
    ResetItemRound(true);
    Test(Items.Round==2 && Items.FreeLeft()==25 && Items.Points==Before+5,TEXT("advance preserves wallet and adds allowance"));
    UE_LOG(LogTemp,Display,TEXT("INFINITE AUDIT RESULT passed=%d total=%d"),Checks-Failed,Checks);
    return Failed==0;
}
#endif
