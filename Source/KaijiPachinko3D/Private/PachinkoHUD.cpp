#include "PachinkoGameMode.h"
#include "BogHudRightRail.h"
#include "BogWorkshopSkin.h"
#include "SBogMarbleWorkshop.h"
#include "SpringPortalCourse.h"
#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

#include "Components/SphereComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"

namespace
{
namespace Skin = BogWorkshopSkin;
using Skin::EArt;
using Skin::Gold;
const FLinearColor Panel=Skin::HudShade, White=Skin::Paper, Gray=Skin::Muted;
const FLinearColor Ink(.020f,.033f,.044f,.96f), Line(.15f,.20f,.25f,.98f), Mint(.30f,.88f,.65f);
const FLinearColor Tools[]={Mint,FLinearColor(.22f,.78f,1),FLinearColor(1,.49f,.14f),FLinearColor(.75f,.39f,1),FLinearColor(.25f,1,.54f),FLinearColor(1,.29f,.55f),FLinearColor(.36f,.67f,1),FLinearColor(1,.71f,.17f),FLinearColor(.25f,.91f,.77f)};
const TCHAR* Descs[]={TEXT("Directional wind field"),TEXT("Fixed round post"),TEXT("Rotatable long bar"),TEXT("Powered spring bumper"),TEXT("Triangular deflector"),TEXT("First touch: forward burst"),TEXT("First touch: slow zone"),TEXT("Four sided obstacle")};
const TCHAR* Keys[]={TEXT("Q"),TEXT("W"),TEXT("E"),TEXT("A"),TEXT("S"),TEXT("D"),TEXT("F"),TEXT("H")};
const TCHAR* CameraLabels[]={TEXT("AUTO DIRECTOR"),TEXT("FULL MACHINE"),TEXT("ORBIT"),TEXT("FOLLOW PICK")};
const TCHAR* Sectors[]={TEXT("BRASS PINS"),TEXT("ORBIT I"),TEXT("REBOUND FIELD"),TEXT("ORBIT II"),TEXT("SLIDING VANES"),TEXT("LAST PINS"),TEXT("RECEIVER")};

struct FMeasuredFateText : FCanvasTextItem
{
    using FCanvasTextItem::FCanvasTextItem;
    using FCanvasTextItem::GetTextSize;
};

void DrawFateEmblem(UCanvas& Canvas,FVector2D Center,float Radius,const FBogRogueCardDef& Card,float S)
{
    const FLinearColor Halo(Card.Accent.R*.50f,Card.Accent.G*.50f,Card.Accent.B*.50f,.8f);
    const FLinearColor Bright=FLinearColor::LerpUsingHSV(Card.Accent,White,.30f);
    auto Stroke=[&](FVector2D A,FVector2D B,FLinearColor Color,float Width){
        Canvas.K2_DrawLine(Center+A*Radius,Center+B*Radius,Width*S,Color);
    };
    auto Ellipse=[&](double X,double Y,double Angle,FLinearColor Color,float Width){
        const double Cs=FMath::Cos(Angle),Sn=FMath::Sin(Angle);
        auto Point=[&](double T){const double U=X*FMath::Cos(T),V=Y*FMath::Sin(T);return FVector2D(Cs*U-Sn*V,Sn*U+Cs*V);};
        for(int32 I=0;I<32;++I) Stroke(Point(I*UE_TWO_PI/32.),Point((I+1)*UE_TWO_PI/32.),Color,Width);
    };
    Ellipse(1.,1.,0.,Halo,1.f);
    if(Card.Id==16){
        const FVector2D Top(0,-.76),East(.67,-.36),CenterPt(0,.02),West(-.67,-.36);
        const FVector2D Foot(0,.79),Left(-.67,.40),Right(.67,.40);
        const FVector2D Edge[][2]={{Top,East},{East,CenterPt},{CenterPt,West},{West,Top},
            {West,Left},{East,Right},{Left,Foot},{Foot,Right},{CenterPt,Foot}};
        for(const auto& Pair:Edge){Stroke(Pair[0],Pair[1],Halo,8.f);Stroke(Pair[0],Pair[1],Bright,3.4f);}
    }else if(Card.Id==10 || Card.Id==15 || Card.Id==25){
        Ellipse(.84,.44,-.28,Bright,3.1f);Ellipse(.46,.23,-.28,Card.Accent,2.5f);
        Stroke({-.07,-.78},{-.07,-.26},Bright,2.4f);Stroke({-.20,-.37},{-.07,-.22},Bright,2.4f);Stroke({.06,-.37},{-.07,-.22},Bright,2.4f);
    }else{
        Ellipse(.80,.34,Card.bDebuff?-.57:.57,Bright,2.4f);
        Ellipse(.79,.34,Card.bDebuff?.57:-.57,Halo,2.0f);
        const FVector2D Core[]={{0,-.47},{.39,0},{0,.47},{-.39,0}};
        for(int32 I=0;I<4;++I){Stroke(Core[I],Core[(I+1)%4],Bright,3.5f);Stroke(Core[I]*1.56,Core[I]*1.81,Card.Accent,2.4f);}
    }
}
}

UTexture2D* APachinkoHUD::FateIllustration(int32 CardId)
{
    if(CardId<=0 || CardId>BogRogueCardCount) return nullptr;
    if(FateIllustrations.IsEmpty()) FateIllustrations.SetNum(BogRogueCardCount+1);
    if(!FateArtRequested[CardId]){
        FateArtRequested[CardId]=true;
        const FString Path=FPaths::ProjectContentDir()/TEXT("FateCards")/FString::Printf(TEXT("%02d.jpg"),CardId);
        if(FPaths::FileExists(Path)) FateIllustrations[CardId]=FImageUtils::ImportFileAsTexture2D(Path);
    }
    return FateIllustrations[CardId];
}

void APachinkoHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* M=GetWorld()->GetAuthGameMode<APachinkoGameMode>();
    auto* PC=GetOwningPlayerController();
    if(!M || !Canvas || !GEngine || !PC) return;
    if(M->SpringPortalCourse)
    {
        DrawSpringPortalCourse(*M->SpringPortalCourse,*PC);
        return;
    }
    if(M->Runners.IsEmpty() || !M->GetMachine()) return;
    if(M->WorkshopScreen || M->CourseEditorScreen)return;
    const auto* Course=M->GetMachine();
    const float W=Canvas->SizeX,H=Canvas->SizeY;
    const bool Build=M->Phase==EBogRacePhase::Build, Count=M->Phase==EBogRacePhase::Countdown;
    const bool bOverview=M->CameraMode==1 || M->CameraMode==2;
    const bool bWholeCabinet=M->CameraMode==1 || (M->CameraMode==2 && M->OrbitZoom>=.60);
    const bool Running=M->Phase==EBogRacePhase::Racing, Done=M->Phase==EBogRacePhase::Results;
    FVector NudgeTarget;
    const bool bCrownNudgeReady=Running && M->CrownNudgeTarget(NudgeTarget);
    const bool bCrownSkillReady=Running && M->Skill.Phase==EBogSkillPhase::Ready
        && M->RaceTime<M->CrownSkillNoticeUntil;
    const bool bShowFate=!M->Items.bEnabled && !M->bRogueOff;
    const bool bDraftSkill=!M->Items.bEnabled && Done && !M->RogueChoices[0] && M->SkillChoices[0];
    const bool bDraft=!M->Items.bEnabled && Done && (M->RogueChoices[0] || bDraftSkill);
    const int32 FateId=M->Items.bEnabled?0:Running?M->Rogue.Card:(Build||Count)?M->RoguePending:0;
    const bool bLive=Running && M->Rogue.Hits && M->RaceTime<M->Rogue.Until;
    const int32 CarrierIndex=Running?M->Rogue.Owner:M->Selected;
    struct FFateTileEntry {int32 Id; const TCHAR* State; bool bActive;};
    TArray<FFateTileEntry,TInlineAllocator<FBogHudRightRail::MaxVisibleFate>> FateTiles;
    if(FateId) FateTiles.Add({FateId,Build?TEXT("下局携带"):Count?TEXT("待发车"):
        bLive?TEXT("生效中"):M->Rogue.Hits?TEXT("已触发"):TEXT("待触发"),bLive});
    static const bool bFatePreview=FParse::Param(FCommandLine::Get(),TEXT("BogFateLayoutPreview"));
    const bool bPreview=M->bVideo && bFatePreview && Running && FateId;
    if(bPreview) for(int32 Id:{1,4,8,11,14,19,30}){
        if(Id!=FateId && FateTiles.Num()<FBogHudRightRail::MaxVisibleFate) FateTiles.Add({Id,TEXT("待触发"),false});
    }
    const int32 SkillId=M->Items.bEnabled?0:Running?M->Skill.Card:(Build||Count)?M->SkillPending:0;
    const FBogHudRightRail Rail(W,H,FateTiles.Num(),bShowFate,SkillId?82.f:0.f);
    const float S=Rail.Scale;
    if(M->FinaleSpringPortalCourse && PC->PlayerCameraManager &&
        (bOverview || Course->Coordinate(PC->PlayerCameraManager->GetCameraLocation()).Y>Course->CrownFinishStart()))
        DrawSpringPortalWind(*M->FinaleSpringPortalCourse,*PC,S);
    const bool Compact=W/H<1.43;
    const float G=Rail.Gutter,LeftW=(Compact?170:220)*S,RightW=Rail.Width;
    const float Bottom=H-52*S;
    auto R=[&](float X,float Y,float A,float B,FLinearColor C){DrawRect(C,X,Y,A,B);};
    const auto Art=[&](EArt Type,float X,float Y,float Width,float Height,FLinearColor Base=FLinearColor::Transparent)
    {
        Skin::Draw(*Canvas,Type,{{X,Y},{X+Width,Y+Height}},S,Base);
    };
    const auto DrawFrame=[&](float X,float Y,float Width,float Height)
    {
        Art(EArt::HudFrame,X,Y,Width,Height,Panel);
    };
    auto T=[&](const FString& Text,float X,float Y,FLinearColor C,float Size=1.f,bool B=false)
    {
        bool Wide=false;for(TCHAR Ch:Text)if(Ch>127){Wide=true;break;}
        if(!Wide){DrawText(Text,C,X,Y,B?GEngine->GetLargeFont():GEngine->GetMediumFont(),S*Size,false);return;}
        if(!WorkshopCanvasFont){
            WorkshopCanvasFont=NewObject<UFont>(this);
            WorkshopCanvasFont->FontCacheType=EFontCacheType::Runtime;
        }
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Text),BogWorkshopFont(FMath::Max(8,FMath::RoundToInt(S*Size*(B?18.f:12.f)))),C);
        // Canvas requires a UFont owner even when using a filename-based Slate typeface.
        Item.Font=WorkshopCanvasFont;
        Canvas->DrawItem(Item);
    };
    auto TextIn=[&](FString Text,FBox2D Box,float FontPixels,FLinearColor Color,int32 MaxLines=1,bool bCentered=false,int32 MinPixels=7){
        if(Text.IsEmpty() || Box.GetSize().X<4. || Box.GetSize().Y<5.) return;
        if(!WorkshopCanvasFont){WorkshopCanvasFont=NewObject<UFont>(this);WorkshopCanvasFont->FontCacheType=EFontCacheType::Runtime;}
        const float DPI=FMath::Max(.1f,Canvas->GetDPIScale());
        const double BW=Box.GetSize().X-2.;
        for(int32 Px=FMath::Max(MinPixels,FMath::RoundToInt(FontPixels));Px>=MinPixels;--Px){
            FMeasuredFateText Item(FVector2D::ZeroVector,FText::FromString(TEXT("国")),BogWorkshopFont(Px),Color);
            Item.Font=WorkshopCanvasFont;
            const double LH=Item.GetTextSize(DPI).Y/DPI;
            if(LH<1. || LH>Box.GetSize().Y) continue;
            auto LineWidth=[&](const FString& LineText){Item.Text=FText::FromString(LineText);return Item.GetTextSize(DPI).X/DPI;};
            const int32 Capacity=FMath::Clamp(FMath::FloorToInt((Box.GetSize().Y+1.)/(LH+1.)),1,MaxLines);
            FString Rest=Text;
            TArray<FString,TInlineAllocator<3>> Lines;
            for(int32 I=0;I<Capacity && !Rest.IsEmpty();++I){
                int32 Lo=1,Hi=Rest.Len(),Fit=0;
                const bool bLast=I+1==Capacity;
                while(Lo<=Hi){
                    const int32 Mid=(Lo+Hi)/2;
                    const FString Candidate=Rest.Left(Mid)+(bLast&&Px==MinPixels&&Mid<Rest.Len()?TEXT("…"):TEXT(""));
                    if(LineWidth(Candidate)<=BW){Fit=Mid;Lo=Mid+1;}else Hi=Mid-1;
                }
                if(!Fit) break;
                Lines.Add(Rest.Left(Fit)+(bLast&&Px==MinPixels&&Fit<Rest.Len()?TEXT("…"):TEXT("")));
                Rest.RightChopInline(Fit);Rest.TrimStartInline();
            }
            if(Lines.IsEmpty() || (!Rest.IsEmpty()&&Px>MinPixels)) continue;
            double Y=Box.Min.Y+(Box.GetSize().Y-(Lines.Num()*LH+Lines.Num()-1))*.5;
            for(const FString& LineText:Lines){
                const double X=Box.Min.X+(bCentered?(Box.GetSize().X-LineWidth(LineText))*.5:0.);
                Item.Text=FText::FromString(LineText);Item.Position=FVector2D(X,Y);Canvas->DrawItem(Item);Y+=LH+1.;
            }
            return;
        }
    };
    auto ArtIn=[&](const FBogRogueCardDef& Card,FBox2D Box){
        if(auto* Texture=FateIllustration(Card.Id);Texture&&Texture->GetResource()){
            FCanvasTileItem Tile(Box.Min,Texture->GetResource(),Box.GetSize(),FLinearColor::White);
            Tile.BlendMode=SE_BLEND_Opaque;Canvas->DrawItem(Tile);
        }else{
            R(Box.Min.X,Box.Min.Y,Box.GetSize().X,Box.GetSize().Y,Ink);
            DrawFateEmblem(*Canvas,Box.GetCenter(),FMath::Min(Box.GetSize().X,Box.GetSize().Y)*.40f,Card,S);
        }
    };
    if(Build && !bOverview){
        float MX=0.f,MY=0.f;
        const bool bMouse=PC->GetMousePosition(MX,MY);
        const auto Entry=[&](float X,float Width,const TCHAR* Title,const TCHAR* Subtitle,const TCHAR* Key,FLinearColor Accent){
            const bool bHover=bMouse && FBox2D({X,16*S},{X+Width,70*S}).IsInside({MX,MY});
            Art(bHover?EArt::ButtonHover:EArt::Primary,X,16*S,Width,54*S,Panel);
            TextIn(Title,{{X+14*S,20*S},{X+Width-47*S,46*S}},19*S,Accent);
            TextIn(Key,{{X+Width-42*S,22*S},{X+Width-10*S,44*S}},14*S,Gray,1,true);
            TextIn(Subtitle,{{X+14*S,46*S},{X+Width-10*S,66*S}},13*S,White);
        };
        Entry(W*.5f-248*S,288*S,TEXT("自定义我的小球"),TEXT("涂装、名字和属性"),TEXT("F7"),Gold);
        Entry(W*.5f+48*S,200*S,TEXT("赛道工坊"),TEXT("摆放机关、保存与试跑"),TEXT("F9"),Skin::Mint);
    }

    int32 HoverFate=INDEX_NONE;
    if(bShowFate){
        const float HeadX=Rail.FateRight-Rail.FateHeaderWidth;
        if(!Rail.FateCount){
            DrawFrame(HeadX,G,Rail.FateHeaderWidth,Rail.FateHeight);
            R(HeadX,G,Rail.FateHeaderWidth,2*S,Gold);
            TextIn(TEXT("命运卡"),{{HeadX+8*S,G+5*S},{Rail.FateRight-6*S,G+26*S}},15*S,Gold);
            TextIn(Done?TEXT("从下方选一张带入下局"):TEXT("未携带 · 完赛后选牌"),
                {{HeadX+8*S,G+27*S},{Rail.FateRight-6*S,G+48*S}},13*S,Gray);
        }else{
            const float P=Rail.FateScale,HeadH=FBogHudRightRail::FateHeaderHeight*S;
            const float SplitX=HeadX+Rail.FateHeaderWidth*.46f;
            DrawFrame(HeadX,G,Rail.FateHeaderWidth,HeadH);
            R(HeadX,G,Rail.FateHeaderWidth,1.5f*S,Gold);
            TextIn(FString::Printf(TEXT("命运卡  %d"),Rail.FateCount),
                {{HeadX+7*S,G+2*S},{SplitX,G+HeadH-2*S}},14*S,Gold);
            const FString HeadInfo=bPreview?TEXT("七张排版预览"):M->Runners.IsValidIndex(CarrierIndex)?
                FString(M->Runners[CarrierIndex].ShortLabel()):FString();
            TextIn(HeadInfo,{{SplitX+3*S,G+2*S},{Rail.FateRight-5*S,G+HeadH-2*S}},12*S,Gray,1,true);
            float MX=0.f,MY=0.f;
            const bool bMouse=!M->bVideo && PC->GetMousePosition(MX,MY);
            for(int32 I=0;I<Rail.FateCount;++I){
                const auto& Entry=FateTiles[I];const auto& Card=BogRogueCard(Entry.Id);
                const FBox2D B=Rail.FateTile(I);
                const float X=B.Min.X,Y=B.Min.Y,BW=B.GetSize().X,BH=B.GetSize().Y;
                if(bMouse && B.IsInside(FVector2D(MX,MY))) HoverFate=I;
                const FLinearColor Rim=Entry.bActive||HoverFate==I?Card.Accent:FLinearColor(.47f,.34f,.18f,1.f);
                R(X,Y,BW,BH,Rim);
                R(X+P,Y+P,BW-2*P,BH-2*P,FLinearColor(.014f,.024f,.044f,1.f));
                const float ImageSize=76*P, ImageX=X+(BW-ImageSize)*.5f;
                ArtIn(Card,{{ImageX,Y+3*P},{ImageX+ImageSize,Y+79*P}});
                TextIn(FString(Card.Name).RightChop(3),{{X+3*P,Y+81*P},{X+BW-3*P,Y+114*P}},9*S,White,2,true,6);
                const FLinearColor StatusInk=Entry.bActive?FLinearColor(.08f,.25f,.24f,1.f):Ink;
                R(X+3*P,Y+116*P,BW-6*P,30*P,StatusInk);
                TextIn(Entry.State,{{X+3*P,Y+116*P},{X+BW-3*P,Y+146*P}},9*S,Entry.bActive?Mint:Gray,1,true,6);
            }
        }
    }

    const auto& ActiveSkill=M->Skill;
    const bool bAimSkill=Running && ActiveSkill.Phase==EBogSkillPhase::Aiming;
    if(SkillId){
        const auto& Card=BogSkillCard(SkillId);
        const bool Used=ActiveSkill.Phase==EBogSkillPhase::Used;
        const bool Active=ActiveSkill.Phase==EBogSkillPhase::Active;
        const FLinearColor Rim=Used?Gray:bAimSkill?Gold:Card.Accent;
        const float BW=Rail.Width,BH=75*S,BX=Rail.FateRight-BW;
        const float BY=FMath::Min(Bottom-BH-6*S,Rail.BelowFate-82*S);
        const auto LineBox=[&](float Y,float Until){return FBox2D({BX+9*S,BY+Y*S},{BX+BW-7*S,BY+Until*S});};
        DrawFrame(BX,BY,BW,BH);R(BX,BY,3*S,BH,Rim);
        TextIn(FString::Printf(TEXT("技能 %02d  %s"),SkillId,Card.Name),LineBox(4,23),15*S,Rim);
        FString State=TEXT("下局携带 · 开赛后主动释放"), Help=Card.Action;
        if(Running){
            if(Used) State=ActiveSkill.Charge?TEXT("持卡球已离场"):TEXT("已使用 · 0/1");
            else if(bAimSkill){
                if(Card.bNeedsTarget && M->Runners.IsValidIndex(ActiveSkill.Target))
                    State=FString::Printf(TEXT("目标：%s  %.1f 秒"),M->Runners[ActiveSkill.Target].ShortLabel(),FMath::Max(0.,2.5-M->RaceTime+ActiveSkill.At));
                else if(SkillId==21) State=ActiveSkill.Side>0?TEXT("吸引 · Q 切换磁极"):TEXT("排斥 · Q 切换磁极");
                else if(SkillId==2) State=ActiveSkill.Side>0?TEXT("右移 · ← → 选方向"):TEXT("左移 · ← → 选方向");
                else State=ActiveSkill.bAimPoint?TEXT("落点已选 · Q 切换"):TEXT("请选择有效落点");
                Help=Card.bNeedsTarget?TEXT("Q 换目标 · 左键确认 · Esc 取消"):TEXT("空格或左键确认 · Esc 取消");
            }else if(Active){
                State=FString::Printf(TEXT("生效中 · %.1f 秒"),FMath::Max(0.,ActiveSkill.Until-M->RaceTime));
                if(SkillId==9 && !ActiveSkill.bSecondUsed)
                    Help=M->RaceTime>=ActiveSkill.At+.7?TEXT("再按空格，释放第二档"):TEXT("第二档准备中");
            }else State=TEXT("可用 1/1 · 空格释放");
        }
        TextIn(State,LineBox(24,43),13*S,White);
        const bool HasNotice=Running && ActiveSkill.EffectStep>M->RaceTime;
        if(bCrownSkillReady) Help=TEXT("终盘可用 · 空格释放");
        TextIn(HasNotice?M->Status:Help,LineBox(44,61),12*S,HasNotice?M->StatusColor:bCrownSkillReady?Gold:Gray);
        TextIn(bAimSkill?Card.Action:Card.Condition,LineBox(60,74),10*S,Gray);
    }
    if(Running && (bAimSkill || ActiveSkill.Phase==EBogSkillPhase::Active) && M->RogueAlive(ActiveSkill.Owner)){
        const auto& Card=BogSkillCard(ActiveSkill.Card);
        const auto Project=[&](const FVector& V,FVector2D& Screen){
            return PC->ProjectWorldLocationToScreen(V+FVector(4,0,0),Screen);
        };
        const auto Ring=[&](const FVector& V,double Radius,const FLinearColor& EffectColor,bool Dashed=false){
            FVector2D Center;
            if(!Project(V,Center))return;
            for(int32 I=0;I<32;++I){
                if(Dashed && I%2)continue;
                const double A=I*UE_TWO_PI/32.,B=(I+1)*UE_TWO_PI/32.;
                const FVector2D P=Center+FVector2D(FMath::Cos(A),FMath::Sin(A))*Radius*S;
                const FVector2D Q=Center+FVector2D(FMath::Cos(B),FMath::Sin(B))*Radius*S;
                DrawLine(P.X,P.Y,Q.X,Q.Y,EffectColor,1.7f*S);
            }
        };
        const auto Link=[&](const FVector& A,const FVector& B,const FLinearColor& EffectColor){
            FVector2D P,Q;if(Project(A,P)&&Project(B,Q))DrawLine(P.X,P.Y,Q.X,Q.Y,EffectColor,2*S);
        };
        const FVector P=M->Balls[ActiveSkill.Owner].Body->GetComponentLocation();
        const int32 Id=ActiveSkill.Card;
        if(bAimSkill){
            if(Card.bNeedsTarget)for(int32 I=0;I<M->Balls.Num();++I){
                if(I==ActiveSkill.Owner || !M->RogueAlive(I))continue;
                const bool Valid=M->SkillValidTarget(I);
                const FVector Q=M->Balls[I].Body->GetComponentLocation();
                Ring(Q,I==ActiveSkill.Target?13.:9.,Valid?Gold:FLinearColor(.97f,.31f,.31f),!Valid);
                if(I==ActiveSkill.Target && Valid)Link(P,Q,Gold);
            }
            if(Card.bNeedsLocation && ActiveSkill.bAimPoint){Ring(ActiveSkill.Location,18.,Gold);Link(P,ActiveSkill.Location,Gold);}
            if(Id==2)Link(P,P+FVector(0,-ActiveSkill.Side*42.,0),Gold);
            if(Id==21)Ring(P,35.,Gold);
        }else{
            FVector Point=P;
            if(M->RogueAlive(ActiveSkill.Target)){
                Point=M->Balls[ActiveSkill.Target].Body->GetComponentLocation();
                if(Id==10||Id==14||Id==20)Link(P,Point,Card.Accent);
            }
            if(Id==5)Ring(ActiveSkill.Ghost,8.,Card.Accent);
            if(Id==19||Id==22||Id==23||Id==24||Id==25||Id==27||Id==28||Id==29)Point=ActiveSkill.Location;
            if(Id==26)Point=Course->RacePort(ActiveSkill.Layer,false);
            if(Id==19||Id==23){
                const FVector U(0,-1,0),D(.104528463,0,-.994521895);
                const double L=Id==23?45.:25.,A=Id==23?21.:29.;
                const auto V1=Point-D*L-U*A,V2=Point-D*L+U*A,V3=Point+D*L+U*A,V4=Point+D*L-U*A;
                Link(V1,V2,Card.Accent);Link(V2,V3,Card.Accent);Link(V3,V4,Card.Accent);Link(V4,V1,Card.Accent);
                if(Id==23){Link(V1,V3,Card.Accent);Link(V4,V2,Card.Accent);}
            }
            if(Id==25||Id==29)Link(ActiveSkill.From,Point,Card.Accent);
            if(Id==27){
                FVector L,Rp;
                if(Course->SkillFork(Point,L,Rp)){Ring(L,12.,Card.Accent);Ring(Rp,12.,Gold);Link(L,Rp,Card.Accent);}
            }
            Ring(Point,Id==30?55.:Id==21?39.:Id==24?26.:Id==26?9.:13.,Id==26?Gold:Card.Accent);
        }
    }
    if(Running && M->Rogue.Card){
        const auto& Card=BogRogueCard(M->Rogue.Card);
        const auto& Fx=M->Rogue;
        auto Project=[&](const FVector& V,FVector2D& P){return PC->ProjectWorldLocationToScreen(V+FVector(3,0,0),P);};
        auto Ring=[&](FVector2D P,float Radius,FLinearColor Color){
            for(int I=0;I<24;++I){const double A=I*UE_TWO_PI/24.,B=(I+1)*UE_TWO_PI/24.;
                Canvas->K2_DrawLine(P+FVector2D(FMath::Cos(A),FMath::Sin(A))*Radius,
                    P+FVector2D(FMath::Cos(B),FMath::Sin(B))*Radius,1.8*S,Color);}
        };
        for(const auto& Trap:Fx.Traps){FVector2D P;if(Project(Trap.Point,P))Ring(P,(Fx.Card==27?23:10)*S,Card.Accent);}
        auto HasBody=[&](int32 I){return M->Balls.IsValidIndex(I)&&IsValid(M->Balls[I].Body);};
        if(Fx.bArmed && Fx.Card==7 && HasBody(Fx.Owner)){FVector2D P;if(Project(M->Balls[Fx.Owner].Body->GetComponentLocation(),P))Ring(P,17*S,Card.Accent);}
        if(Fx.Hits && HasBody(Fx.Target) && (M->RaceTime<Fx.Until || M->RaceTime-Fx.At<.68)){
            FVector2D A,B;
            const FVector Body=M->Balls[Fx.Target].Body->GetComponentLocation();
            const FVector Origin=(Fx.Card==2 || Fx.Card==5 || Fx.Card==20)?Fx.From:Body;
            const bool bA=Project(Origin,A);
            const bool bLink=Fx.Partner!=INDEX_NONE || Fx.Card==5 || Fx.Card==6 || Fx.Card==10 || Fx.Card==13 ||
                Fx.Card==25 || Fx.Card==26 || Fx.Card==28 || Fx.Card==29;
            const FVector End=(Fx.Card==4 || Fx.Card==18 || Fx.Card==23)&&HasBody(Fx.Partner)?M->Balls[Fx.Partner].Body->GetComponentLocation():Fx.To;
            if(bA){
                const float Radius=(15+FMath::Clamp(float(M->RaceTime-Fx.At),0.f,.75f)*36)*S;
                Ring(A,Radius,Card.Accent);
                if(bLink&&Project(End,B)){
                    if(Fx.Card==29) Canvas->K2_DrawLine(B-FVector2D(19*S,0),B+FVector2D(19*S,0),4*S,Card.Accent);
                    else Canvas->K2_DrawLine(A,B,2.6*S,Card.Accent);
                }
            }
        }
    }

    if(M->bFeedback){
        const auto& Fx=M->FX;
        // Mark the event next to its world position. HUD stays stable while the camera kicks.
        int shown=0;
        for(int i=Fx.Labels.Num()-1;i>=0&&shown<3;--i){
            const auto& Q=Fx.Labels[i];
            const double u=FMath::Clamp((M->Clock-Q.Start)/Q.Life,0.,1.);
            FVector2D P;
            if(!PC->ProjectWorldLocationToScreen(Q.At+FVector(0,0,17.+21.*u),P))continue;
            const float bw=(14.+8.3*Q.Text.Len())*S,bh=19.0f*S;
            if(P.X-bw*.5<G+LeftW+5*S||P.X+bw*.5>W-G-10*S||P.Y<136*S||P.Y>Bottom-36*S)continue;
            const float A=FMath::Min(1.,(1.-u)*3.1);
            P.Y-=50.*S+shown*7.*S;
            const float x=P.X-bw*.5,y=P.Y-bh;
            R(x,y,bw,bh,FLinearColor(.018,.026,.034,.80*A));
            R(x,y,2*S,bh,FLinearColor(Q.Color.R,Q.Color.G,Q.Color.B,A));
            T(Q.Text,x+7*S,y+2*S,FLinearColor(Q.Color.R,Q.Color.G,Q.Color.B,A),.90f);
            ++shown;
        }
        if(Running&&M->Clock-Fx.GoAt<.85){
            const float A=FMath::Clamp(float((.85-(M->Clock-Fx.GoAt))*4.),0.f,1.f);
            const float gw=178*S,x=(W-gw)*.5f,y=105*S;
            R(x,y,gw,39*S,FLinearColor(.014,.043,.046,.90*A));R(x,y,gw,2*S,FLinearColor(.26,.95,.71,A));
            T(TEXT("G A T E   O P E N"),x+15*S,y+9*S,FLinearColor(.34,1.,.78,A),1.55f,true);
        }
        if(Running&&M->Winner!=INDEX_NONE&&M->Clock-Fx.CrownAt<3.1){
            const auto& Win=M->Runners[M->Winner];
            const double u=FMath::Clamp((M->Clock-Fx.CrownAt)/.42,0.,1.);
            const float k=1.-FMath::Pow(1.-u,3.);
            const float A=FMath::Clamp(float((3.1-(M->Clock-Fx.CrownAt))*4.),0.f,1.f);
            const float bw=342*S,bh=88*S,x=(W-bw)*.5f,y=(45.f+12.f*k)*S;
            const float bar=bw*k;
            R(x,y,bw,bh,FLinearColor(.048,.025,.010,.94*A));
            R(x+(bw-bar)*.5f,y,bar,2.4*S,FLinearColor(1,.67,.24,A));
            R(x,y+bh-1.3*S,bw,1.3*S,FLinearColor(.55,.32,.085,.72*A));
            const FVector2D diamond(x+23*S,y+22*S);
            for(int i=0;i<4;++i){const double aa=(i+.5)*UE_HALF_PI,bb=(i+1.5)*UE_HALF_PI;
                Canvas->K2_DrawLine(diamond+FVector2D(FMath::Cos(aa),FMath::Sin(aa))*7*S,diamond+FVector2D(FMath::Cos(bb),FMath::Sin(bb))*7*S,2*S,FLinearColor(1,.66,.28,A));}
            T(TEXT("C R O W N   C L A I M E D"),x+39*S,y+12*S,FLinearColor(1,.72,.35,A),.95f);
            T(FString::Printf(TEXT("%s    %.2fs"),Win.Label(),Win.FinishTime),x+18*S,y+31*S,FLinearColor(Win.Color.R,Win.Color.G,Win.Color.B,A),1.81f,true);
            T(Win.Motto.IsEmpty()?FString(TEXT("THE FIELD IS STILL RACING")):Win.Motto,x+19*S,y+66*S,FLinearColor(.91,.83,.68,A),.81f);
        }
    }

    if (Build && !M->Items.bEnabled && !Compact && !bWholeCabinet)
    {
        for (int32 I=0;I<Course->Slots.Num();++I)
        {
            FVector2D P;
            if (!PC->ProjectWorldLocationToScreen(Course->Slots[I].Center+FVector(0,0,4),P)) continue;
            if (P.X<G+LeftW+8*S || P.X>W-G-RightW-2*S || P.Y<32*S || P.Y>Bottom-10*S) continue;
            const bool Active=I==M->Slot || I==M->Hover;
            const auto Prop=M->Props[I].Kind;
            const FLinearColor C=Active?Gold:(Prop==EBogProp::Empty?FLinearColor(.43f,.75f,.81f):Tools[int32(Prop)]);
            R(P.X-11*S,P.Y-9*S,23*S,18*S,Panel);
            R(P.X-11*S,P.Y+8*S,23*S,1.4f*S,C);
            T(FString::Printf(TEXT("%02d"),I+1),P.X-6.2f*S,P.Y-5.8f*S,C,.75f);
        }
    }
    FVector ViewEye;
    FRotator ViewRotation;
    PC->GetPlayerViewPoint(ViewEye,ViewRotation);
    if (Running && !bWholeCabinet)
    {
        TArray<FVector2D> BallTags;
        for (int32 I=0;I<M->Balls.Num();++I)
        {
            const auto& A=M->Balls[I];
            const auto& B=M->Runners[A.Runner];
            if (A.Runner==M->Selected || !IsValid(A.Body) || B.Rank || B.bDNF) continue;
            FVector2D P;
            const FVector At=A.Body->GetComponentLocation();
            if (!PC->ProjectWorldLocationToScreen(At,P) || Course->IsCabinetOccluding(ViewEye,At)) continue;
            if (P.X<G+LeftW || P.X>W-96*S || P.Y<63*S || P.Y>Bottom-19*S) continue;
            const bool Strong=A.Runner==M->Leader || A.Runner==M->Selected;
            const float X=P.X+7*S, Y=P.Y-(Strong?19:14)*S;
            if (!Strong && BallTags.ContainsByPredicate([&](FVector2D Q){return FMath::Abs(Q.X-X)<43*S && FMath::Abs(Q.Y-Y)<18*S;})) continue;
            BallTags.Add(FVector2D(X,Y));
            const float Width=(Strong?(B.CustomName.IsEmpty()?61:89):22)*S;
            R(X,Y,Width,16*S,Panel);
            R(X,Y,2*S,16*S,B.Color);
            T(Strong?(FString::FromInt(I+1)+TEXT(" ")+B.ShortLabel()):FString::FromInt(I+1),X+5*S,Y+1.5f*S,B.Color,Strong?.80f:.74f);
        }
    }

    constexpr float RosterRowHeight=18.f;
    const float RosterHeight=(137+M->Runners.Num()*RosterRowHeight)*S;
    Art(EArt::Roster,G,G,LeftW,RosterHeight,Panel);
    TextIn(TEXT("王冠短赛"),{{G+13*S,G+9*S},{G+LeftW-9*S,G+46*S}},26*S,White);
    TextIn(TEXT("实时排行榜"),{{G+14*S,G+49*S},{G+LeftW-9*S,G+67*S}},13*S,Gold);
    R(G+13*S,G+71*S,LeftW-26*S,S,Line);
    T(Build?TEXT("赛前准备"):Count?TEXT("等待发车"):
        FString::Printf(TEXT("%05.2f 秒  /  %d 已完赛"),M->RaceTime,M->Finishers.Num()),
        G+14*S,G+83*S,White,1.02f);
    T(TEXT("参赛弹珠"),G+14*S,G+110*S,Gray,.79f);
    if (!Compact) T(TEXT("赛段"),G+145*S,G+110*S,Gray,.79f);
    TArray<int32> List;
    for(int32 I=0;I<M->Runners.Num();++I) List.Add(I);
    if (Running || Done)
        List.StableSort([&](int32 A,int32 B)
        {
            const auto& X=M->Runners[A]; const auto& Y=M->Runners[B];
            if (X.Rank || Y.Rank) return X.Rank && (!Y.Rank || X.Rank<Y.Rank);
            return X.Progress>Y.Progress;
        });
    for (int32 I=0;I<List.Num();++I)
    {
        const int32 Id=List[I];
        const auto& A=M->Runners[Id];
        const float Y=G+(131+I*RosterRowHeight)*S;
        const bool Front=Id==M->Leader && !A.Rank && Running;
        const bool bHighlighted=Id==M->Selected || A.Rank==1 || Front;
        if(bHighlighted || I%2==0)
            Art(bHighlighted?EArt::RosterSelected:EArt::RosterRow,G+5*S,Y,LeftW-10*S,17*S,
                bHighlighted?FLinearColor(.060f,.135f,.075f,.95f):FLinearColor::Transparent);
        R(G+12*S,Y+4*S,4*S,10*S,A.Color);
        const int32 Place=A.Rank?A.Rank:(Running||Done)?I+1:Id+1;
        T(FString::Printf(TEXT("%d   %s"),Place,A.ShortLabel()),G+23*S,Y+1*S,White,.90f);
        if (A.Rank){
            const FString Time=A.Rank>1 && Running && M->Runners.IsValidIndex(M->Winner)?
                FString::Printf(TEXT("+%.2fs"),A.FinishTime-M->Runners[M->Winner].FinishTime):
                FString::Printf(TEXT("%.2fs"),A.FinishTime);
            TextIn(Time,{{G+(Compact?99:136)*S,Y+1*S},{G+LeftW-8*S,Y+17*S}},12*S,A.Color,2);
        }
        else if (!Compact)
            for (int32 D=0;D<7;++D)
                R(G+(144+D*9)*S,Y+5*S,6*S,6*S,A.Stage>=D?A.Color:FLinearColor(.15f,.16f,.17f));
    }

    if(Running || Count){
        const int runner=M->LockedCameraRunner!=INDEX_NONE?M->LockedCameraRunner:
            M->CameraMode==3?M->Selected:M->Leader;
        const int act=M->Runners.IsValidIndex(runner)?FMath::Clamp(M->Runners[runner].Stage,0,6):0;
        const double y=M->Runners.IsValidIndex(runner)?M->Runners[runner].Progress/.49:0;
        const int cell=Course->CellAt(y);
        const float x=G,top=G+RosterHeight+9*S;
        const TCHAR* Hint=Course->CellHint(cell);
        const float PanelHeight=(Hint?119.f:97.f)*S;
        const float ProgressY=top+PanelHeight-25*S;
        DrawFrame(x,top,LeftW,PanelHeight);
        T(FString::Printf(TEXT("ACT %02d / 07"),act+1),x+12*S,top+8*S,Gold,.88f);
        T(Course->Zone(act),x+12*S,top+27*S,White,1.f);
        const FString Caption=FString::Printf(TEXT("%02d/%02d  %s"),cell+1,Course->CellCount(),Course->CellDisplayName(cell));
        TextIn(Caption,{{x+12*S,top+46*S},{x+LeftW-9*S,top+70*S}},Hint?16*S:13*S,White);
        if(Hint) TextIn(Hint,{{x+12*S,top+69*S},{x+LeftW-9*S,top+90*S}},12*S,Gray,1,false,9);
        Art(EArt::ProgressTrack,x+12*S,ProgressY,LeftW-24*S,4*S,Ink);
        for(int i=0;i<M->Runners.Num();++i){
            float pos=float(FMath::Clamp((M->Runners[i].Progress/.49)/Course->GoalDistance(),0.,1.));
            R(x+11*S+(LeftW-26*S)*pos,ProgressY+(5+(i%3)*4)*S,4*S,3*S,M->Runners[i].Color);}
        Art(EArt::ProgressFill,x+12*S,ProgressY,(LeftW-24*S)*FMath::Clamp(y/Course->GoalDistance(),0.,1.),4*S,Gold);

        if(Running){
            float CueTop=top+PanelHeight+8*S;
            const auto RunoutCue=[&](const FString& Title,const FString& Detail){
                DrawFrame(x,CueTop,LeftW,58*S);
                R(x,CueTop,2*S,58*S,Gold);
                TextIn(Title,{{x+10*S,CueTop+4*S},{x+LeftW-8*S,CueTop+29*S}},14*S,Gold);
                TextIn(Detail,{{x+10*S,CueTop+29*S},{x+LeftW-8*S,CueTop+54*S}},13*S,White);
                CueTop+=63*S;
            };
            const double SwitchTime=Course->ChaseSwitchRemaining();
            if(SwitchTime>0.)
                RunoutCue(TEXT("追兵踩下踏板"),FString::Printf(TEXT("%.1f 秒后关闭快道"),SwitchTime));
            else if(y>=Course->CrownRunoutStart() && y<Course->CrownSpringStart() && Course->ChaseSwitchDiverted())
                RunoutCue(TEXT("追兵扳道器"),TEXT("快道已转入绕行坡"));
            if(Course->SpringFlightActive())
                RunoutCue(TEXT("蓄簧跳台"),TEXT("飞越缺口中"));
            else if(Course->SpringResultRecent())
                RunoutCue(TEXT("蓄簧跳台"),TEXT("落向共用赛道"));
        }
    }
    if(Running && M->Balls.IsValidIndex(M->CrownRunner)){
        const auto& Ball=M->Balls[M->CrownRunner];
        const auto& Runner=M->Runners[M->CrownRunner];
        if(IsValid(Ball.Body) && !Runner.bDNF){
            const FVector World=Ball.Body->GetComponentLocation();
            const double MapY=Course->Coordinate(World).Y;
            const double CrownStart=Course->Boundary(6);
            if(MapY>=CrownStart-260. || Runner.Rank){
                const int32 Layer=Course->CellAt(MapY)-Course->CellAt(CrownStart);
                const FLinearColor Tier[]={FLinearColor(.05f,.87f,.92f),FLinearColor(.43f,.48f,1.f),FLinearColor(1.f,.52f,.13f)};
                const bool bActionReady=bCrownNudgeReady || bCrownSkillReady;
                const FLinearColor Tint=bActionReady?Gold:Layer>=0 && Layer<3?Tier[Layer]:Gray;
                const bool bCrownBanner=M->Winner!=INDEX_NONE && M->RaceTime-M->WinnerAt<3.1;
                const float BW=338.f*S,BH=92.f*S,BX=(W-BW)*.5f,BY=(bCrownBanner?153.f:93.f)*S;
                DrawFrame(BX,BY,BW,BH);R(BX,BY,BW,2.f*S,Tint);
                const int32 Cell=Course->CellAt(MapY);
                const bool bSwitch=MapY>=Course->CrownRunoutStart() && MapY<Course->CrownSpringStart();
                const bool bFinale=MapY>=Course->CrownFinishStart();
                const bool bJump=MapY>=Course->CrownSpringStart() && !bFinale;
                const TCHAR* Stage=Runner.Rank?TEXT("已完赛"):bSwitch?TEXT("追兵扳道器"):bJump?TEXT("蓄簧跳台"):
                    bFinale?Course->CrownFinishStage(MapY):
                    Layer<0?TEXT("即将进入终盘"):Course->CellName(Cell);
                TextIn(FString::Printf(TEXT("%s · %s"),Runner.ShortLabel(),Stage),
                    {{BX+12.f*S,BY+4.f*S},{BX+BW-10.f*S,BY+33.f*S}},16.f*S,White);
                for(int32 I=0;I<3;++I){
                    const float TX=BX+(12.f+I*37.f)*S;
                    R(TX,BY+35.f*S,30.f*S,23.f*S,I==Layer?Tier[I]:Ink);
                    TextIn(FString::Printf(TEXT("%d"),I+1),{{TX,BY+35.f*S},{TX+30.f*S,BY+58.f*S}},
                        13.f*S,I==Layer?Ink:White,1,true);
                }
                const TCHAR* Route=TEXT("蓝孔落层 · 金孔得刻印");
                switch(Ball.CrownPort){
                case EBogCrownPort::Gold: Route=TEXT("金孔 · 获得王冠刻印"); break;
                case EBogCrownPort::Blue: Route=TEXT("蓝孔 · 已落层"); break;
                case EBogCrownPort::Center: Route=TEXT("中央孔 · 已落层"); break;
                default: break;
                }
                TextIn(Route,{{BX+130.f*S,BY+34.f*S},{BX+BW-10.f*S,BY+62.f*S}},
                    13.f*S,Ball.HasCrownMark()?Gold:Gray);

                FString Action=bCrownSkillReady?TEXT("终盘技能可用 · 按空格"):
                    M->bCrownNudgeUsed?TEXT("争孔已用 · 0/1"):
                    bCrownNudgeReady?TEXT("E  向金孔推球 · 1/1"):
                    Ball.CrownPort==EBogCrownPort::None && Layer<2 && !Runner.Rank?TEXT("E  争金孔 · 等待时机"):
                    TEXT("争孔窗口已结束");
                if(bSwitch) Action=Course->ChaseSwitchDiverted()?TEXT("快道已关闭"):TEXT("追兵踩踏板可改道");
                if(bJump) Action=TEXT("带着速度飞越缺口");
                if(bFinale) Action=Runner.Rank?FString::Printf(TEXT("第 %d 名 · %.2f 秒"),Runner.Rank,Runner.FinishTime):
                    FString::Printf(TEXT("距终点 %.1f 米"),FMath::Max(0.,Course->GoalDistance()-MapY)*.0049);
                R(BX,BY+64.f*S,BW,27.f*S,bActionReady?FLinearColor(.16f,.085f,.023f,.97f):Ink);
                TextIn(Action,{{BX+12.f*S,BY+64.f*S},{BX+BW-10.f*S,BY+91.f*S}},
                    14.f*S,bActionReady?Gold:White);
            }
        }
    }
    if (Build && !M->Items.bEnabled)
    {
        const float X=Rail.X, Top=Rail.BelowFate, P=Rail.ShopScale;
        auto ShopText=[&](const FString& Text,float SX,float SY,FLinearColor Color,float Size,bool bBold=false){
            T(Text,X+SX*P,Top+SY*P,Color,Size*P/S,bBold);
        };
        DrawFrame(X,Top,RightW,481*P);
        R(X,Top,RightW,2*P,Mint);
        ShopText(TEXT("MACHINE SHOP"),12,15,White,1.27f,true);
        ShopText(FString::Printf(TEXT("%02d / 06 POINTS    %d / 3 PROPS"),M->UseBudget(),M->CountPlaced()),
            12,47,Gold,.92f);
        ShopText(FString::Printf(TEXT("S%s  /  %s"),*Course->Slots[M->Slot].Label,Course->Zone(Course->Slots[M->Slot].Stage)),
            12,75,Gray,.87f);
        for (int32 I=0;I<8;++I)
        {
            const auto Kind=EBogProp(I+1);
            const float Y=Rail.FirstToolY+I*FBogHudRightRail::ToolRowHeight*P;
            const bool Active=Kind==M->Tool;
            bool fits=(Course->Slots[M->Slot].Mask&(1<<int(Kind)))!=0;
            Art(Active?EArt::RosterSelected:EArt::RosterRow,X+6*P,Y,RightW-12*P,32*P,Active?FLinearColor(.060f,.135f,.075f,.95f):Ink);
            R(X+8*P,Y+5*P,3*P,22*P,Tools[I+1]);
            T(Keys[I],X+17*P,Y+3*P,Tools[I+1],.92f*P/S);
            T(BogPropName(Kind),X+41*P,Y+3*P,fits?White:Gray,1.01f*P/S);
            T(Descs[I],X+41*P,Y+18*P,Gray,.74f*P/S);
            T(FString::FromInt(BogPropCost(Kind)),X+RightW-33*P,Y+6*P,Gold,.94f*P/S);
        }
        const auto Active=M->Props[M->Slot];
        ShopText(FString::Printf(TEXT("SELECTED: %s"),BogPropName(Active.Kind)),12,418,Tools[int32(Active.Kind)],.9f);
        if (Active.Kind!=EBogProp::Empty)
            ShopText(FString::Printf(TEXT("ANGLE %+d deg"),Active.Angle),12,443,Gray,.84f);
        DrawFrame(G,Bottom-35*S,FMath::Min(500*S,W-G*2),29*S);
        T(M->Status,G+12*S,Bottom-28*S,M->StatusColor,.92f);
    }
    else if(!M->Items.bEnabled && (!Done || !bShowFate))
    {
        const float BandW=FMath::Min(183*S,RightW),Y=Rail.BelowFate;
        DrawFrame(W-G-BandW,Y,BandW,38*S);
        const FString CameraLabel=M->Runners.IsValidIndex(M->LockedCameraRunner)?
            FString::Printf(TEXT("领跑锁定  %s"),M->Runners[M->LockedCameraRunner].ShortLabel()):
            FString(CameraLabels[M->CameraMode]);
        T(CameraLabel,W-G-BandW+11*S,Y+10*S,Gold,1.0f);
    }

    if (Running && !M->Events.IsEmpty())
    {
        const float X=W-G-275*S, Y=Bottom-(Compact?63:115)*S;
        const int32 Cards=Compact?1:FMath::Min(2,M->Events.Num());
        for (int32 I=0;I<Cards;++I)
        {
            const auto& E=M->Events[I];
            const float A=Y+I*53*S;
            DrawFrame(X,A,275*S,49*S); R(X,A,2*S,49*S,E.Color);
            T(E.Title,X+10*S,A+5*S,E.Color,1.06f);
            T(E.Detail,X+10*S,A+25*S,Gray,.90f);
        }
        if (!M->bFeedback && M->Winner!=INDEX_NONE && M->RaceTime-M->WinnerAt<3.1)
        {
            const auto& Winner=M->Runners[M->Winner];
            const float X0=(W-324*S)*.5f;
            DrawFrame(X0,55*S,324*S,75*S); R(X0,55*S,324*S,2*S,Winner.Color);
            T(FString::Printf(TEXT("%s WINS"),Winner.Label()),X0+17*S,65*S,Winner.Color,1.72f,true);
            T(TEXT("FIRST ACROSS   /   RACE CONTINUES"),X0+17*S,103*S,White,.90f);
        }
    }

    if (Count)
    {
        const float X=(W-233*S)*.5f,Y=116*S;
        DrawFrame(X,Y,233*S,96*S);
        T(M->bTrial?TEXT("TRIAL RUN"):TEXT("COURSE LOCKED"),X+16*S,Y+11*S,Gold,.99f);
        T(FString::Printf(TEXT("%d"),int32(FMath::CeilToInt(M->Countdown))),X+18*S,Y+32*S,White,2.1f,true);
        T(TEXT("GATE RELEASE"),X+63*S,Y+48*S,Gray,.95f);
        if(M->bFeedback)for(int k=0;k<3;++k)
            R(X+(65+49*k)*S,Y+77*S,40*S,2*S,k<4-FMath::CeilToInt(M->Countdown)?Gold:Line);
    }
    if (Done)
    {
        const float RW=FMath::Min(535*S,W*.52f),X=W-G-RW,Y=bShowFate?Rail.BelowFate:G+52*S;
        const float End=bDraft?BogDraftRect(0,W,H).Min.Y-38*S:Bottom;
        const float P=FMath::Clamp((End-Y-5*S)/426.f,.1f,S), Q=RW/535.f;
        auto ResultText=[&](const FString& Text,float SX,float SY,FLinearColor Color,float Size,bool bBold=false){
            T(Text,X+SX*Q,Y+SY*P,Color,Size*FMath::Min(P,Q)/S,bBold);
        };
        DrawFrame(X,Y,RW,426*P); R(X,Y,RW,2*S,Gold);
        ResultText(M->bTrial?TEXT("TRIAL RESULTS"):TEXT("FINAL CLASSIFICATION"),16,11,White,1.65f,true);
        if (M->Winner!=INDEX_NONE)
        {
            const auto& Win=M->Runners[M->Winner];
            ResultText(FString::Printf(TEXT("%s WINS   /   %.2fs"),Win.Label(),Win.FinishTime),17,55,Win.Color,1.13f);
        }
        for (int32 I=0;I<List.Num();++I)
        {
            const auto& A=M->Runners[List[I]];
            const int32 Rows=(List.Num()+1)/2;
            const float Column=(I/Rows)*259,Row=91+(I%Rows)*31,LY=Y+Row*P;
            R(X+(12+Column)*Q,LY,252*Q,28*P,I==0?FLinearColor(.22f,.15f,.06f,.96f):Ink);
            R(X+(12+Column)*Q,LY,3*S,28*P,A.Color);
            ResultText(FString::Printf(TEXT("%s    %s"),A.Rank?*FString::FromInt(A.Rank):TEXT("-"),A.ShortLabel()),22+Column,Row+4,White,1.10f);
            ResultText(A.Rank?FString::Printf(TEXT("%.2fs"),A.FinishTime):TEXT("DNF"),151+Column,Row+5,A.Color,1.03f);
            if (A.Rank>1 && M->Winner!=INDEX_NONE)
                ResultText(FString::Printf(TEXT("+%.2f"),A.FinishTime-M->Runners[M->Winner].FinishTime),208+Column,Row+5,Gray,.91f);
        }
        ResultText(FString::Printf(TEXT("%d/%d FINISHED   /   %d BALL CONTACTS"),M->Finishers.Num(),M->Runners.Num(),M->Contacts),
            16,351,Gold,1.02f);
        ResultText(FString::Printf(TEXT("%d PASSES   /   %d PROP HITS"),M->Passes,M->PropHits),
            16,376,Gray,.97f);
        if(M->Winner!=INDEX_NONE){
            const auto Port=M->Balls.IsValidIndex(M->Winner)?M->Balls[M->Winner].CrownPort:EBogCrownPort::None;
            const bool bMark=Port==EBogCrownPort::Gold;
            const TCHAR* Route=bMark?TEXT("金孔刻印"):Port==EBogCrownPort::Blue?TEXT("蓝孔落层"):
                Port==EBogCrownPort::Center?TEXT("中央孔落层"):TEXT("无王冠刻印");
            ResultText(FString::Printf(TEXT("王冠奖励  %d 倍   /   %s"),bMark?5:3,Route),
                16,401,bMark?Gold:Gray,.92f);
        }
    }
    const int32 OwnRunner=Running?M->CrownRunner:M->Selected;
    if(!Done && M->Balls.IsValidIndex(OwnRunner)){
        const auto& OwnBall=M->Balls[OwnRunner];
        const FLinearColor Accent=bCrownNudgeReady?Gold:FLinearColor(.39f,1.f,.78f);
        const FLinearColor Back(.015f,.028f,.038f,.98f);
        if(IsValid(OwnBall.Body) && !M->Runners[OwnRunner].bDNF &&
            !Course->IsCabinetOccluding(ViewEye,OwnBall.Body->GetComponentLocation())){
            const FVector At=OwnBall.Body->GetComponentLocation();
            FVector2D P;
            const FVector2D Center(W*.5f,H*.5f);
            const FVector2D Limits(FMath::Max(W*.16f,W*.5f-Rail.Width-22*S),FMath::Max(H*.17f,H*.5f-106*S));
            const bool bProjected=PC->ProjectWorldLocationToScreen(At,P);
            const bool bOnScreen=bProjected&&P.X>=G+5*S&&P.X<W-G-5*S&&P.Y>=G+5*S&&P.Y<Bottom-4*S;
            if(bOnScreen){
                const bool bPigHead=Running && !bWholeCabinet && OwnBall.Sphere && M->Items.bEnabled &&
                    M->Items.Balls.IsValidIndex(OwnRunner) && M->Items.Balls[OwnRunner].Pig>M->RaceTime;
                const float Radius=(bWholeCabinet?5.f:16.f)*S;
                for(int32 I=0;!bPigHead && I<32;++I){
                    const double A=2.*PI*I/32.,B=2.*PI*(I+1)/32.;
                    const FVector2D V=P+FVector2D(FMath::Cos(A),FMath::Sin(A))*Radius;
                    const FVector2D U=P+FVector2D(FMath::Cos(B),FMath::Sin(B))*Radius;
                    Canvas->K2_DrawLine(V,U,(bWholeCabinet?2.5f:5.f)*S,Back);
                    Canvas->K2_DrawLine(V,U,(bWholeCabinet?1.1f:2.3f)*S,Accent);
                }
                if(!bWholeCabinet){
                    double TagAnchor=P.X;
                    if(bPigHead){
                        const FVector Right=FRotationMatrix(ViewRotation).GetUnitAxis(EAxis::Y);
                        FVector2D Edge;
                        if(PC->ProjectWorldLocationToScreen(At+Right*(OwnBall.Sphere->GetScaledSphereRadius()*1.22),Edge))
                            TagAnchor=FMath::Max(TagAnchor,Edge.X);
                    }
                    const float X=FMath::Clamp(float(TagAnchor+19*S),float(G),W-G-69*S);
                    const float Y=FMath::Clamp(float(P.Y-27*S),float(G),Bottom-21*S);
                    R(X,Y,69*S,20*S,Back);R(X,Y,2*S,20*S,Accent);
                    T(TEXT("我的小球"),X+6*S,Y+1*S,Accent,1.05f,true);
                }
            }else{
                const FVector ToBall=At-ViewEye;
                const FRotationMatrix Frame(ViewRotation);
                FVector2D Dir=bProjected?P-Center:FVector2D(
                    FVector::DotProduct(ToBall,Frame.GetUnitAxis(EAxis::Y)),
                    -FVector::DotProduct(ToBall,Frame.GetUnitAxis(EAxis::Z)));
                if(Dir.IsNearlyZero()) Dir=FVector2D(0.,1.);
                const double Edge=FMath::Max(FMath::Abs(Dir.X)/Limits.X,FMath::Abs(Dir.Y)/Limits.Y);
                const FVector2D Anchor=Center+Dir/Edge;
                const FVector2D Heading=Dir.GetSafeNormal(),Side(-Heading.Y,Heading.X);
                const FVector2D Tip=Anchor+Heading*13*S;
                const FVector2D A=Anchor+Side*8*S,B=Anchor-Side*8*S;
                for(const FVector2D& End:{A,B}){
                    Canvas->K2_DrawLine(End,Tip,6*S,Back);
                    Canvas->K2_DrawLine(End,Tip,2.6f*S,Accent);
                }
                const FVector2D Tag=Anchor-Heading*25*S-FVector2D(38*S,10*S);
                R(Tag.X,Tag.Y,76*S,20*S,Back);R(Tag.X,Tag.Y,2*S,20*S,Accent);
                T(TEXT("我的小球"),Tag.X+8*S,Tag.Y+1*S,Accent,1.05f,true);
            }
        }
    }
    DrawFrame(G,Bottom,W-G*2,34*S);
    T(M->Items.bEnabled?(Build?TEXT("F5  弹簧传送关  ·  F6  返回工坊赛  ·  1–9、0 / Shift+1–5  选球  ·  点击放置  ·  右键撤回"):
        Done?TEXT("R  下一局"):Count?TEXT("Esc  取消锁定"):TEXT("空格  主技能  ·  F  副技能")):
        Build?TEXT("1–9、0 / Shift+1–5  选球   F5  弹簧传送关   F6  无限道具   F7  自定义   F9  赛道工坊   V  试跑   Enter  开赛") :
        Done?(bDraftSkill?TEXT("1 / 2 / 3   选技能卡     ← → 浏览     Enter 确认"):M->RogueChoices[0]?TEXT("1 / 2 / 3   选命运卡     ← → 浏览     Enter 确认"):TEXT("R  返回准备区")):TEXT("R  返回准备区"),
        G+10*S,Bottom+8*S,White,Compact?.75f:.93f);
    if (Running && M->LockedCameraRunner!=INDEX_NONE)
        T(TEXT("中键旋转  ·  滚轮缩放"),W-G-170*S,Bottom+8*S,Gray,.91f);
    else if (!Done && !Running)
        T(M->CameraMode==2?TEXT("中键旋转  ·  Shift + 中键平移  ·  滚轮缩放"):
            TEXT("F2 整机总览  ·  F3 自由视角  ·  F1 自动视角"),W-G-305*S,Bottom+8*S,Gray,.91f);

    if(M->Items.bEnabled)
    {
        DrawItemMode(*M,*PC);
        if(Build || Done)
        {
            DrawFrame(G,Bottom-34*S,FMath::Min(420*S,W-G*2),29*S);
            T(M->Status,G+10*S,Bottom-28*S,M->StatusColor,.93f);
        }
    }
    if(!M->Items.bEnabled && Done && M->RogueChoices[0]){
        float MX=0,MY=0;const bool bMouse=PC->GetMousePosition(MX,MY);
        const FBox2D First=BogDraftRect(0,W,H),Last=BogDraftRect(2,W,H);
        const float Y=First.Min.Y-38*S;
        DrawFrame(First.Min.X,Y,Last.Max.X-First.Min.X,32*S);
        TextIn(TEXT("命运卡 · 三选一"),{{First.Min.X+12*S,Y+3*S},{First.Min.X+198*S,Y+29*S}},21*S,Gold);
        if(Last.Max.X-First.Min.X>405*S)
            TextIn(TEXT("下一局自动生效 · 局后清零"),{{First.Min.X+206*S,Y+4*S},{Last.Max.X-8*S,Y+28*S}},14*S,Gray);
        for(int I=0;I<3;++I){
            const auto& Card=BogRogueCard(M->RogueChoices[I]);
            const FBox2D Box=BogDraftRect(I,W,H);
            const float X=Box.Min.X,A=Box.Min.Y,WW=Box.GetSize().X,HH=Box.GetSize().Y;
            const bool bFocus=M->RogueFocus==I;
            const bool bHover=bMouse&&Box.IsInside(FVector2D(MX,MY));
            Art(bFocus||bHover?EArt::PanelFocus:EArt::Panel,X,A,WW,HH,Panel);R(X,A,WW,3*S,Card.Accent);
            if(bFocus)R(X,A+HH-2*S,WW,2*S,Card.Accent);
            const float ImageSize=FMath::Min(WW*.32f,HH-22*S), ImageY=A+(HH-ImageSize)*.5f;
            ArtIn(Card,{{X+9*S,ImageY},{X+9*S+ImageSize,ImageY+ImageSize}});
            const float TX=X+18*S+ImageSize, EndX=X+WW-9*S;
            if(EndX<=TX+4.f) continue;
            const FString Tag=FString::Printf(TEXT("%d  /  %s"),I+1,I==0?TEXT("自身增益"):I==1?TEXT("对手减益"):TEXT("翻盘 / 终局"));
            TextIn(Tag,{{TX,A+8*S},{EndX,A+27*S}},14*S,Card.Accent);
            TextIn(FString(Card.Name).RightChop(3),{{TX,A+30*S},{EndX,A+59*S}},21*S,White);
            R(TX,A+63*S,EndX-TX,S,Line);
            TextIn(Card.Trigger,{{TX,A+68*S},{EndX,A+100*S}},14*S,Card.Accent,2);
            TextIn(Card.Effect,{{TX,A+104*S},{EndX,A+151*S}},14*S,Gray,3);
        }
    }

    if(bDraftSkill){
        const auto First=BogDraftRect(0,W,H),Last=BogDraftRect(2,W,H);
        const float Y=First.Min.Y-38*S;
        DrawFrame(First.Min.X,Y,Last.Max.X-First.Min.X,32*S);
        TextIn(TEXT("技能卡 · 三选一"),{{First.Min.X+12*S,Y+3*S},{First.Min.X+198*S,Y+29*S}},21*S,Mint);
        if(Last.Max.X-First.Min.X>405*S)
            TextIn(TEXT("下局主动释放 · 仅一次"),{{First.Min.X+206*S,Y+4*S},{Last.Max.X-8*S,Y+28*S}},14*S,Gray);
        float MX=0,MY=0;const bool HasMouse=PC->GetMousePosition(MX,MY);
        for(int32 K=0;K<3;++K){
            const auto& C=BogSkillCard(M->SkillChoices[K]);
            const auto B=BogDraftRect(K,W,H);
            const float X=B.Min.X,A=B.Min.Y,WW=B.GetSize().X,HH=B.GetSize().Y;
            const bool Focus=K==M->SkillFocus;
            const bool Hovered=HasMouse&&B.IsInside({MX,MY});
            Art(Focus||Hovered?EArt::PanelFocus:EArt::Panel,X,A,WW,HH,Panel);
            R(X,A,WW,3*S,C.Accent);
            if(Focus)R(X,A+HH-2*S,WW,2*S,Gold);
            TextIn(FString::Printf(TEXT("%d / %s · %02d"),K+1,BogSkillKindName(C.Kind),C.Id),{{X+12*S,A+10*S},{B.Max.X-10*S,A+32*S}},15*S,C.Accent);
            TextIn(C.Name,{{X+12*S,A+34*S},{B.Max.X-10*S,A+64*S}},22*S,White);
            R(X+12*S,A+68*S,WW-24*S,S,Line);
            TextIn(C.Condition,{{X+12*S,A+75*S},{B.Max.X-10*S,A+105*S}},14*S,Gray,2);
            TextIn(C.Action,{{X+12*S,A+108*S},{B.Max.X-10*S,B.Max.Y-8*S}},16*S,White,2);
        }
    }
    if(PC->IsInputKeyDown(EKeys::Tab) && !bDraft){
        const float AW=FMath::Min(W-2*G,1000*S), AH=FMath::Min(H-2*G,570*S), AX=(W-AW)*.5f, AY=(H-AH)*.5f;
        DrawFrame(AX,AY,AW,AH);
        TextIn(TEXT("主动技能图鉴 · 松开 Tab 返回"),{{AX+13*S,AY+7*S},{AX+AW-13*S,AY+41*S}},20*S,Gold);
        const float CellW=(AW-28*S)/3.f, CellH=(AH-47*S)/10.f;
        for(int32 I=0;I<BogSkillCardCount;++I){
            const auto& C=BogSkillCard(I+1);
            const float X=AX+13*S+(I/10)*CellW, A=AY+42*S+(I%10)*CellH;
            R(X,A+1,CellW-4*S,CellH-2,Ink);
            TextIn(FString::Printf(TEXT("%02d  %s"),C.Id,C.Name),{{X+5*S,A},{X+CellW-6*S,A+CellH*.5f}},13*S,C.Accent);
            TextIn(C.Action,{{X+5*S,A+CellH*.5f},{X+CellW-6*S,A+CellH}},11*S,White);
        }
    }
    if(FateTiles.IsValidIndex(HoverFate)){
        const auto& Entry=FateTiles[HoverFate];
        const auto& Card=BogRogueCard(Entry.Id);
        const float PW=FMath::Min(234*S,W*.42f),PH=65*S;
        const float X=FMath::Max(G,Rail.FateRight-Rail.FateHeaderWidth-PW-8*S);
        const float Y=Rail.FateTile(HoverFate).Min.Y;
        DrawFrame(X,Y,PW,PH);R(X,Y,2*S,PH,Card.Accent);
        TextIn(FString(Card.Name).RightChop(3),{{X+11*S,Y+5*S},{X+PW-7*S,Y+36*S}},22*S,White);
        TextIn(Entry.State,{{X+11*S,Y+38*S},{X+PW-7*S,Y+59*S}},14*S,Entry.bActive?Mint:Gray);
    }
}

