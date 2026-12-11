#pragma once
#include "CoreMinimal.h"
#include "MarbleWorkshop.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SCompoundWidget.h"

class UTextureRenderTarget2D;
class SEditableTextBox;
class SVerticalBox;

FSlateFontInfo BogWorkshopFont(int Size,bool Bold=false);

class SBogMarbleWorkshop : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SBogMarbleWorkshop){}
        SLATE_ARGUMENT(UMarbleWorkshopSave*, Library)
        SLATE_ARGUMENT(int32, InitialSlot)
        SLATE_ARGUMENT(TFunction<void(int32)>, BallInstalled)
        SLATE_ARGUMENT(UTextureRenderTarget2D*, PreviewTexture)
        SLATE_ARGUMENT(TFunction<void(const FBogMarbleSpec&,double,double,double,bool)>, Paint)
        SLATE_ARGUMENT(TFunction<void()>, Close)
        SLATE_ARGUMENT(TFunction<void()>, RosterChanged)
        SLATE_ARGUMENT(TFunction<void()>, Trial)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    bool SupportsKeyboardFocus() const override{return true;}
    FReply OnPreviewKeyDown(const FGeometry&,const FKeyEvent& Key) override;
    void Advance(double WorldSeconds);
    void Demo(int Step);
    void SelectTrailStyle(EBogTrailStyle Style);
    bool HasUnsaved() const{return bDirty;}

private:
    UMarbleWorkshopSave* Store=nullptr;
    TFunction<void(const FBogMarbleSpec&,double,double,double,bool)> Paint;
    TFunction<void()> Close, RosterChanged, Trial;
    TFunction<void(int32)> BallInstalled;
    FBogMarbleSpec Draft;
    TSharedPtr<SVerticalBox> LibraryRows;
    TSharedPtr<SEditableTextBox> NameBox,MottoBox;
    FSlateBrush ScreenBrush;
    int32 ActiveSlot=0;
    double Yaw=0, Pitch=8., Zoom=1., LastRotate=0, LastPaint=-999.;
    bool bSpin=false,bSyncing=false,bDirty=false,bPaintQueued=false,bRebake=false,bError=false,bCloseConfirm=false;
    FGuid DeleteConfirm;
    FString Notice=TEXT("可只换皮，或切到 46 点工坊阵容。");
    void Change(FString Message,bool Error=false);
    void SyncFields();
    void RefreshLibrary();
    void Select(FBogMarbleSpec Card);
    void New(bool FromSlot);
    bool SaveDraft();
    bool Install();
    void Remove();
    void ToggleMode();
    void RequestClose(bool bTrial);
    void Repaint(bool Texture);
    FBogMarbleSpec PreviewCard() const;
    bool CanIncrement(int I) const;
    TSharedRef<SWidget> LibraryPanel();
    TSharedRef<SWidget> PreviewPanel();
    TSharedRef<SWidget> PerformancePanel();
    TSharedRef<SWidget> ParametersPanel();
    TSharedRef<SWidget> PaintPanel();
    TSharedRef<SWidget> ColorRow(bool Accent);
    TSharedRef<SWidget> Picker(bool Faces);
    TSharedRef<SWidget> TrailPicker();
    FReply Nudge(double Y,double P,double Z);
};
