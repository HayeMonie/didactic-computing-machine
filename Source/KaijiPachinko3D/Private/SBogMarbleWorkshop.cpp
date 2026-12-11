#include "SBogMarbleWorkshop.h"
#include "BogWorkshopSkin.h"

#include "Engine/TextureRenderTarget2D.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"

FSlateFontInfo BogWorkshopFont(int Size,bool Bold)
{
    // Packaged Unicode font, shared by the native editor and the live race HUD.
    static const FString File=FPaths::EngineContentDir()/TEXT("Slate/Fonts/DroidSansFallback.ttf");
    return FSlateFontInfo(File,Size);
}
namespace {
namespace Skin = BogWorkshopSkin;
using Skin::EArt;
using Skin::Gold;
using Skin::Mint;
using Skin::Paper;
const FLinearColor Ash=Skin::Muted, Red(.93f,.42f,.34f), Inset(.013f,.023f,.035f,1.f);
const TCHAR* Names[]={TEXT("红宝石"),TEXT("翡翠"),TEXT("钴蓝"),TEXT("琥珀"),TEXT("兰紫"),TEXT("冰霜"),
    TEXT("珊瑚"),TEXT("青柠"),TEXT("靛蓝"),TEXT("蜜金"),TEXT("玫瑰"),TEXT("青碧"),TEXT("铜棕"),TEXT("珍珠"),TEXT("岩灰")};
const FColor Colors[]={FColor(248,65,85),FColor(71,204,125),FColor(91,137,247),FColor(255,182,83),FColor(187,102,245),FColor(92,216,238),
    FColor(255,153,137),FColor(209,247,93),FColor(147,126,241),FColor(253,231,124),FColor(250,149,197),
    FColor(69,202,194),FColor(214,151,104),FColor(242,241,229),FColor(164,186,215)};
static_assert(UE_ARRAY_COUNT(Names)==BogRunnerCount && UE_ARRAY_COUNT(Colors)==BogRunnerCount);
const TCHAR* Recipe[]={TEXT("均衡"),TEXT("针缝快珠"),TEXT("铜胆重珠"),TEXT("地形专家")};
const TCHAR* Attributes[]={TEXT("体型"),TEXT("体重"),TEXT("弹性"),TEXT("顺滑"),TEXT("加速"),TEXT("转向"),TEXT("极速"),TEXT("适应")};
const TCHAR* AttributeNotes[]={TEXT("球径、钉隙与盘孔"),TEXT("质量、撞击与风场"),TEXT("撞上机关后回弹多少"),TEXT("有摩擦的触面更保速"),
    TEXT("贴坡时起步提速"),TEXT("落地时转换顺坡速度"),TEXT("高速时减少阻力"),TEXT("泥、沙、水减速惩罚")};
const TCHAR* Patterns[]={TEXT("素面"),TEXT("彩带"),TEXT("条纹"),TEXT("波点"),TEXT("波浪"),TEXT("闪电"),TEXT("菱格")};
const TCHAR* Faces[]={TEXT("无"),TEXT("憨笑"),TEXT("呆萌"),TEXT("冷酷"),TEXT("愤怒"),TEXT("困倦"),TEXT("星星眼")};
const TCHAR* TrailStyles[]={TEXT("彗星火花"),TEXT("双螺旋"),TEXT("分叉闪电"),TEXT("星芒"),TEXT("碎晶"),
    TEXT("涟漪"),TEXT("残像"),TEXT("光栅"),TEXT("风羽"),TEXT("星云")};
static_assert(UE_ARRAY_COUNT(TrailStyles)==int32(EBogTrailStyle::Count));
const FSlateBrush* White(){return FCoreStyle::Get().GetBrush("WhiteBrush");}
TSharedRef<STextBlock> T(TAttribute<FText> V,int Size=13,FSlateColor C=Paper)
{
    return SNew(STextBlock).Text(V).Font(BogWorkshopFont(Size)).ColorAndOpacity(C).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
}
TSharedRef<STextBlock> Text(const TCHAR* V,int Size=13,FSlateColor C=Paper){return T(FText::FromString(V),Size,C);}
TSharedRef<SWidget> Button(TAttribute<FText> Label,TFunction<void()> Do,TAttribute<bool> On=true,TAttribute<FSlateColor> C=Paper,int Size=13,FMargin Pad=FMargin(7,5), bool bPrimary=false)
{
    return SNew(SButton).ButtonStyle(Skin::Button(bPrimary)).ContentPadding(Pad).HAlign(HAlign_Center)
        .Cursor(EMouseCursor::Hand).IsEnabled(On)
        .OnClicked_Lambda([Fn=MoveTemp(Do)](){Fn();return FReply::Handled();})
        [SNew(STextBlock).Text(Label).Font(BogWorkshopFont(Size)).ColorAndOpacity(C).OverflowPolicy(ETextOverflowPolicy::Ellipsis)];
}
class SBogOrbitPad final : public SCompoundWidget{
public:
    SLATE_BEGIN_ARGS(SBogOrbitPad){}
        SLATE_ARGUMENT(const FSlateBrush*, Brush)
        SLATE_ARGUMENT(TFunction<FReply(double,double,double)>, Orbit)
    SLATE_END_ARGS()
    TFunction<FReply(double,double,double)> Orbit;
    void Construct(const FArguments& A){Orbit=A._Orbit;ChildSlot[SNew(SImage).Image(A._Brush)];}
    bool SupportsKeyboardFocus() const override{return true;}
    FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent& E) override{
        return E.GetEffectingButton()==EKeys::LeftMouseButton?FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this)):FReply::Unhandled();}
    FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent& E) override{
        return HasMouseCapture()?FReply::Handled().ReleaseMouseCapture():FReply::Unhandled();}
    FReply OnMouseMove(const FGeometry&,const FPointerEvent& E) override{
        if(!HasMouseCapture())return FReply::Unhandled();
        return Orbit(E.GetCursorDelta().X*.66,E.GetCursorDelta().Y*.48,0);}
    FReply OnMouseWheel(const FGeometry&,const FPointerEvent& E) override{return Orbit(0,0,E.GetWheelDelta()*.11);}
    FReply OnKeyDown(const FGeometry&,const FKeyEvent& E) override{
        auto K=E.GetKey();
        if(K==EKeys::Left||K==EKeys::Right||K==EKeys::Up||K==EKeys::Down)
            return Orbit(K==EKeys::Left?-14.:K==EKeys::Right?14.:0.,K==EKeys::Up?-12.:K==EKeys::Down?12.:0.,0.);
        return FReply::Unhandled();}
};
}
void SBogMarbleWorkshop::Construct(const FArguments& A)
{
    Store=A._Library;Paint=A._Paint;Close=A._Close;RosterChanged=A._RosterChanged;Trial=A._Trial;
    ActiveSlot=FMath::Clamp(A._InitialSlot,0,BogRunnerCount-1);
    BallInstalled=A._BallInstalled;
    Draft=Store->Library.IsEmpty()?FBogMarbleSpec::Draft():Store->Library[0];
    ScreenBrush.SetResourceObject(A._PreviewTexture);ScreenBrush.ImageSize=FVector2D(365,365);
    ScreenBrush.DrawAs=ESlateBrushDrawType::Image;
    constexpr float LeftWidth=510;
    ChildSlot[
        SNew(SBorder).BorderImage(Skin::Brush(EArt::Backdrop)).Padding(15)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::Both)
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(1160).HeightOverride(727)
        [SNew(SVerticalBox)
         +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,12)
         [SNew(SHorizontalBox)
          +SHorizontalBox::Slot().FillWidth(1)
          [SNew(SVerticalBox)
           +SVerticalBox::Slot().AutoHeight()[Text(TEXT("王冠短赛"),12,Gold)]
           +SVerticalBox::Slot().AutoHeight()[Text(TEXT("弹珠工坊"),32)]]
          +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
          [Button(FText::FromString(TEXT("返回机台  Esc")),[this]{RequestClose(false);})]]
         +SVerticalBox::Slot().FillHeight(1)
         [SNew(SHorizontalBox)
          +SHorizontalBox::Slot().AutoWidth().Padding(0,0,12,0)
          [SNew(SBox).WidthOverride(LeftWidth)
           [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().Padding(0,0,12,0)
            [SNew(SBox).WidthOverride(177)[LibraryPanel()]]
            +SHorizontalBox::Slot().FillWidth(1)[PreviewPanel()]]]
          +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,12,0)[PerformancePanel()]
          +SHorizontalBox::Slot().FillWidth(1)[ParametersPanel()]]
         +SVerticalBox::Slot().AutoHeight().Padding(0,12,0,0)
         [SNew(SHorizontalBox)
          +SHorizontalBox::Slot().AutoWidth().Padding(0,0,12,0)
          [SNew(SBox).WidthOverride(LeftWidth).HeightOverride(215)[PaintPanel()]]
          +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Top)[TrailPicker()]]
         +SVerticalBox::Slot().AutoHeight().Padding(0,12,0,0)
         [SNew(SBorder).BorderImage(Skin::Brush(EArt::Panel)).Padding(FMargin(12,8))
          [SNew(SHorizontalBox)
           +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
           [SNew(STextBlock).Text_Lambda([this]{return FText::FromString(Notice);}).Font(BogWorkshopFont(12))
                .ColorAndOpacity_Lambda([this]{return FSlateColor(bError?Red:Ash);}).AutoWrapText(true)]
           +SHorizontalBox::Slot().AutoWidth().Padding(4,0)
           [Button(TAttribute<FText>::CreateLambda([this]{return FText::FromString(Store->bWorkshopPhysics
                    ?TEXT("阵容：工坊 46 点"):TEXT("阵容：原版 / 只换皮"));}),[this]{ToggleMode();},true,Mint)]
           +SHorizontalBox::Slot().AutoWidth().Padding(4,0)
           [Button(FText::FromString(TEXT("保存球卡")),[this]{SaveDraft();})]
           +SHorizontalBox::Slot().AutoWidth().Padding(4,0)
           [Button(FText::FromString(TEXT("装入我的小球")),[this]{Install();},
                    TAttribute<bool>::CreateLambda([this]{return Draft.Validate(Store->bWorkshopPhysics);}),Gold,13,FMargin(9,6),true)]
           +SHorizontalBox::Slot().AutoWidth().Padding(4,0)
           [Button(FText::FromString(TEXT("回台试跑")),[this]{RequestClose(true);},true,Mint)]]]
        ]]]
    ];
    SyncFields();RefreshLibrary();Repaint(true);
}

