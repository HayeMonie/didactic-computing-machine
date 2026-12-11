#pragma once

#include "BogCourseEditorData.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class ABogCourseEditorScene;
class SBogCourseCanvas;
class SEditableTextBox;
class SScrollBox;
class SVerticalBox;

class SBogCourseEditor final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SBogCourseEditor) {}
        SLATE_ARGUMENT(ABogCourseEditorScene*, Scene)
        SLATE_ARGUMENT(FSimpleDelegate, Close)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    void Advance(double DeltaSeconds);
    bool SupportsKeyboardFocus() const override { return true; }
    FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
    friend class SBogCourseCanvas;

    TSharedRef<SWidget> BuildToolbar();
    TSharedRef<SWidget> BuildPalette();
    TSharedRef<SWidget> BuildBoard();
    TSharedRef<SWidget> BuildConfirmation();
    void RefreshLibrary();
    void RefreshPalette();
    void RefreshInspector();
    void NumberRow(const TCHAR* Title, double Min, double Max, double Step, TFunction<double()> Read,
        TFunction<void(double)> Write, bool bWrapTyped = false);
    void Replace(FBogCourseWorkspace Workspace, FText Feedback);
    void RequestReplace(TFunction<void()> Action);
    void Save(bool bCopy);
    void PublishMachine();
    void ExportPublished(FGuid LevelId);
    void ImportPublished();
    void PlayPublished(const FBogCustomCourse& Machine);
    void ClosePublished();
    void StartTrial();
    void StopTrial();
    FBogCustomCourse* ActiveMachine();
    const FBogCustomCourse* ActiveMachine() const;
    void SelectMachine(int32 Index);
    void AddMachine(FVector2D Position);
    void ResizeMachine(const FBogCustomCourse& Source, FVector2D Size, FVector2D Center);
    void MoveMachine(FVector2D Position);
    void RemoveMachine();
    int32 FindMachine(FVector2D Position) const;
    void FitCanvas(bool bSelectedOnly = false);
    void SetSpatialView(bool bEnabled);
    void Select(int32 Index);
    void DeleteSelected();
    void AddPart(EBogCoursePart Kind, FVector2D Position, bool bRepeat = false, double Depth = 0.);
    void DuplicateSelected();
    void Arm(EBogCoursePart Kind);
    void MoveSelected(FVector2D Position);
    void EditParameter(double FBogCoursePart::* Field, double Value);
    void Changed(FText Feedback = FText::GetEmpty());
    FText BoardStatus() const;
    FText EditorStatus() const;

    TWeakObjectPtr<ABogCourseEditorScene> Scene;
    TStrongObjectPtr<UBogCourseLibrary> Library;
    TSharedPtr<SScrollBox> SavedList;
    TSharedPtr<SScrollBox> ToolList;
    TSharedPtr<SEditableTextBox> Search;
    TSharedPtr<SVerticalBox> Inspector;
    TSharedPtr<SBogCourseCanvas> Board;
    FSlateBrush PreviewBrush;
    FSimpleDelegate Close;
    TFunction<void()> PendingAction;
    FBogCourseWorkspace Draft;
    TOptional<FBogCustomCourse> PublishedRun;
    BogCourse::FTrial Trial;
    BogCourse::FCanvasView View, ReturnView;
    BogCourse::FOrbitView Orbit, ReturnOrbit;
    TOptional<EBogCoursePart> Armed;
    FText Status;
    FText PublishedNotice;
    FText ConfirmationTitle;
    FString Query;
    TArray<EBogCoursePart> MatchingTools;
    TArray<TSharedPtr<int32>> CandyOptions;
    EBogCourseCategory Category = EBogCourseCategory::All;
    int32 Selected = INDEX_NONE;
    int32 SelectedMachine = INDEX_NONE;
    int32 BallCount = 1;
    bool bDirty = false;
    bool bTesting = false;
    bool bShowPublished = false;
    bool bRotateGizmo = false;
    bool bRedraw = true;
};