void APachinkoHUD::DrawSpringPortalCourse(const ASpringPortalCourse& Course,APlayerController& PC)
{
    if(!WorkshopCanvasFont)
    {
        WorkshopCanvasFont=NewObject<UFont>(this);
        WorkshopCanvasFont->FontCacheType=EFontCacheType::Runtime;
    }
    const float Width=Canvas->SizeX, Height=Canvas->SizeY;
    const float Scale=FMath::Clamp(FMath::Min(Width/900.f,Height/750.f),.58f,1.35f);
    const FLinearColor Cyan(.26f,.9f,1.f), Lavender(.77f,.61f,1.f);
    using EPhase=ASpringPortalCourse::EPhase;
    const EPhase Phase=Course.GetPhase();

    auto Label=[&](const FString& Text,float X,float Y,int32 Pixels,FLinearColor Color,bool bCentered=false)
    {
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Text),
            BogWorkshopFont(FMath::RoundToInt(Pixels*Scale)),Color);
        Item.Font=WorkshopCanvasFont;
        Item.bCentreX=bCentered;
        Item.EnableShadow(FLinearColor::Black);
        Canvas->DrawItem(Item);
    };

    DrawSpringPortalWind(Course,PC,Scale);

    const float Gutter=24.f*Scale;
    Skin::Draw(*Canvas,EArt::HudFrame,{{Gutter,Gutter},{Gutter+218.f*Scale,Gutter+80.f*Scale}},Scale,Panel);
    Label(TEXT("弹簧传送关"),Gutter+15.f*Scale,Gutter+10.f*Scale,25,White);
    const FString Status=Phase==EPhase::Ready?FString(TEXT("触碰上方传送门")):
        Phase==EPhase::Cleared?FString::Printf(TEXT("已通关  ·  %.2f 秒"),Course.GetElapsed()):
        FString::Printf(TEXT("%.2f 秒  ·  弹簧命中 %d"),Course.GetElapsed(),Course.GetHits());
    Label(Status,Gutter+15.f*Scale,Gutter+48.f*Scale,15,Phase==EPhase::Cleared?Mint:Gray);

    FVector2D Marker;
    const double PortalHalfSize=Course.GetPortalHalfSize();
    if(PC.ProjectWorldLocationToScreen(Course.PortalLocation(false)+FVector(0.,0.,PortalHalfSize+5.),Marker))
        Label(TEXT("入口"),Marker.X,Marker.Y-15.f*Scale,16,Cyan,true);
    if(PC.ProjectWorldLocationToScreen(Course.PortalLocation(true)+FVector(0.,PortalHalfSize+10.,0.),Marker))
        Label(Phase==EPhase::Cleared?TEXT("通关"):TEXT("出口"),Marker.X,Marker.Y-8.f*Scale,16,Lavender);

    const float Footer=Height-50.f*Scale;
    Skin::Draw(*Canvas,EArt::HudFrame,{{Gutter,Footer},{Width-Gutter,Footer+35.f*Scale}},Scale,Panel);
    const TCHAR* Controls=Phase==EPhase::Ready?TEXT("← →  选择落点     Enter  落球     F5  返回机台"):
        Phase==EPhase::Rolling?TEXT("← →  微调弹珠     R  重来     F5  返回机台"):
        TEXT("R  再玩一次     F5  返回机台");
    Label(Controls,Width*.5f,Footer+8.f*Scale,15,White,true);
}