TSharedRef<SWidget> SBogMarbleWorkshop::LibraryPanel()
{
    return SNew(SBorder).BorderImage(Skin::Brush(EArt::Panel)).Padding(12)
        [SNew(SVerticalBox)
         +SVerticalBox::Slot().AutoHeight()[Text(TEXT("预设列表"),17)]
         +SVerticalBox::Slot().AutoHeight().Padding(0,9,0,5)
         [SNew(SHorizontalBox)
          +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)
          [Button(FText::FromString(TEXT("新建")),[this]{New(false);},true,Paper,12,FMargin(4,5))]
          +SHorizontalBox::Slot().FillWidth(1)
          [Button(FText::FromString(TEXT("复刻预设")),[this]{New(true);},true,Paper,12,FMargin(4,5))]]
         +SVerticalBox::Slot().FillHeight(1).Padding(0,4)
         [SNew(SScrollBox)+SScrollBox::Slot()[SAssignNew(LibraryRows,SVerticalBox)]]
         +SVerticalBox::Slot().AutoHeight().Padding(0,5,0,1)
         [Button(FText::FromString(TEXT("撤销未保存")),[this]{
             bDirty=bCloseConfirm=false;
             const int Index=Store->Index(Draft.Id);
             Select(Index<0?FBogMarbleSpec::Draft():Store->Library[Index]);
             Change(TEXT("已撤销未保存的修改。"));
         },TAttribute<bool>::CreateLambda([this]{return bDirty;}),Ash)]
         +SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)
         [Button(FText::FromString(TEXT("删除选中记录")),[this]{Remove();},
             TAttribute<bool>::CreateLambda([this]{return Store->Index(Draft.Id)!=INDEX_NONE;}),Ash)]];
}