void APachinkoHUD::DrawSpringPortalWind(const ASpringPortalCourse& Course,APlayerController& PC,float Scale)
{
    for(int32 Fan=0;Fan<Course.GetFanCount();++Fan)
    {
        FVector Top, Bottom;
        Course.WindGuide(Fan,Top,Bottom);
        FVector2D From, To;
        if(!PC.ProjectWorldLocationToScreen(Top,From) || !PC.ProjectWorldLocationToScreen(Bottom,To)) continue;
        const double Span=FVector2D::Distance(From,To);
        if(Span<12.) continue;
        for(int32 Streak=0;Streak<4;++Streak)
        {
            const double T=FMath::Frac(Course.GetAnimationTime()*1.35+Fan*.12+Streak*.25);
            const float Fade=float(FMath::SmoothStep(0.,.12,T)*(1.-FMath::SmoothStep(.74,1.,T)));
            const FVector2D Offset((Streak-1.5)*FMath::Min(5.*Scale,Span*.023),0.);
            Canvas->K2_DrawLine(FMath::Lerp(From,To,FMath::Max(0.,T-.22))+Offset,
                FMath::Lerp(From,To,T)+Offset,1.6f*Scale,FLinearColor(.25f,.77f,.93f,.46f*Fade));
        }
    }
}