TSharedRef<SWidget> SBogMarbleWorkshop::PreviewPanel()
{
    return SNew(SBorder).BorderImage(Skin::Brush(EArt::PanelFocus)).Padding(12)
        [SNew(SVerticalBox)
         +SVerticalBox::Slot().AutoHeight()[Text(TEXT("小球预览"),17)]
         +SVerticalBox::Slot().AutoHeight().Padding(0,6,0,4)
         [SNew(SHorizontalBox)
          +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
          [T(TAttribute<FText>::CreateLambda([this]{return FText::FromString(
              Draft.Name.IsEmpty()?TEXT("未命名弹珠"):Draft.Name);}),16,Mint)]
          +SHorizontalBox::Slot().AutoWidth().Padding(4,0)
          [Button(FText::FromString(TEXT("回正")),[this]{Yaw=0;Pitch=8;Zoom=1;Repaint(false);},true,Paper,11)]
          +SHorizontalBox::Slot().AutoWidth()
          [Button(TAttribute<FText>::CreateLambda([this]{return FText::FromString(
              bSpin?TEXT("停止滚动"):TEXT("滚动预览"));}),[this]{bSpin=!bSpin;},true,Paper,11)]]
         +SVerticalBox::Slot().FillHeight(1)
         [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
              .HAlign(HAlign_Center).VAlign(VAlign_Center)
          [SNew(SBox).WidthOverride(300).HeightOverride(300)
           [SNew(SBogOrbitPad).Brush(&ScreenBrush)
                .Orbit(TFunction<FReply(double,double,double)>([this](double Y,double P,double Z){return Nudge(Y,P,Z);}))]]]
         +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,5,0,0)
         [Text(TEXT("拖动或方向键旋转 · 滚轮缩放"),11,Ash)]];
}

TSharedRef<SWidget> SBogMarbleWorkshop::TrailPicker()
{
    auto Choices=SNew(SUniformGridPanel).SlotPadding(FMargin(2,2));
    constexpr int32 Columns=5;
    for(int32 I=0;I<UE_ARRAY_COUNT(TrailStyles);++I)
    {
        const auto Style=static_cast<EBogTrailStyle>(I);
        Choices->AddSlot(I%Columns,I/Columns)
        [SNew(SBorder).BorderImage(White()).Padding(1)
            .BorderBackgroundColor_Lambda([this,Style]{
                return Draft.TrailStyle==Style?FLinearColor(.030f,.094f,.038f):FLinearColor::Transparent;
            })
            [Button(FText::FromString(TrailStyles[I]),[this,Style]{SelectTrailStyle(Style);},
                true,TAttribute<FSlateColor>::CreateLambda([this,Style]{return Draft.TrailStyle==Style?Mint:Paper;}),
                11,FMargin(4,5))]];
    }
    return SNew(SBorder).BorderImage(Skin::Brush(EArt::Panel)).Padding(12)
        [SNew(SVerticalBox)
         +SVerticalBox::Slot().AutoHeight().Padding(2,0,0,6)[Text(TEXT("拖尾样式"),17)]
         +SVerticalBox::Slot().AutoHeight()[Choices]];
}

void SBogMarbleWorkshop::SelectTrailStyle(EBogTrailStyle Style)
{
    if(Draft.TrailStyle==Style)return;
    Draft.TrailStyle=Style;
    bDirty=true;bCloseConfirm=false;
    Repaint(false);
}

TSharedRef<SWidget> SBogMarbleWorkshop::ParametersPanel()
{
    const auto Rows=SNew(SVerticalBox);
    Rows->AddSlot().AutoHeight().Padding(0,0,0,8)[Text(TEXT("小球属性参数"),17)];
    auto AddParameter=[this,&Rows](const TCHAR* Label,auto FormatValue){
        Rows->AddSlot().AutoHeight().Padding(0,0,0,4)
        [SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Inset).Padding(FMargin(10,8))
         [SNew(SHorizontalBox)
          +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Label,12,Ash)]
          +SHorizontalBox::Slot().AutoWidth()
          [T(TAttribute<FText>::CreateLambda([this,FormatValue]{
              return FText::FromString(FormatValue(Draft.Stats));
          }),16,Mint)]]];
    };
    AddParameter(TEXT("真实球径"),[](const FBogMarbleStats& Stats){return FString::Printf(TEXT("%.2f cm"),2.*Stats.Radius());});
    AddParameter(TEXT("刚体质量"),[](const FBogMarbleStats& Stats){return FString::Printf(TEXT("%.2f kg"),Stats.Mass());});
    AddParameter(TEXT("回弹系数"),[](const FBogMarbleStats& Stats){return FString::Printf(TEXT("%.3f"),Stats.Restitution());});
    AddParameter(TEXT("摩擦系数"),[](const FBogMarbleStats& Stats){return FString::Printf(TEXT("%.3f"),Stats.Friction());});
    AddParameter(TEXT("风场加速度"),[](const FBogMarbleStats& Stats){return FString::Printf(TEXT("%.0f cm/s²"),Stats.WindAcceleration());});
    Rows->AddSlot().AutoHeight().Padding(0,6,0,0)
    [T(TAttribute<FText>::CreateLambda([this]{return FText::FromString(Store->bWorkshopPhysics
            ?TEXT("根据当前加点实时计算")
            :TEXT("切到工坊阵容后，以上参数随球卡生效"));}),11,Ash)];
    return SNew(SBorder).BorderImage(Skin::Brush(EArt::Panel)).Padding(12)[Rows];
}

TSharedRef<SWidget> SBogMarbleWorkshop::PaintPanel()
{
    return SNew(SBorder).BorderImage(Skin::Brush(EArt::Panel)).Padding(12)
    [SNew(SVerticalBox)
     +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,6)[Text(TEXT("小球外观设定"),17)]
     +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
     [SNew(SHorizontalBox)
      +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,8,0)
      [SNew(SVerticalBox)
       +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,3)[Text(TEXT("名称 · 12 字"),11,Ash)]
       +SVerticalBox::Slot().AutoHeight()
       [SAssignNew(NameBox,SEditableTextBox).Style(Skin::Field()).Font(BogWorkshopFont(13))
        .OnTextChanged_Lambda([this](const FText& V){if(!bSyncing){Draft.Name=FBogMarbleSpec::LimitText(V.ToString(),12);bDirty=true;bCloseConfirm=false;}})
        .OnTextCommitted_Lambda([this](const FText&,ETextCommit::Type){SyncFields();})]]
      +SHorizontalBox::Slot().FillWidth(1)
      [SNew(SVerticalBox)
       +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,3)[Text(TEXT("口头禅 · 24 字"),11,Ash)]
       +SVerticalBox::Slot().AutoHeight()
       [SAssignNew(MottoBox,SEditableTextBox).Style(Skin::Field()).Font(BogWorkshopFont(13))
        .OnTextChanged_Lambda([this](const FText& V){if(!bSyncing){Draft.Motto=FBogMarbleSpec::LimitText(V.ToString(),24);bDirty=true;bCloseConfirm=false;}})
        .OnTextCommitted_Lambda([this](const FText&,ETextCommit::Type){SyncFields();})]]]
     +SVerticalBox::Slot().AutoHeight()
     [SNew(SHorizontalBox)
      +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,8,0)[ColorRow(false)]
      +SHorizontalBox::Slot().FillWidth(1)[ColorRow(true)]]
     +SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)
     [SNew(SHorizontalBox)
      +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,8,0)[Text(TEXT("球面花纹"),11,Ash)]
      +SHorizontalBox::Slot().FillWidth(1)[Picker(false)]]
     +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)
     [SNew(SHorizontalBox)
      +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,8,0)[Text(TEXT("珐琅表情"),11,Ash)]
      +SHorizontalBox::Slot().FillWidth(1)[Picker(true)]]];
}
TSharedRef<SWidget> SBogMarbleWorkshop::Picker(bool bFace)
{
    auto Grid=SNew(SUniformGridPanel).SlotPadding(FMargin(2));
    for(int i=0;i<7;++i)Grid->AddSlot(i,0)
        [Button(FText::FromString(bFace?Faces[i]:Patterns[i]),[=,this]{(bFace?Draft.Face:Draft.Pattern)=i;bDirty=true;bCloseConfirm=false;Repaint(true);},true,
            TAttribute<FSlateColor>::CreateLambda([=,this]{return (bFace?Draft.Face:Draft.Pattern)==i?Mint:Ash;}),11,FMargin(4,4))];
    return Grid;
}
TSharedRef<SWidget> SBogMarbleWorkshop::ColorRow(bool Accent)
{
    const FColor Swatches[]={FColor(117,211,198),FColor(235,75,90),FColor(94,136,246),FColor(225,164,76),
        FColor(184,108,241),FColor(243,234,203),FColor(48,57,73),FColor(122,200,103)};
    auto Row=SNew(SHorizontalBox);
    Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,5,0)[Text(Accent?TEXT("辅色"):TEXT("主色"),11,Ash)];
    for(auto C:Swatches)Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,2,0)
    [SNew(SButton).ButtonStyle(Skin::Button()).ContentPadding(FMargin(1)).Cursor(EMouseCursor::Hand).ToolTipText(FText::FromString(TEXT("#")+C.ToHex().Left(6)))
     .ButtonColorAndOpacity_Lambda([=,this]{return (Accent?Draft.Accent:Draft.Primary)==C?FLinearColor(.96,.83,.54):Ash*.55;})
     .OnClicked_Lambda([=,this]{(Accent?Draft.Accent:Draft.Primary)=C;bDirty=true;bCloseConfirm=false;Repaint(true);return FReply::Handled();})
     [SNew(SBox).WidthOverride(13).HeightOverride(17)[SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor::FromSRGBColor(C))]]];
    Row->AddSlot().FillWidth(1).Padding(4,0,0,0)
    [SNew(SEditableTextBox).Style(Skin::Field()).HintText(FText::FromString(TEXT("#色码"))).Font(BogWorkshopFont(10))
     .ToolTipText(FText::FromString(TEXT("输入 6 位十六进制颜色，按回车应用。")))
     .OnTextCommitted_Lambda([=,this](const FText& V,ETextCommit::Type){
         FString S=V.ToString().TrimStartAndEnd();S.RemoveFromStart(TEXT("#"));
         if(S.IsEmpty())return;
         if(S.Len()!=6){Change(TEXT("色码需要 6 位，例如 80DACC。"),true);return;}
         for(TCHAR C:S)if(!FChar::IsHexDigit(C)){Change(TEXT("色码仅使用 0–9 与 A–F。"),true);return;}
         (Accent?Draft.Accent:Draft.Primary)=FColor::FromHex(S);bDirty=true;bCloseConfirm=false;Repaint(true);Change(TEXT("已应用自选色。"));
     })];
    return Row;
}
TSharedRef<SWidget> SBogMarbleWorkshop::PerformancePanel()
{
    auto Rows=SNew(SVerticalBox);
    Rows->AddSlot().AutoHeight()[Text(TEXT("性能加点"),17)];
    Rows->AddSlot().AutoHeight().Padding(0,5,0,5)
    [T(TAttribute<FText>::CreateLambda([this]{return FText::FromString(FString::Printf(TEXT("可分配 %02d / 46 点"),46-Draft.Stats.Total()));}),16,Gold)];
    auto Presets=SNew(SHorizontalBox);
    for(int i=0;i<4;++i)Presets->AddSlot().FillWidth(1).Padding(1,0)
        [Button(FText::FromString(Recipe[i]),[=,this]{Draft.Stats=FBogMarbleStats::Preset(i);bDirty=true;bCloseConfirm=false;Change(TEXT("已套用性能模板；仍可继续调整。"));Repaint(false);},true,Ash,10,FMargin(2,3))];
    Rows->AddSlot().AutoHeight().Padding(0,0,0,6)[Presets];
    for(int i=0;i<8;++i)Rows->AddSlot().AutoHeight().Padding(0,1)
    [SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Inset).Padding(FMargin(7,0))
        .ToolTipText(FText::FromString(AttributeNotes[i]))
     [SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
       [Text(Attributes[i],12)]
      +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(FText::FromString(TEXT("-")),[=,this]{Draft.Stats.Points[i]--;bDirty=true;bCloseConfirm=false;Repaint(false);},
          TAttribute<bool>::CreateLambda([=,this]{return Draft.Stats.Get(i)>FBogMarbleStats::Min(i);}),Mint,11,FMargin(8,0))]
      +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).HAlign(HAlign_Center)
       [SNew(SBox).WidthOverride(29).HAlign(HAlign_Center)
        [T(TAttribute<FText>::CreateLambda([=,this]{return FText::AsNumber(Draft.Stats.Get(i));}),13)]]
      +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(FText::FromString(TEXT("+")),[=,this]{if(CanIncrement(i)){Draft.Stats.Points[i]++;bDirty=true;bCloseConfirm=false;Repaint(false);}},
          TAttribute<bool>::CreateLambda([=,this]{return CanIncrement(i);}),Mint,11,FMargin(8,0))]]];
    Rows->AddSlot().AutoHeight().Padding(0,8,0,0)
    [T(TAttribute<FText>::CreateLambda([this]{return FText::FromString(FString::Printf(TEXT("体型＋体重 %d / 17"),
       Draft.Stats.Get(FBogMarbleStats::Size)+Draft.Stats.Get(FBogMarbleStats::Weight)));}),11,Ash)];
    return SNew(SBorder).BorderImage(Skin::Brush(EArt::Panel)).Padding(12)
        [SNew(SScrollBox)+SScrollBox::Slot()[Rows]];
}
bool SBogMarbleWorkshop::CanIncrement(int I) const
{
    return Draft.Stats.Total()<46&&Draft.Stats.Get(I)<10&&(I>=2||Draft.Stats.Get(0)+Draft.Stats.Get(1)<17);
}
void SBogMarbleWorkshop::Change(FString Message,bool Error){Notice=MoveTemp(Message);bError=Error;}
void SBogMarbleWorkshop::SyncFields()
{
    TGuardValue<bool> Guard(bSyncing,true);
    if(NameBox)NameBox->SetText(FText::FromString(Draft.Name));
    if(MottoBox)MottoBox->SetText(FText::FromString(Draft.Motto));
}
void SBogMarbleWorkshop::RefreshLibrary()
{
    LibraryRows->ClearChildren();
    if(Store->Library.IsEmpty())LibraryRows->AddSlot().AutoHeight().Padding(3,8)
        [SNew(STextBlock).Text(FText::FromString(TEXT("还没有保存的球卡。\n从当前草稿开始。"))).Font(BogWorkshopFont(13)).ColorAndOpacity(Ash)];
    for(const auto& S:Store->Library){
        auto Id=S.Id;auto Small=FText::FromString(S.Name+(S.Stats.Total()==46?TEXT(""):TEXT(" · 草稿")));
        LibraryRows->AddSlot().AutoHeight().Padding(0,0,0,5)[Button(Small,[=,this]{int i=Store->Index(Id);if(i!=INDEX_NONE)Select(Store->Library[i]);},true,
            TAttribute<FSlateColor>::CreateLambda([=,this]{return Draft.Id==Id?Mint:Paper;}),13)];
    }
}
void SBogMarbleWorkshop::Select(FBogMarbleSpec Card)
{
    if(bDirty){Change(TEXT("当前有未保存修改。请先保存，或重新打开工坊。"),true);return;}
    Draft=MoveTemp(Card);DeleteConfirm.Invalidate();SyncFields();Repaint(true);
    Change(TEXT("编辑球卡后可重新装入参赛位。"));
}
void SBogMarbleWorkshop::New(bool FromSlot)
{
    if(bDirty){Change(TEXT("当前有未保存修改，请先保存。"),true);return;}
    if(Store->Library.Num()>=UMarbleWorkshopSave::Capacity){Change(TEXT("球库已满（12 颗），先删除不使用的记录。"),true);return;}
    Draft=FBogMarbleSpec::Draft(FromSlot?ActiveSlot%4:0);
    if(FromSlot)
    {
        Draft.Name=FString(Names[ActiveSlot])+TEXT("复刻");
        Draft.Primary=Colors[ActiveSlot];
        Draft.TrailStyle=BogDefaultTrailForSlot(ActiveSlot);
    }
    DeleteConfirm.Invalidate();SyncFields();Repaint(true);Change(TEXT("已新建草稿。保存后加入本地球库。"));
}
bool SBogMarbleWorkshop::SaveDraft()
{
    Draft.Name=Draft.Name.TrimStartAndEnd();SyncFields();
    if(!Draft.Validate(false)){Change(TEXT("名称或点数不合规则，未保存。"),true);return false;}
    auto Old=Store->Library;
    int Index=Store->Index(Draft.Id);
    if(Index<0){if(Store->Library.Num()>=UMarbleWorkshopSave::Capacity){Change(TEXT("球库已满。"),true);return false;}Store->Library.Add(Draft);}
    else Store->Library[Index]=Draft;
    if(!Store->Write()){Store->Library=MoveTemp(Old);Change(TEXT("写入存档失败，请检查本地存档目录。"),true);return false;}
    bDirty=bCloseConfirm=false;DeleteConfirm.Invalidate();RefreshLibrary();
    Change(Draft.Stats.Legal(true)?TEXT("球卡已保存；装入后才会改变参赛位。"):TEXT("草稿已保存；分满点后可用于工坊阵容。"));
    return true;
}
bool SBogMarbleWorkshop::Install()
{
    if(!Draft.Validate(Store->bWorkshopPhysics)){Change(TEXT("请先命名并完成当前阵容需要的点数配置。"),true);return false;}
    if((bDirty||Store->Index(Draft.Id)==INDEX_NONE)&&!SaveDraft())return false;
    auto Old=Store->Slots;
    if(!Store->Apply(ActiveSlot,Draft))return false;
    if(!Store->Write()){Store->Slots=MoveTemp(Old);Change(TEXT("阵容未保存。"),true);return false;}
    if(BallInstalled)BallInstalled(ActiveSlot);
    RosterChanged();RefreshLibrary();Change(FString::Printf(TEXT("%s 已装入 %02d 号位，并设为你的小球。"),*Draft.Name,ActiveSlot+1));return true;
}
void SBogMarbleWorkshop::Remove()
{
    if(Store->Index(Draft.Id)==INDEX_NONE)return;
    for(int i=0;i<Store->Slots.Num();++i)if(Store->Slots[i].Id==Draft.Id && DeleteConfirm!=Draft.Id){
        DeleteConfirm=Draft.Id;Change(FString::Printf(TEXT("删除将清空 %02d 号位。再点一次确认。"),i+1),true);return;}
    auto Old=Store->Library, Slots=Store->Slots;
    if(!Store->Remove(Draft.Id))return;
    if(!Store->Write()){Store->Library=MoveTemp(Old);Store->Slots=MoveTemp(Slots);Change(TEXT("删除未保存。"),true);return;}
    bDirty=false;DeleteConfirm.Invalidate();Draft=Store->Library.IsEmpty()?FBogMarbleSpec::Draft():Store->Library[0];
    SyncFields();RefreshLibrary();Repaint(true);RosterChanged();Change(TEXT("已删除球卡，空出的参赛位会用预设补齐。"));
}
void SBogMarbleWorkshop::ToggleMode()
{
    const bool Was=Store->bWorkshopPhysics;
    if(!Was&&!Store->CanUsePerformance()){Change(TEXT("有已装入的球卡未分满点；补齐后重新装入，或删除该球卡。"),true);return;}
    Store->bWorkshopPhysics=!Was;
    if(!Store->Write()){Store->bWorkshopPhysics=Was;Change(TEXT("阵容模式未保存。"),true);return;}
    Change(Was?TEXT("原版阵容：涂装生效，性能沿用原球。"):TEXT("工坊阵容：15 个参赛位都用 46 点；空位用同预算模板。"));
    Repaint(false);RosterChanged();
}
void SBogMarbleWorkshop::RequestClose(bool bTrial)
{
    if(bDirty&&!bCloseConfirm){bCloseConfirm=true;Change(TEXT("有未保存修改。再次返回会放弃本次编辑。"),true);return;}
    if(bTrial)Trial();else Close();
}
FReply SBogMarbleWorkshop::OnPreviewKeyDown(const FGeometry&,const FKeyEvent& Key)
{
    if(Key.GetKey()==EKeys::Escape||Key.GetKey()==EKeys::F7){RequestClose(false);return FReply::Handled();}
    return FReply::Unhandled();
}
FBogMarbleSpec SBogMarbleWorkshop::PreviewCard() const
{
    auto Out=Draft;if(!Store->bWorkshopPhysics)Out.Stats=FBogMarbleStats::Classic(ActiveSlot);
    return Out;
}
void SBogMarbleWorkshop::Repaint(bool Texture){bPaintQueued=true;bRebake|=Texture;}
FReply SBogMarbleWorkshop::Nudge(double Y,double P,double Z)
{
    Yaw=FMath::UnwindDegrees(Yaw+Y);Pitch=FMath::Clamp(Pitch+P,-65.,65.);Zoom=FMath::Clamp(Zoom+Z,.75,1.50);Repaint(false);return FReply::Handled();
}
void SBogMarbleWorkshop::Advance(double Now)
{
    if(bSpin)Yaw=FMath::UnwindDegrees(Yaw+FMath::Clamp(Now-LastRotate,0.,.05)*42.);
    LastRotate=Now;
    if(bPaintQueued||Now-LastPaint>=.028){
        Paint(PreviewCard(),Yaw,Pitch,Zoom,bRebake);LastPaint=Now;bPaintQueued=bRebake=false;
    }
}
void SBogMarbleWorkshop::Demo(int Step)
{
    if(Step==0){
        Draft=FBogMarbleSpec::Draft(1);
        Draft.Name=TEXT("青铜信使");Draft.Motto=TEXT("从侧路追上来。");Draft.Primary=FColor(117,211,198);Draft.Accent=FColor(224,155,78);
        Draft.Pattern=4;Draft.Face=6;bDirty=true;SyncFields();bSpin=true;Repaint(true);
        Change(TEXT("给青铜信使做一张赛场涂装。"));
    }
    if(Step==1){if(!Store->bWorkshopPhysics)ToggleMode();bSpin=false;Yaw=0;Repaint(false);}
    if(Step==2){
        Draft.Stats.Points[FBogMarbleStats::Slick]--;Draft.Stats.Points[FBogMarbleStats::Accel]++;
        bDirty=true;Repaint(false);Change(TEXT("从顺滑挪 1 点给加速。"));
    }
    if(Step==3){SaveDraft();Install();}
}
