#include "SBogCourseEditor.h"

#include "BogCourseEditorScene.h"
#include "BogCourseFile.h"
#include "BogWorkshopSkin.h"
#include "SBogMarbleWorkshop.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Input/DragAndDrop.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FString CourseSlot = TEXT("BogCustomCourses");
namespace Skin = BogWorkshopSkin;
using Skin::EArt;
using Skin::Gold;
using Skin::Mint;
using Skin::Muted;
using Skin::Paper;
const FLinearColor Background(.011f, .020f, .029f), Coral(.98f, .54f, .45f);

const FSlateBrush* WhiteBrush() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

const FSpinBoxStyle* NumberStyle()
{
    static const auto Style = FSpinBoxStyle(FCoreStyle::Get().GetWidgetStyle<FSpinBoxStyle>("SpinBox"))
        .SetBackgroundBrush(FSlateRoundedBoxBrush(FLinearColor(.016f,.025f,.029f), 3.f))
        .SetHoveredBackgroundBrush(FSlateRoundedBoxBrush(FLinearColor(.038f,.076f,.080f), 3.f))
        .SetActiveBackgroundBrush(FSlateRoundedBoxBrush(FLinearColor(.042f,.094f,.086f), 3.f))
        .SetInactiveFillBrush(FSlateNoResource())
        .SetHoveredFillBrush(FSlateNoResource())
        .SetActiveFillBrush(FSlateNoResource())
        .SetArrowsImage(FSlateNoResource());
    return &Style;
}

TSharedRef<STextBlock> Label(TAttribute<FText> Text, int32 Size = 13, FLinearColor Color = Paper)
{
    return SNew(STextBlock).Text(MoveTemp(Text)).Font(BogWorkshopFont(Size)).ColorAndOpacity(Color);
}

TSharedRef<STextBlock> Label(const TCHAR* Text, int32 Size = 13, FLinearColor Color = Paper)
{
    return Label(FText::FromString(Text), Size, Color);
}

TSharedRef<SWidget> Button(const TCHAR* Text, TFunction<void()> Action, FLinearColor Color = Paper,
    TAttribute<bool> Enabled = true, TAttribute<EVisibility> Visibility = EVisibility::Visible,
    FMargin Padding = FMargin(11, 8))
{
    return SNew(SButton).ButtonStyle(Skin::Button()).HAlign(HAlign_Center).ContentPadding(Padding)
        .Cursor(EMouseCursor::Hand).IsEnabled(MoveTemp(Enabled)).Visibility(MoveTemp(Visibility))
        .OnClicked_Lambda([Action = MoveTemp(Action)] { Action(); return FReply::Handled(); })
        [Label(Text, 13, Color)];
}

TSharedRef<SBorder> Surface(const TSharedRef<SWidget>& Body, float Padding = 14.f)
{
    return SNew(SBorder).BorderImage(Skin::Brush(EArt::Panel)).Padding(Padding)[Body];
}

class FBogCourseDrag final : public FDragDropOperation
{
public:
    DRAG_DROP_OPERATOR_TYPE(FBogCourseDrag, FDragDropOperation)

    EBogCoursePart Kind = EBogCoursePart::Rail;

    static TSharedRef<FBogCourseDrag> Begin(EBogCoursePart Kind)
    {
        auto Operation = MakeShared<FBogCourseDrag>();
        Operation->Kind = Kind;
        Operation->Construct();
        return Operation;
    }

    TSharedPtr<SWidget> GetDefaultDecorator() const override
    {
        if (Kind == EBogCoursePart::Count) return Surface(Label(TEXT("弹珠机"), 14, Gold), 9.f);
        const auto& Info = BogCourse::Info(Kind);
        return Surface(Label(Info.Name, 14, Info.Color), 9.f);
    }
};

class SBogVerticalSpinBox final : public SSpinBox<double>
{
public:
    void Construct(const FArguments& Args)
    {
        ApplyDrag = Args._OnValueChanged;
        SSpinBox<double>::Construct(Args);
    }

    FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        if (Event.IsTouchEvent()) return SSpinBox<double>::OnMouseButtonDown(Geometry, Event);
        if (Event.GetEffectingButton() != EKeys::LeftMouseButton || HasMouseCapture()) return FReply::Unhandled();
        DragStartValue = DragValue = GetValue();
        LastMouseY = Event.GetScreenSpacePosition().Y;
        bScrubbing = false;
        return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse).PreventThrottling();
    }

    FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        if (Event.IsTouchEvent()) return SSpinBox<double>::OnMouseMove(Geometry, Event);
        if (!HasMouseCapture()) return FReply::Unhandled();
        Scrub(Event);
        return FReply::Handled();
    }

    FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        if (Event.IsTouchEvent()) return SSpinBox<double>::OnMouseButtonUp(Geometry, Event);
        if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture()) return FReply::Unhandled();
        Scrub(Event);
        if (!bScrubbing)
        {
            return SSpinBox<double>::OnFocusReceived(Geometry, FFocusEvent(EFocusCause::Navigation, Event.GetUserIndex()))
                .ReleaseMouseCapture();
        }
        return FReply::Handled().ReleaseMouseCapture();
    }

    FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override
    {
        if (Event.GetKey() != EKeys::Escape || !HasMouseCapture()) return SSpinBox<double>::OnKeyDown(Geometry, Event);
        ApplyDrag.ExecuteIfBound(DragStartValue);
        return FReply::Handled().ReleaseMouseCapture();
    }

    FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override
    {
        if (!IsInTextMode()) return FCursorReply::Cursor(EMouseCursor::ResizeUpDown);
        return SSpinBox<double>::OnCursorQuery(Geometry, Event);
    }

private:
    void Scrub(const FPointerEvent& Event)
    {
        const double MouseY = Event.GetScreenSpacePosition().Y;
        const double Motion = LastMouseY - MouseY;
        if (!bScrubbing && FMath::Abs(Motion) <= FSlateApplication::Get().GetDragTriggerDistance()) return;
        bScrubbing = true;
        LastMouseY = MouseY;
        const double Min = GetMinSliderValue();
        const double Max = GetMaxSliderValue();
        const double Range = Max - Min;
        const double ScrubRange = FMath::Min(Range, FMath::Max(1000., FMath::Abs(DragStartValue) * 2.));
        const double Sensitivity = Range <= 2. ? .07 : Range <= 10. ? Range / 120. : ScrubRange / 420.;
        const double Multiplier = Event.IsControlDown() ? .2 : Event.IsShiftDown() ? 2. : 1.;
        DragValue = FMath::Clamp(DragValue + Motion * Sensitivity * Multiplier, Min, Max);
        const double Result = FMath::Clamp(FMath::GridSnap(DragValue, GetDelta()), Min, Max);
        if (Result != GetValue()) ApplyDrag.ExecuteIfBound(Result);
    }

    FOnValueChanged ApplyDrag;
    double DragStartValue = 0.;
    double DragValue = 0.;
    double LastMouseY = 0.;
    bool bScrubbing = false;
};

class SBogCourseTool final : public SButton
{
public:
    void Construct(const FArguments& Args, EBogCoursePart InKind)
    {
        Kind = InKind;
        SButton::Construct(Args);
    }

    FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        FReply Reply = SButton::OnMouseButtonDown(Geometry, Event);
        if (Reply.IsEventHandled() && Event.GetEffectingButton() == EKeys::LeftMouseButton)
            Reply.DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
        return Reply;
    }

    FReply OnDragDetected(const FGeometry&, const FPointerEvent&) override
    {
        return FReply::Handled().ReleaseMouseCapture().BeginDragDrop(FBogCourseDrag::Begin(Kind));
    }

private:
    EBogCoursePart Kind = EBogCoursePart::Rail;
};
}

class SBogCourseCanvas final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SBogCourseCanvas) {}
        SLATE_ARGUMENT(SBogCourseEditor*, Editor)
        SLATE_ARGUMENT(const FSlateBrush*, Brush)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Editor = Args._Editor;
        ChildSlot[SNew(SImage).Image(Args._Brush).Visibility(EVisibility::HitTestInvisible)];
        SetClipping(EWidgetClipping::ClipToBounds);
    }

    bool SupportsKeyboardFocus() const override { return true; }

    void Zoom(double Steps, FVector2D Anchor = FVector2D::ZeroVector)
    {
        if (Editor->Orbit.bEnabled)
        {
            const auto Before = Editor->Orbit.RayOrigin(Anchor, Editor->View);
            Editor->View.Zoom(Steps, FVector2D::ZeroVector);
            PanIn3D(Before - Editor->Orbit.RayOrigin(Anchor, Editor->View));
        }
        else Editor->View.Zoom(Steps, Anchor);
        if (!Editor->bTesting) ShowLocatorsUntil = FPlatformTime::Seconds() + 1.25;
        Editor->bRedraw = true;
    }

    void UpdateLocators()
    {
        if (ShowLocatorsUntil != 0. && FPlatformTime::Seconds() >= ShowLocatorsUntil)
        {
            ShowLocatorsUntil = 0.;
            Invalidate(EInvalidateWidgetReason::Paint);
        }
    }

    FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const FKey Button = Event.GetEffectingButton();
        FReply Reply = FReply::Handled().SetUserFocus(SharedThis(this));
        if (Button == EKeys::LeftMouseButton)
        {
            const int32 Machine = FindLocator(Geometry, Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
            if (Machine != INDEX_NONE)
            {
                HoveredLocator = INDEX_NONE;
                Editor->SelectMachine(Machine);
                Editor->Select(INDEX_NONE);
                Editor->FitCanvas(true);
                return Reply;
            }
        }
        if (Editor->Orbit.bEnabled) return MouseDown3D(Geometry, Event, Reply);
        if (Button == EKeys::MiddleMouseButton)
        {
            Drag = EDrag::Pan;
            PanAnchor = ToWorld(Geometry, Event.GetScreenSpacePosition());
            return Reply.CaptureMouse(SharedThis(this));
        }
        if (Editor->bTesting) return FReply::Unhandled();
        if (Button == EKeys::RightMouseButton)
        {
            Editor->Armed.Reset();
            return Reply;
        }
        if (Button != EKeys::LeftMouseButton) return FReply::Unhandled();

        const FVector2D Local = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        const FVector2D Point = ToWorld(Geometry, Event.GetScreenSpacePosition());
        if (Editor->Armed.IsSet())
        {
            Editor->AddPart(Editor->Armed.GetValue(), Point, Event.IsShiftDown());
            return Reply;
        }

        if (const auto* Machine = Editor->ActiveMachine(); Machine && OnResizeHandle(Geometry, Local, *Machine))
        {
            ResizeSource = *Machine;
            const auto Bounds = Machine->CanvasBounds();
            Grip = Point - FVector2D(Bounds.Max.X, Bounds.Min.Y);
            Editor->Select(INDEX_NONE);
            Drag = EDrag::Resize;
            return Reply.CaptureMouse(SharedThis(this));
        }
        Editor->SelectMachine(Editor->FindMachine(Point));
        const auto* Machine = Editor->ActiveMachine();
        if (!Machine) return Reply;

        const FVector2D PartPoint = Point - Machine->CanvasPosition;
        if (Machine->CanvasBounds().IsInsideOrOn(Point))
        {
            for (int32 I = Machine->Parts.Num() - 1; I >= 0; --I)
            {
                if (!BogCourse::HitPart(Machine->Parts[I], PartPoint)) continue;
                Editor->Select(I);
                Grip = PartPoint - Machine->Parts[I].Position;
                Drag = EDrag::Part;
                return Reply.CaptureMouse(SharedThis(this));
            }
        }
        Editor->Select(INDEX_NONE);
        Grip = Point - Machine->CanvasPosition;
        Drag = EDrag::Machine;
        return Reply.CaptureMouse(SharedThis(this));
    }

    FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        if (!HasMouseCapture())
        {
            const int32 Hover = FindLocator(Geometry, Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
            if (HoveredLocator != Hover)
            {
                HoveredLocator = Hover;
                Invalidate(EInvalidateWidgetReason::Paint);
            }
            return FReply::Unhandled();
        }
        if (Editor->Orbit.bEnabled) DragIn3D(Geometry, Event);
        else DragTo(ToWorld(Geometry, Event.GetScreenSpacePosition()));
        return FReply::Handled();
    }

    FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const FKey Expected = Drag == EDrag::Orbit ? EKeys::RightMouseButton :
            Drag == EDrag::Pan ? EKeys::MiddleMouseButton : EKeys::LeftMouseButton;
        if (Drag == EDrag::None || Event.GetEffectingButton() != Expected || !HasMouseCapture()) return FReply::Unhandled();
        if (Editor->Orbit.bEnabled) DragIn3D(Geometry, Event);
        else DragTo(ToWorld(Geometry, Event.GetScreenSpacePosition()));
        Drag = EDrag::None;
        ResizeSource.Reset();
        return FReply::Handled().ReleaseMouseCapture();
    }

    void OnMouseCaptureLost(const FCaptureLostEvent&) override
    {
        Drag = EDrag::None;
        ResizeSource.Reset();
    }

    void OnMouseLeave(const FPointerEvent& Event) override
    {
        SCompoundWidget::OnMouseLeave(Event);
        if (HoveredLocator == INDEX_NONE) return;
        HoveredLocator = INDEX_NONE;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        if (HasMouseCapture()) return FReply::Handled();
        Zoom(Event.GetWheelDelta(), UnitPoint(Geometry, Event.GetScreenSpacePosition()));
        return FReply::Handled();
    }

    FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override
    {
        if (Drag == EDrag::None && FindLocator(Geometry, Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) != INDEX_NONE)
            return FCursorReply::Cursor(EMouseCursor::Hand);
        if (Editor->Orbit.bEnabled)
        {
            if (Drag == EDrag::Orbit || Drag == EDrag::Pan) return FCursorReply::Cursor(EMouseCursor::CardinalCross);
            if (Drag == EDrag::Gizmo || Editor->Armed.IsSet()) return FCursorReply::Cursor(EMouseCursor::Crosshairs);
            if (!Editor->bTesting && FindHandle(Geometry, Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())).IsSet())
                return FCursorReply::Cursor(EMouseCursor::Hand);
            return FCursorReply::Unhandled();
        }
        if (Drag == EDrag::Pan || Drag == EDrag::Machine) return FCursorReply::Cursor(EMouseCursor::CardinalCross);
        if (Drag == EDrag::Resize || (!Editor->bTesting && !Editor->Armed.IsSet() && Editor->ActiveMachine() &&
            OnResizeHandle(Geometry, Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), *Editor->ActiveMachine())))
            return FCursorReply::Cursor(EMouseCursor::ResizeSouthEast);
        if (Editor->Armed.IsSet()) return FCursorReply::Cursor(EMouseCursor::Crosshairs);
        return FCursorReply::Unhandled();
    }

    FReply OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event) override
    {
        const auto Tool = Event.GetOperationAs<FBogCourseDrag>();
        if (!Tool || Editor->bTesting) return FReply::Unhandled();
        Place(Geometry, Event.GetScreenSpacePosition(), Tool->Kind, Event.IsShiftDown());
        return FReply::Handled().SetUserFocus(SharedThis(this));
    }

    FReply OnKeyDown(const FGeometry&, const FKeyEvent& Event) override
    {
        const FKey Key = Event.GetKey();
        if (HasMouseCapture() && Key == EKeys::Escape && Drag == EDrag::Gizmo)
        {
            ApplyGizmo(0.);
            Editor->bDirty = bInitiallyDirty;
            Editor->Status = InitialStatus;
            Drag = EDrag::None;
            return FReply::Handled().ReleaseMouseCapture();
        }
        if (Editor->Orbit.bEnabled && Event.IsAltDown() &&
            (Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Up || Key == EKeys::Down))
        {
            const double Yaw = Key == EKeys::Left ? 10. : Key == EKeys::Right ? -10. : 0.;
            const double Pitch = Key == EKeys::Up ? -10. : Key == EKeys::Down ? 10. : 0.;
            OrbitBy(Yaw, Pitch);
            return FReply::Handled();
        }
        if (Key == EKeys::Home || Key == EKeys::F)
        {
            Editor->FitCanvas(Key == EKeys::F);
            return FReply::Handled();
        }
        if (Editor->bTesting) return FReply::Unhandled();
        const auto* Machine = Editor->ActiveMachine();
        if (Editor->Orbit.bEnabled && (Key == EKeys::W || Key == EKeys::E))
        {
            Editor->bRotateGizmo = Key == EKeys::E;
            Invalidate(EInvalidateWidgetReason::Paint);
            return FReply::Handled();
        }
        if (Key == EKeys::Enter && Editor->Armed.IsSet())
        {
            Editor->AddPart(Editor->Armed.GetValue(), Machine ? Machine->CanvasPosition : Editor->View.Center,
                Event.IsShiftDown(), PlacementDepth(Editor->Armed.GetValue()));
            return FReply::Handled();
        }
        if (!Machine || !Machine->Parts.IsValidIndex(Editor->Selected)) return FReply::Unhandled();
        const auto& Part = Machine->Parts[Editor->Selected];
        if (Key == EKeys::Delete) Editor->DeleteSelected();
        else if ((Key == EKeys::Q || Key == EKeys::E) && BogCourse::Info(Part.Kind).bAngle)
            Editor->EditParameter(&FBogCoursePart::Angle, Part.Angle + (Key == EKeys::Q ? 5. : -5.));
        else if (Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Up || Key == EKeys::Down)
        {
            const double Step = Event.IsShiftDown() ? 10. : 1.;
            const FVector2D Offset(Key == EKeys::Left ? -Step : Key == EKeys::Right ? Step : 0.,
                Key == EKeys::Up ? Step : Key == EKeys::Down ? -Step : 0.);
            Editor->MoveSelected(Part.Position + Offset);
        }
        else return FReply::Unhandled();
        return FReply::Handled();
    }

    int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool ParentEnabled) const override
    {
        const int32 BoardLayer = SCompoundWidget::OnPaint(Args, Geometry, Culling, Elements, Layer, Style, ParentEnabled);
        if (Editor->bTesting) return BoardLayer;
        if (Editor->Orbit.bEnabled) return PaintLocators(Geometry, Elements, Paint3D(Geometry, Elements, BoardLayer));
        const FBox2D Screen(FVector2D::ZeroVector, Geometry.GetLocalSize());
        for (int32 I = 0; I < Editor->Draft.Machines.Num(); ++I)
        {
            const auto& Machine = Editor->Draft.Machines[I];
            const auto Bounds = Machine.CanvasBounds();
            const FVector2D TL = ToLocal(Geometry, {Bounds.Min.X, Bounds.Max.Y});
            const FVector2D BR = ToLocal(Geometry, {Bounds.Max.X, Bounds.Min.Y});
            if (!Screen.Intersect(FBox2D(TL, BR))) continue;
            const bool bActive = Editor->SelectedMachine == I;
            const auto Color = bActive ? Mint : Gold;
            const bool bRoomForControls = (BR - TL).GetMin() >= 2. * LocatorHalfSize;
            if (bRoomForControls && Screen.IsInsideOrOn(TL) && BR.X - TL.X > 30.)
            {
                const double Rim = Geometry.GetLocalSize().Y * BogCourse::CabinetRim / (2. * Editor->View.HalfSpan);
                const FVector2D TitlePos(TL.X + 3., FMath::Max(3., TL.Y - Rim - 18.));
                const FVector2D TextPos = TitlePos + FVector2D(4., 1.);
                const float NameWidth = FMath::Clamp(Machine.Name.Len() * 12.f + 12.f, 48.f, 230.f);
                FSlateDrawElement::MakeBox(Elements, BoardLayer + 1, Geometry.ToPaintGeometry(
                    FVector2f(NameWidth, 18.f), FSlateLayoutTransform(FVector2f(TitlePos))),
                    WhiteBrush(), ESlateDrawEffect::None, Background);
                FSlateDrawElement::MakeText(Elements, BoardLayer + 2, Geometry.ToPaintGeometry(
                    FVector2f(NameWidth, 18.f), FSlateLayoutTransform(FVector2f(TextPos))),
                    Machine.Name, BogWorkshopFont(11), ESlateDrawEffect::None, Color);
            }
            if (bActive && bRoomForControls && Screen.IsInsideOrOn(BR))
                FSlateDrawElement::MakeBox(Elements, BoardLayer + 3, Geometry.ToPaintGeometry(
                    FVector2f(10.f, 10.f), FSlateLayoutTransform(FVector2f(BR - FVector2D(5., 5.)))),
                    WhiteBrush(), ESlateDrawEffect::None, Mint);
        }
        return PaintLocators(Geometry, Elements, BoardLayer + 3);
    }

private:
    enum class EDrag { None, Pan, Part, Machine, Resize, Orbit, Gizmo };

    struct FGizmoStroke
    {
        TArray<FVector2f> Points;
        int32 Axis;
    };

    struct FGizmoHandle
    {
        FVector2D Motion;
        int32 Axis;
    };

    struct FMachineLocator
    {
        FVector2D Point;
        FVector2D Direction = FVector2D::ZeroVector;
        bool bInteractive = false;
    };

    static constexpr double LocatorHalfSize = 14.;
    static constexpr int32 RingSteps = 48;

    static FVector GizmoAxis(int32 Axis)
    {
        static const FVector Axes[] = {FVector::RightVector, -FVector::ForwardVector, FVector::UpVector};
        return Axes[Axis];
    }

    static FLinearColor AxisColor(int32 Axis)
    {
        static const FLinearColor Colors[] = {
            FLinearColor(.99f, .23f, .23f), FLinearColor(.28f, .91f, .42f), FLinearColor(.24f, .65f, 1.f)};
        return Colors[Axis];
    }

    const FBogCoursePart* SelectedPart() const
    {
        const auto* Machine = Editor->ActiveMachine();
        return Machine && Machine->Parts.IsValidIndex(Editor->Selected) ? &Machine->Parts[Editor->Selected] : nullptr;
    }

    FVector2D Project(const FGeometry& Geometry, FVector World) const
    {
        const FVector2D Unit = Editor->Orbit.Project(World, Editor->View);
        return FVector2D(1. + Unit.X, 1. - Unit.Y) * Geometry.GetLocalSize() * .5;
    }

    FVector2D MachineHalfSize(const FGeometry& Geometry, const FBogCustomCourse& Machine, FVector2D Center) const
    {
        const auto Half = Machine.Dimensions * .5 + FVector2D(BogCourse::CabinetRim);
        const auto P = Machine.CanvasPosition;
        const auto Right = Project(Geometry, FVector(0., P.X + Half.X, P.Y)) - Center;
        const auto Up = Project(Geometry, FVector(0., P.X, P.Y + Half.Y)) - Center;
        return Right.GetAbs() + Up.GetAbs();
    }

    TOptional<FMachineLocator> Locator(const FGeometry& Geometry, const FBogCustomCourse& Machine) const
    {
        constexpr double Inset = 15.;
        const auto Size = Geometry.GetLocalSize();
        if (Size.GetMin() <= 2. * Inset) return {};
        const auto Center = Project(Geometry, FVector(0., Machine.CanvasPosition.X, Machine.CanvasPosition.Y));
        const FBox2D Screen(FVector2D::ZeroVector, Size);
        if (Screen.IsInsideOrOn(Center))
        {
            const bool bTiny = MachineHalfSize(Geometry, Machine, Center).GetMin() < LocatorHalfSize;
            if (!bTiny && ShowLocatorsUntil == 0.) return {};
            return FMachineLocator{Center, FVector2D::ZeroVector, bTiny};
        }
        const auto Mid = Size * .5;
        const auto Delta = Center - Mid;
        const double Fraction = 1. / (Delta.GetAbs() / (Mid - FVector2D(Inset))).GetAbsMax();
        return FMachineLocator{Mid + Delta * Fraction, Delta.GetSafeNormal(), true};
    }

    int32 FindLocator(const FGeometry& Geometry, FVector2D Local) const
    {
        if (Editor->bTesting || Editor->Armed.IsSet() || HasMouseCapture()) return INDEX_NONE;
        int32 Found = INDEX_NONE;
        double Best = FMath::Square(12.);
        for (int32 I = 0; I < Editor->Draft.Machines.Num(); ++I)
        {
            const auto Marker = Locator(Geometry, Editor->Draft.Machines[I]);
            if (!Marker || !Marker->bInteractive) continue;
            const double Distance = FVector2D::DistSquared(Local, Marker->Point);
            if (Distance >= Best) continue;
            Best = Distance;
            Found = I;
        }
        return Found;
    }

    int32 PaintLocators(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const
    {
        const auto Paint = Geometry.ToPaintGeometry();
        TOptional<FVector2D> LabelPoint;
        for (int32 I = 0; I < Editor->Draft.Machines.Num(); ++I)
        {
            const auto Marker = Locator(Geometry, Editor->Draft.Machines[I]);
            if (!Marker) continue;
            const bool bHovered = HoveredLocator == I && !Editor->Armed.IsSet() && !HasMouseCapture();
            const auto Color = bHovered ? Paper : I == Editor->SelectedMachine ? Mint : Gold;
            const FVector2f Point(Marker->Point);
            const auto Line = [&](const TArray<FVector2f>& Points)
            {
                FSlateDrawElement::MakeLines(Elements, Layer + 1, Paint, Points, ESlateDrawEffect::None, Background, true, 5.f);
                FSlateDrawElement::MakeLines(Elements, Layer + 2, Paint, Points, ESlateDrawEffect::None, Color, true, 2.f);
            };
            if (Marker->Direction.IsNearlyZero())
            {
                const FVector2f Top(0.f, -8.f), Right(8.f, 0.f);
                Line({Point + Top, Point + Right, Point - Top, Point - Right, Point + Top});
                for (const auto& Axis : {Top, Right})
                {
                    Line({Point + Axis, Point + Axis * 1.5f});
                    Line({Point - Axis, Point - Axis * 1.5f});
                }
            }
            else
            {
                const FVector2f Tip(Marker->Direction);
                const FVector2f Side(-Tip.Y, Tip.X);
                Line({Point - Tip * 5.f + Side * 7.f, Point + Tip * 5.f, Point - Tip * 5.f - Side * 7.f});
            }
            if (bHovered) LabelPoint = Marker->Point;
        }
        if (LabelPoint)
        {
            const auto& Name = Editor->Draft.Machines[HoveredLocator].Name;
            const auto Size = Geometry.GetLocalSize();
            const double Width = FMath::Min(Size.X - 8., Name.Len() * 12. + 16.);
            const double X = FMath::Clamp(LabelPoint->X - Width * .5, 4., Size.X - Width - 4.);
            const double Y = LabelPoint->Y >= 36. ? LabelPoint->Y - 34. : LabelPoint->Y + 14.;
            const FVector2f TopLeft(X, Y);
            FSlateDrawElement::MakeBox(Elements, Layer + 3,
                Geometry.ToPaintGeometry(FVector2f(Width, 20.f), FSlateLayoutTransform(TopLeft)),
                WhiteBrush(), ESlateDrawEffect::None, Background);
            FSlateDrawElement::MakeText(Elements, Layer + 4,
                Geometry.ToPaintGeometry(FVector2f(Width - 16., 20.f), FSlateLayoutTransform(TopLeft + FVector2f(8.f, 2.f))),
                Name, BogWorkshopFont(11), ESlateDrawEffect::None, Paper);
        }
        return Layer + 4;
    }

    FVector PartCenter(const FBogCustomCourse& Machine, const FBogCoursePart& Part) const
    {
        const auto Point = Machine.CanvasPosition + Part.Position;
        return {-Part.Depth, Point.X, Point.Y};
    }

    bool BuildGizmo(const FGeometry& Geometry, TArray<FGizmoStroke, TInlineAllocator<3>>& Strokes) const
    {
        const auto* Part = SelectedPart();
        if (!Part || Editor->Armed.IsSet() || (Editor->bRotateGizmo && Editor->Selected < 2)) return false;
        const auto Center = PartCenter(*Editor->ActiveMachine(), *Part);
        const double UnitsPerPixel = 2. * Editor->View.HalfSpan / Geometry.GetLocalSize().X;
        for (int32 I = 0; I < 3; ++I)
        {
            auto& Stroke = Strokes.AddDefaulted_GetRef();
            Stroke.Axis = I;
            if (!Editor->bRotateGizmo)
            {
                const auto Axis = GizmoAxis(I) * UnitsPerPixel;
                Stroke.Points = {FVector2f(Project(Geometry, Center + Axis * 9.)), FVector2f(Project(Geometry, Center + Axis * 69.))};
                continue;
            }
            FVector Normal = GizmoAxis(I);
            if (I == 0) Normal = FQuat(FVector::UpVector, FMath::DegreesToRadians(Part->RotateZ)).RotateVector(Normal);
            if (I == 1) Normal = -Part->SceneTilt().GetAxisX();
            FVector A, B;
            Normal.FindBestAxisVectors(A, B);
            if (FVector::DotProduct(FVector::CrossProduct(A, B), Normal) < 0.) B = -B;
            for (int32 Step = 0; Step <= RingSteps; ++Step)
            {
                const double Angle = Step * UE_TWO_PI / RingSteps;
                const auto Offset = (A * FMath::Cos(Angle) + B * FMath::Sin(Angle)) * (46. * UnitsPerPixel);
                Stroke.Points.Add(FVector2f(Project(Geometry, Center + Offset)));
            }
        }
        return true;
    }

    TOptional<FGizmoHandle> FindHandle(const FGeometry& Geometry, FVector2D Mouse) const
    {
        TArray<FGizmoStroke, TInlineAllocator<3>> Strokes;
        if (!BuildGizmo(Geometry, Strokes)) return {};
        TOptional<FGizmoHandle> Hit;
        double Best = 8. * 8.;
        for (const auto& Stroke : Strokes)
        {
            for (int32 I = 1; I < Stroke.Points.Num(); ++I)
            {
                const FVector2D Start(Stroke.Points[I - 1]), Line(FVector2D(Stroke.Points[I]) - Start);
                const double LengthSquared = Line.SizeSquared();
                if (LengthSquared < (Editor->bRotateGizmo ? .04 : 36.)) continue;
                const double T = FMath::Clamp(FVector2D::DotProduct(Mouse - Start, Line) / LengthSquared, 0., 1.);
                const double Distance = FVector2D::DistSquared(Mouse, Start + Line * T);
                if (Distance >= Best) continue;
                Best = Distance;
                const double Units = Editor->bRotateGizmo ? 360. / RingSteps : 120. * Editor->View.HalfSpan / Geometry.GetLocalSize().X;
                Hit = FGizmoHandle{Line * (Units / LengthSquared), Stroke.Axis};
            }
        }
        return Hit;
    }

    int32 Paint3D(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const
    {
        const FBox2D Screen(FVector2D::ZeroVector, Geometry.GetLocalSize());
        for (int32 I = 0; I < Editor->Draft.Machines.Num(); ++I)
        {
            const auto& Machine = Editor->Draft.Machines[I];
            const auto Bounds = Machine.CanvasBounds();
            const auto Center = Project(Geometry, FVector(0., Machine.CanvasPosition.X, Machine.CanvasPosition.Y));
            if (MachineHalfSize(Geometry, Machine, Center).GetMin() < LocatorHalfSize) continue;
            const auto Title = Project(Geometry, FVector(0., Bounds.Min.X, Bounds.Max.Y)) + FVector2D(4., -19.);
            if (!Screen.IsInsideOrOn(Title)) continue;
            FSlateDrawElement::MakeText(Elements, Layer + 1,
                Geometry.ToPaintGeometry(FVector2f(180.f, 18.f), FSlateLayoutTransform(FVector2f(Title))),
                Machine.Name, BogWorkshopFont(11), ESlateDrawEffect::None, Editor->SelectedMachine == I ? Mint : Gold);
        }
        TArray<FGizmoStroke, TInlineAllocator<3>> Strokes;
        if (!BuildGizmo(Geometry, Strokes)) return Layer + 1;
        for (const auto& Stroke : Strokes)
        {
            const auto Color = Drag == EDrag::Gizmo && GizmoHandle.Axis == Stroke.Axis ? Gold : AxisColor(Stroke.Axis);
            FSlateDrawElement::MakeLines(Elements, Layer + 2, Geometry.ToPaintGeometry(), Stroke.Points,
                ESlateDrawEffect::None, FLinearColor::Black, true, 5.f);
            FSlateDrawElement::MakeLines(Elements, Layer + 3, Geometry.ToPaintGeometry(), Stroke.Points,
                ESlateDrawEffect::None, Color, true, 2.5f);
            if (Editor->bRotateGizmo) continue;
            const FVector2f Tip = Stroke.Points.Last();
            const FVector2f Along = (Tip - Stroke.Points[0]).GetSafeNormal();
            if (Along.IsNearlyZero()) continue;
            const FVector2f Side(-Along.Y, Along.X);
            FSlateDrawElement::MakeLines(Elements, Layer + 3, Geometry.ToPaintGeometry(),
                {Tip - Along * 10.f + Side * 4.f, Tip, Tip - Along * 10.f - Side * 4.f}, ESlateDrawEffect::None, Color, true, 3.f);
            FSlateDrawElement::MakeText(Elements, Layer + 4,
                Geometry.ToPaintGeometry(FVector2f(14.f, 17.f), FSlateLayoutTransform(Tip + Along * 7.f - FVector2f(5.f, 7.f))),
                FString::Chr(TEXT("XYZ")[Stroke.Axis]), BogWorkshopFont(12), ESlateDrawEffect::None, Color);
        }
        return Layer + 4;
    }

    double PlacementDepth(EBogCoursePart Kind) const
    {
        const auto* Part = SelectedPart();
        return Editor->Orbit.bEnabled && Kind != EBogCoursePart::Count && Part ? Part->Depth : 0.;
    }

    void Place(const FGeometry& Geometry, FVector2D Screen, EBogCoursePart Kind, bool bRepeat)
    {
        const double Depth = PlacementDepth(Kind);
        if (!Editor->Orbit.bEnabled)
        {
            Editor->AddPart(Kind, ToWorld(Geometry, Screen), bRepeat);
            return;
        }
        if (const auto Point = PlacementPoint(Geometry, Screen, Depth))
            Editor->AddPart(Kind, Point.GetValue(), bRepeat, Depth);
        else Editor->Status = FText::FromString(TEXT("请稍微转动视角，再放置机关。"));
    }

    TOptional<FVector2D> PlacementPoint(const FGeometry& Geometry, FVector2D Screen, double Depth = 0.) const
    {
        const auto Direction = Editor->Orbit.Rotation().Vector();
        if (FMath::Abs(Direction.X) < .08) return {};
        const auto Origin = Editor->Orbit.RayOrigin(UnitPoint(Geometry, Screen), Editor->View);
        const auto Point = Origin + Direction * ((-Depth - Origin.X) / Direction.X);
        return FVector2D(Point.Y, Point.Z);
    }

    void PickPart(const FGeometry& Geometry, FVector2D Screen, int32& MachineIndex, int32& PartIndex) const
    {
        const auto Direction = Editor->Orbit.Rotation().Vector();
        const auto Origin = Editor->Orbit.RayOrigin(UnitPoint(Geometry, Screen), Editor->View);
        double Best = TNumericLimits<double>::Max();
        for (int32 M = 0; M < Editor->Draft.Machines.Num(); ++M)
        {
            const auto& Machine = Editor->Draft.Machines[M];
            for (int32 I = 0; I < Machine.Parts.Num(); ++I)
            {
                const auto& Part = Machine.Parts[I];
                const auto Center = PartCenter(Machine, Part);
                const auto Tilt = Part.SceneTilt();
                const auto LocalDirection = Tilt.UnrotateVector(Direction);
                const auto LocalOrigin = Tilt.UnrotateVector(Origin - Center);
                double Distance = TNumericLimits<double>::Max();
                if (FMath::Abs(LocalDirection.X) > .05)
                {
                    for (const double Face : {-14., 0., 14.})
                    {
                        const double T = (Face - LocalOrigin.X) / LocalDirection.X;
                        const auto Hit = LocalOrigin + LocalDirection * T;
                        if (BogCourse::HitPart(Part, Part.Position + FVector2D(Hit.Y, Hit.Z)))
                            Distance = FMath::Min(Distance, T);
                    }
                }
                if (Distance == TNumericLimits<double>::Max())
                {
                    // Pick the physical edge when the part is viewed side-on.
                    const auto Near = [&](FVector2D A, FVector2D B, double Radius)
                    {
                        const auto Start = FVector(0., A.X - Part.Position.X, A.Y - Part.Position.Y);
                        const auto End = FVector(0., B.X - Part.Position.X, B.Y - Part.Position.Y);
                        const double T = -FVector::DotProduct(LocalOrigin, LocalDirection);
                        const double Range = FMath::Max3((End - Start).Size(), (End + Start).Size(), Radius) + Radius * 2.;
                        FVector RayHit, EdgeHit;
                        FMath::SegmentDistToSegmentSafe(LocalOrigin + LocalDirection * (T - Range),
                            LocalOrigin + LocalDirection * (T + Range), Start, End, RayHit, EdgeHit);
                        if (FVector::DistSquared(RayHit, EdgeHit) <= FMath::Square(Radius))
                            Distance = FMath::Min(Distance, FVector::DotProduct(RayHit - LocalOrigin, LocalDirection));
                    };
                    const auto Shape = BogCourse::Info(Part.Kind).Shape;
                    if (Part.Kind == EBogCoursePart::Finish)
                        Near(Part.Position - FVector2D(Part.Size * .5, 0.), Part.Position + FVector2D(Part.Size * .5, 0.), 14.);
                    else if (Shape == EBogCourseShape::Circle || Shape == EBogCourseShape::Zone)
                        Near(Part.Position, Part.Position, FMath::Min(Part.Size * .5, 21.));
                    else
                        for (const auto& Edge : BogCourse::Segments(BogCourse::MovingPart(Part, 0., false))) Near(Edge.A, Edge.B, 14.);
                }
                if (Distance >= Best) continue;
                Best = Distance;
                MachineIndex = M;
                PartIndex = I;
            }
        }
    }

    FReply MouseDown3D(const FGeometry& Geometry, const FPointerEvent& Event, FReply Reply)
    {
        const auto Button = Event.GetEffectingButton();
        const auto Screen = Event.GetScreenSpacePosition();
        LastMouse = DragStart = Geometry.AbsoluteToLocal(Screen);
        if (Button == EKeys::MiddleMouseButton || Button == EKeys::RightMouseButton)
        {
            if (Button == EKeys::RightMouseButton) Editor->Armed.Reset();
            Drag = Button == EKeys::RightMouseButton ? EDrag::Orbit : EDrag::Pan;
            return Reply.CaptureMouse(SharedThis(this)).PreventThrottling();
        }
        if (Button != EKeys::LeftMouseButton || Editor->bTesting) return FReply::Unhandled();
        if (Editor->Armed.IsSet())
        {
            Place(Geometry, Screen, Editor->Armed.GetValue(), Event.IsShiftDown());
            return Reply;
        }
        if (const auto Hit = FindHandle(Geometry, DragStart))
        {
            GizmoHandle = Hit.GetValue();
            InitialPart = *SelectedPart();
            bInitiallyDirty = Editor->bDirty;
            InitialStatus = Editor->Status;
            Drag = EDrag::Gizmo;
            return Reply.CaptureMouse(SharedThis(this)).PreventThrottling();
        }
        int32 MachineIndex = INDEX_NONE, PartIndex = INDEX_NONE;
        PickPart(Geometry, Screen, MachineIndex, PartIndex);
        if (MachineIndex == INDEX_NONE)
            if (const auto Point = PlacementPoint(Geometry, Screen)) MachineIndex = Editor->FindMachine(Point.GetValue());
        Editor->SelectMachine(MachineIndex);
        Editor->Select(PartIndex);
        return Reply;
    }

    void PanIn3D(FVector Offset)
    {
        Editor->View.Center += FVector2D(Offset.Y, Offset.Z);
        Editor->Orbit.Depth -= Offset.X;
    }

    void OrbitBy(double Yaw, double Pitch)
    {
        Editor->Orbit.Yaw = FRotator::NormalizeAxis(Editor->Orbit.Yaw + Yaw);
        Editor->Orbit.Pitch = FMath::Clamp(Editor->Orbit.Pitch + Pitch, -82., 82.);
        Editor->bRedraw = true;
    }

    void DragIn3D(const FGeometry& Geometry, const FPointerEvent& Event)
    {
        const auto Local = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        const auto Delta = Local - LastMouse;
        LastMouse = Local;
        if (Drag == EDrag::Orbit) OrbitBy(-Delta.X * .42, Delta.Y * .42);
        else if (Drag == EDrag::Pan)
        {
            const FVector2D Offset = Delta * (2. * Editor->View.HalfSpan) / Geometry.GetLocalSize();
            PanIn3D(Editor->Orbit.Rotation().RotateVector(FVector(0., -Offset.X, Offset.Y)));
        }
        else if (Drag == EDrag::Gizmo)
        {
            double Value = FVector2D::DotProduct(Local - DragStart, GizmoHandle.Motion);
            if (Event.IsControlDown()) Value = FMath::GridSnap(Value, Editor->bRotateGizmo ? 15. : 10.);
            ApplyGizmo(Value);
        }
        Editor->bRedraw = true;
    }

    void ApplyGizmo(double Delta)
    {
        const int32 Axis = GizmoHandle.Axis;
        if (Editor->bRotateGizmo)
        {
            static constexpr double FBogCoursePart::* Fields[] = {&FBogCoursePart::RotateX, &FBogCoursePart::Angle, &FBogCoursePart::RotateZ};
            Editor->EditParameter(Fields[Axis], InitialPart.*Fields[Axis] + (Axis == 1 ? -Delta : Delta));
        }
        else if (Axis == 1) Editor->EditParameter(&FBogCoursePart::Depth, InitialPart.Depth + Delta);
        else Editor->MoveSelected(InitialPart.Position + FVector2D(Axis == 0 ? Delta : 0., Axis == 2 ? Delta : 0.));
    }

    void DragTo(FVector2D Point)
    {
        switch (Drag)
        {
        case EDrag::Pan:
            Editor->View.Center += PanAnchor - Point;
            Editor->bRedraw = true;
            break;
        case EDrag::Part:
            if (const auto* Machine = Editor->ActiveMachine()) Editor->MoveSelected(Point - Machine->CanvasPosition - Grip);
            break;
        case EDrag::Machine: Editor->MoveMachine(Point - Grip); break;
        case EDrag::Resize:
        {
            const auto Bounds = ResizeSource->CanvasBounds();
            const FVector2D Anchor(Bounds.Min.X, Bounds.Max.Y);
            const FVector2D Corner = Point - Grip;
            const FVector2D Size = BogCourse::ClampMachineSize({Corner.X - Anchor.X, Anchor.Y - Corner.Y});
            Editor->ResizeMachine(ResizeSource.GetValue(), Size, Anchor + FVector2D(Size.X, -Size.Y) * .5);
            break;
        }
        default: break;
        }
    }

    static FVector2D UnitPoint(const FGeometry& Geometry, FVector2D Screen)
    {
        const FVector2D Local = Geometry.AbsoluteToLocal(Screen);
        const FVector2D Size = Geometry.GetLocalSize();
        return {Local.X / Size.X * 2. - 1., 1. - Local.Y / Size.Y * 2.};
    }

    FVector2D ToWorld(const FGeometry& Geometry, FVector2D Screen) const
    {
        return Editor->View.ToWorld(UnitPoint(Geometry, Screen));
    }

    FVector2D ToLocal(const FGeometry& Geometry, FVector2D World) const
    {
        const auto N = Editor->View.ToUnit(World);
        const FVector2D Size = Geometry.GetLocalSize();
        return {(N.X + 1.) * .5 * Size.X, (1. - N.Y) * .5 * Size.Y};
    }

    bool OnResizeHandle(const FGeometry& Geometry, FVector2D Local, const FBogCustomCourse& Machine) const
    {
        const auto Size = (Machine.Dimensions * Geometry.GetLocalSize()) / (2. * Editor->View.HalfSpan);
        if (Size.GetMin() < 2. * LocatorHalfSize) return false;
        const auto Bounds = Machine.CanvasBounds();
        return FVector2D::DistSquared(Local, ToLocal(Geometry, {Bounds.Max.X, Bounds.Min.Y})) <= FMath::Square(12.);
    }

    SBogCourseEditor* Editor = nullptr;
    EDrag Drag = EDrag::None;
    FVector2D Grip = FVector2D::ZeroVector;
    FVector2D PanAnchor = FVector2D::ZeroVector;
    TOptional<FBogCustomCourse> ResizeSource;
    FVector2D LastMouse = FVector2D::ZeroVector;
    FVector2D DragStart = FVector2D::ZeroVector;
    FGizmoHandle GizmoHandle{};
    FBogCoursePart InitialPart;
    FText InitialStatus;
    double ShowLocatorsUntil = 0.;
    int32 HoveredLocator = INDEX_NONE;
    bool bInitiallyDirty = false;
};

void SBogCourseEditor::Construct(const FArguments& Args)
{
    Scene = Args._Scene;
    Close = Args._Close;
    Library.Reset(UBogCourseLibrary::Load(CourseSlot));
    Draft = Library->Workspaces.IsEmpty() ? FBogCourseWorkspace::WithMachine(FBogCustomCourse::Example()) : Library->Workspaces[0];
    SelectedMachine = Draft.Machines.IsEmpty() ? INDEX_NONE : 0;
    for (int32 I = 0; I < int32(EBogCandy::Count); ++I) CandyOptions.Add(MakeShared<int32>(I));
    if (const auto* Machine = ActiveMachine()) Trial.Reset(*Machine);
    FitCanvas();
    PreviewBrush.SetResourceObject(Scene->Texture());
    PreviewBrush.ImageSize = FVector2D(590., 590.);
    PreviewBrush.DrawAs = ESlateBrushDrawType::Image;

    ChildSlot[
        SNew(SBorder).BorderImage(Skin::Brush(EArt::Backdrop)).Padding(8)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(1280).HeightOverride(760)
        [SNew(SOverlay)
         + SOverlay::Slot()
         [SNew(SBorder).BorderImage(Skin::Brush(EArt::Panel)).Padding(18)
          .IsEnabled_Lambda([this]{ return !PendingAction; })
          [SNew(SVerticalBox)
           + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Surface(BuildToolbar(), 8.f)]
           + SVerticalBox::Slot().FillHeight(1)
           [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)
            [SNew(SBox).WidthOverride(244).Visibility_Lambda([this]{ return PublishedRun ? EVisibility::Collapsed : EVisibility::Visible; })
             [BuildPalette()]]
            + SHorizontalBox::Slot().FillWidth(1)[BuildBoard()]
            + SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)
            [SNew(SBox).WidthOverride(274).Visibility_Lambda([this]{ return PublishedRun ? EVisibility::Collapsed : EVisibility::Visible; })
             [Surface(SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Inspector, SVerticalBox)])]]]
           + SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
           [Label(TAttribute<FText>::CreateLambda([this]{ return EditorStatus(); }), 13, Muted)]]]
         + SOverlay::Slot()[BuildConfirmation()]]]]];

    RefreshLibrary();
    RefreshPalette();
    RefreshInspector();
}

TSharedRef<SWidget> SBogCourseEditor::BuildToolbar()
{
    const auto Editing = TAttribute<EVisibility>::CreateLambda([this]{ return PublishedRun ? EVisibility::Collapsed : EVisibility::Visible; });
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 15, 0)
        [Label(TAttribute<FText>::CreateLambda([this]{ return FText::FromString(PublishedRun ? TEXT("已发布关卡") : TEXT("赛道工坊")); }), 28)]
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 8, 0)
        [SNew(SEditableTextBox).Style(Skin::Field()).Font(BogWorkshopFont(15)).HintText(FText::FromString(TEXT("画布名称")))
         .ToolTipText(FText::FromString(TEXT("画布名称，最多 32 个字符")))
         .Text_Lambda([this]{ return FText::FromString(PublishedRun ? PublishedRun->Name : Draft.Name); })
         .IsReadOnly_Lambda([this]{ return bTesting; })
         .OnVerifyTextChanged_Lambda([](const FText& Text, FText& Error)
         {
             if (Text.ToString().Len() <= BogCourse::MaxNameLength) return true;
             Error = FText::FromString(TEXT("画布名称最多 32 个字符。"));
             return false;
         })
         .OnTextChanged_Lambda([this](const FText& Text)
         {
             if (bTesting || Draft.Name == Text.ToString()) return;
             Draft.Name = Text.ToString();
             bDirty = true;
             Status = FText::GetEmpty();
         })]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
        [Button(TEXT("保存画布"), [this]{ Save(false); }, Paper, TAttribute<bool>::CreateLambda([this]{ return !bTesting; }), Editing)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
        [Button(TEXT("另存为"), [this]{ Save(true); }, Paper, TAttribute<bool>::CreateLambda([this]{ return !bTesting && Draft.Id.IsValid(); }), Editing)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
        [Button(TEXT("发布机器"), [this]{ PublishMachine(); }, Gold,
            TAttribute<bool>::CreateLambda([this]{ return !bTesting && ActiveMachine(); }), Editing)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
        [SNew(SButton).ButtonStyle(Skin::Button()).ContentPadding(FMargin(11, 8)).Cursor(EMouseCursor::Hand)
         .IsEnabled_Lambda([this]{ return !bTesting || (PublishedRun && Trial.State != BogCourse::FTrial::EState::Running); })
         .ToolTipText(FText::FromString(TEXT("点击切换单球或三球。三球模式可测试对手相关的道具。")))
         .OnClicked_Lambda([this]{ BallCount = BallCount == 1 ? 3 : 1; return FReply::Handled(); })
         [Label(TAttribute<FText>::CreateLambda([this]{ return FText::FromString(BallCount == 1 ? TEXT("单球") : TEXT("三球")); }), 13, Paper)]]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
        [SNew(SButton).ButtonStyle(Skin::Button(true)).ContentPadding(FMargin(13, 8)).Cursor(EMouseCursor::Hand)
         .IsEnabled_Lambda([this]{ return PublishedRun.IsSet() || ActiveMachine(); })
         .OnClicked_Lambda([this]{ StartTrial(); return FReply::Handled(); })
         [Label(TAttribute<FText>::CreateLambda([this]
         {
             if (PublishedRun) return FText::FromString(Trial.State == BogCourse::FTrial::EState::Ready ? TEXT("开始游玩") : TEXT("重玩"));
             return FText::FromString(bTesting ? TEXT("重新试跑") : TEXT("试跑当前机器"));
         }), 13, Mint)]]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
        [Button(TEXT("返回编辑"), [this]{ StopTrial(); }, Gold, true,
            TAttribute<EVisibility>::CreateLambda([this]{ return bTesting && !PublishedRun ? EVisibility::Visible : EVisibility::Collapsed; }))]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [SNew(SButton).ButtonStyle(Skin::Button()).ContentPadding(FMargin(11, 8)).Cursor(EMouseCursor::Hand)
         .OnClicked_Lambda([this]
         {
             if (PublishedRun) ClosePublished();
             else RequestReplace([this]{ Close.ExecuteIfBound(); });
             return FReply::Handled();
         })
         [Label(TAttribute<FText>::CreateLambda([this]{ return FText::FromString(PublishedRun ? TEXT("返回工坊") : TEXT("返回机台")); }), 13, Muted)]];
}

TSharedRef<SWidget> SBogCourseEditor::BuildPalette()
{
    const FMargin LibraryActionPadding(4, 8);
    auto Tabs = SNew(SHorizontalBox);
    const struct { EBogCourseCategory Id; const TCHAR* Label; } Categories[] = {
        {EBogCourseCategory::All, TEXT("全部")}, {EBogCourseCategory::Track, TEXT("轨道")},
        {EBogCourseCategory::Obstacle, TEXT("障碍")}, {EBogCourseCategory::Effect, TEXT("效果")}
    };
    for (const auto& Tab : Categories)
    {
        Tabs->AddSlot().FillWidth(1).Padding(0, 0, 3, 0)
        [SNew(SButton).ButtonStyle(Skin::Button()).ContentPadding(FMargin(2, 7)).HAlign(HAlign_Center).Cursor(EMouseCursor::Hand)
         .ButtonColorAndOpacity_Lambda([this, Id = Tab.Id]{ return Category == Id ? Mint : FLinearColor::White; })
         .OnClicked_Lambda([this, Id = Tab.Id]{ Category = Id; RefreshPalette(); return FReply::Handled(); })
         [SNew(STextBlock).Text(FText::FromString(Tab.Label)).Font(BogWorkshopFont(11))
         .ColorAndOpacity_Lambda([this, Id = Tab.Id]
         {
             return FSlateColor(Category == Id ? Mint : Paper);
         })]];
    }

    return Surface(SNew(SVerticalBox).IsEnabled_Lambda([this]{ return !bTesting; })
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Label(TEXT("机关库"), 18)]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
        [SNew(SBogCourseTool, EBogCoursePart::Count).ButtonStyle(Skin::Button()).ContentPadding(FMargin(9, 8)).HAlign(HAlign_Fill)
         .Cursor(EMouseCursor::Hand).ToolTipText(FText::FromString(TEXT("拖到画布，或单击后放置一台完整弹珠机。")))
         .OnClicked_Lambda([this]
         {
             if (Armed == EBogCoursePart::Count) Armed.Reset();
             else Arm(EBogCoursePart::Count);
             return FReply::Handled();
         })
         [Label(TEXT("＋ 弹珠机"), 14, Gold)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
        [SAssignNew(Search, SEditableTextBox).Style(Skin::Field()).Font(BogWorkshopFont(12))
         .HintText(FText::FromString(TEXT("搜索机关  Ctrl+F")))
         .OnTextChanged_Lambda([this](const FText& Text){ Query = Text.ToString().TrimStartAndEnd(); RefreshPalette(); })
         .OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Commit)
         {
             if (Commit == ETextCommit::OnEnter && !MatchingTools.IsEmpty()) Arm(MatchingTools[0]);
         })]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 7)[Tabs]
        + SVerticalBox::Slot().FillHeight(3)[SAssignNew(ToolList, SScrollBox)]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 9)
        [SNew(SHorizontalBox)
         + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 3, 0)[Button(TEXT("选起点"), [this]{ Select(0); }, Mint,
             TAttribute<bool>::CreateLambda([this]{ return ActiveMachine() != nullptr; }))]
         + SHorizontalBox::Slot().FillWidth(1).Padding(3, 0, 0, 0)[Button(TEXT("选终点"), [this]{ Select(1); }, Gold,
             TAttribute<bool>::CreateLambda([this]{ return ActiveMachine() != nullptr; }))]]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
        [SNew(SHorizontalBox)
         + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 3, 0)
         [Button(TEXT("本地画布"), [this]{ bShowPublished = false; RefreshLibrary(); }, Mint)]
         + SHorizontalBox::Slot().FillWidth(1).Padding(3, 0, 0, 0)
         [Button(TEXT("已发布"), [this]{ bShowPublished = true; RefreshLibrary(); }, Gold)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
        [SNew(SHorizontalBox).Visibility_Lambda([this]{ return bShowPublished ? EVisibility::Collapsed : EVisibility::Visible; })
         + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
         [Button(TEXT("新建"), [this]{ RequestReplace([this]
         {
             FBogCourseWorkspace Workspace;
             Workspace.Name = TEXT("未命名画布");
             Replace(MoveTemp(Workspace), FText::FromString(TEXT("把弹珠机拖到画布开始搭建。")));
         }); }, Paper, true, EVisibility::Visible, LibraryActionPadding)]
         + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0)
         [Button(TEXT("平面示例"), [this]{ RequestReplace([this]
         {
             Replace(FBogCourseWorkspace::WithMachine(FBogCustomCourse::Example()), FText::FromString(TEXT("已打开示例画布。")));
         }); }, Paper, true, EVisibility::Visible, LibraryActionPadding)]
         + SHorizontalBox::Slot().FillWidth(1)
         [Button(TEXT("双层示例"), [this]{ RequestReplace([this]
         {
             Orbit = {};
             Orbit.bEnabled = true;
             Orbit.Yaw = 38.;
             BallCount = 1;
             Replace(FBogCourseWorkspace::WithMachine(FBogCustomCourse::LayeredExample()),
                 FText::FromString(TEXT("前层斜轨 → 跳台向后弹射 → 后层斜轨 → 终点。点「试跑当前机器」看完整路线。")));
         }); }, Mint, true, EVisibility::Visible, LibraryActionPadding)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
        [Button(TEXT("导入关卡文件"), [this]{ ImportPublished(); }, Mint, true,
            TAttribute<EVisibility>::CreateLambda([this]{ return bShowPublished ? EVisibility::Visible : EVisibility::Collapsed; }))]
        + SVerticalBox::Slot().FillHeight(1)[SAssignNew(SavedList, SScrollBox)]);
}

void SBogCourseEditor::RefreshPalette()
{
    if (!ToolList) return;
    ToolList->ClearChildren();
    ToolList->ScrollToStart();
    MatchingTools.Reset();
    for (int32 I = int32(EBogCoursePart::Belt); I < int32(EBogCoursePart::Count); ++I)
    {
        const auto Kind = EBogCoursePart(I);
        const auto& Info = BogCourse::Info(Kind);
        if (Category != EBogCourseCategory::All && Category != Info.Category) continue;
        if (!Query.IsEmpty() && !FString(Info.Name).Contains(Query) && !FString(Info.SearchTerms).Contains(Query)) continue;
        MatchingTools.Add(Kind);
        ToolList->AddSlot().Padding(0, 0, 4, 3)
        [SNew(SBogCourseTool, Kind).ButtonStyle(Skin::Button()).ContentPadding(FMargin(8, 6)).HAlign(HAlign_Fill)
         .Cursor(EMouseCursor::Hand).ToolTipText(FText::FromString(Info.Description))
         .OnClicked_Lambda([this, Kind]
         {
             if (Armed == Kind) Armed.Reset();
             else Arm(Kind);
             return FReply::Handled();
         })
         [SNew(SHorizontalBox)
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(0, 0, 8, 0)
          [SNew(SBox).WidthOverride(3)[SNew(SImage).Image(WhiteBrush()).ColorAndOpacity(Info.Color)]]
          + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Label(Info.Name, 13)]
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
          [Label(TAttribute<FText>::CreateLambda([this, Kind]{ return Armed == Kind ? FText::FromString(TEXT("待放置")) : FText::GetEmpty(); }), 10, Mint)]]];
    }
    if (MatchingTools.IsEmpty()) ToolList->AddSlot()[Label(TEXT("没有匹配的机关"), 12, Muted)];
}

TSharedRef<SWidget> SBogCourseEditor::BuildBoard()
{
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 7)
        [SNew(SHorizontalBox)
         + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
         [Button(TEXT("2D 正视"), [this]{ SetSpatialView(false); }, Paper,
             TAttribute<bool>::CreateLambda([this]{ return Orbit.bEnabled; }))]
         + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
         [Button(TEXT("3D"), [this]{ SetSpatialView(true); }, Mint,
             TAttribute<bool>::CreateLambda([this]{ return !Orbit.bEnabled; }))]
         + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
         [Label(TAttribute<FText>::CreateLambda([this]{ return BoardStatus(); }), 13, Mint)]
         + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
         [Button(TEXT("移动 W"), [this]
         {
             bRotateGizmo = false;
             Board->Invalidate(EInvalidateWidgetReason::Paint);
             FSlateApplication::Get().SetKeyboardFocus(Board, EFocusCause::SetDirectly);
         }, Mint, TAttribute<bool>::CreateLambda([this]{ return bRotateGizmo; }),
             TAttribute<EVisibility>::CreateLambda([this]{ return Orbit.bEnabled && !bTesting ? EVisibility::Visible : EVisibility::Collapsed; }))]
         + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 7, 0)
         [Button(TEXT("旋转 E"), [this]
         {
             bRotateGizmo = true;
             Board->Invalidate(EInvalidateWidgetReason::Paint);
             FSlateApplication::Get().SetKeyboardFocus(Board, EFocusCause::SetDirectly);
         }, Mint, TAttribute<bool>::CreateLambda([this]{ return !bRotateGizmo; }),
             TAttribute<EVisibility>::CreateLambda([this]{ return Orbit.bEnabled && !bTesting ? EVisibility::Visible : EVisibility::Collapsed; }))]
         + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)
         [Label(TAttribute<FText>::CreateLambda([this]
         {
             if (Orbit.bEnabled) return FText::GetEmpty();
             const double Step = View.GridStep();
             return FText::FromString(Step >= 100. ? FString::Printf(TEXT("%.3g m / 格"), Step / 100.) : FString::Printf(TEXT("%.3g cm / 格"), Step));
         }), 11, Muted)]
         + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
         [Button(TEXT("-"), [this]{ Board->Zoom(-1.); })]
         + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
         [Button(TEXT("+"), [this]{ Board->Zoom(1.); })]
         + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
         [Button(TEXT("聚焦"), [this]{ FitCanvas(true); }, Mint, TAttribute<bool>::CreateLambda([this]{ return ActiveMachine() != nullptr; }),
             TAttribute<EVisibility>::CreateLambda([this]{ return bTesting ? EVisibility::Collapsed : EVisibility::Visible; }))]
         + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("适配视图"), [this]{ FitCanvas(); })]]
        + SVerticalBox::Slot().FillHeight(1).Padding(0, 0, 0, 4)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
         .HAlign(HAlign_Center).VAlign(VAlign_Center)
         [SNew(SBox).WidthOverride(590).HeightOverride(590)
          [SAssignNew(Board, SBogCourseCanvas).Editor(this).Brush(&PreviewBrush)]]];
}

TSharedRef<SWidget> SBogCourseEditor::BuildConfirmation()
{
    return SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(FLinearColor(0.f,0.f,0.f,.68f))
        .Visibility_Lambda([this]{ return PendingAction ? EVisibility::Visible : EVisibility::Collapsed; })
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(410)
         [Surface(SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
          [Label(TAttribute<FText>::CreateLambda([this]{ return ConfirmationTitle; }), 18)]
          + SVerticalBox::Slot().AutoHeight()
          [SNew(SHorizontalBox)
           + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 5, 0)[Button(TEXT("继续编辑"), [this]{ PendingAction = nullptr; }, Mint)]
           + SHorizontalBox::Slot().FillWidth(1).Padding(5, 0, 0, 0)
           [Button(TEXT("确认"), [this]
           {
               TFunction<void()> Action = MoveTemp(PendingAction);
               PendingAction = nullptr;
               Action();
           }, Coral)]], 20.f)]];
}

void SBogCourseEditor::RefreshLibrary()
{
    SavedList->ClearChildren();
    const auto Row = [this](const FString& Title, bool bCurrent, TFunction<void()> Open, TFunction<void()> Export = {})
    {
        auto Name = Label(FText::FromString(Title), 13, bCurrent ? Mint : Paper);
        Name->SetOverflowPolicy(ETextOverflowPolicy::Ellipsis);
        auto Controls = SNew(SHorizontalBox);
        Controls->AddSlot().FillWidth(1)
        [SNew(SButton).ButtonStyle(Skin::Button()).ContentPadding(FMargin(9, 7)).HAlign(HAlign_Fill)
            .Cursor(EMouseCursor::Hand).ToolTipText(FText::FromString(Title))
            .OnClicked_Lambda([Open = MoveTemp(Open)]{ Open(); return FReply::Handled(); })
            [Name]];
        if (Export)
            Controls->AddSlot().AutoWidth().Padding(4, 0, 0, 0)[Button(TEXT("导出"), MoveTemp(Export), Gold)];
        SavedList->AddSlot().Padding(0, 0, 4, 4)[Controls];
    };

    if (bShowPublished)
    {
        if (Library->Published.IsEmpty())
            SavedList->AddSlot().Padding(0, 5)[Label(TEXT("发布或导入后可在这里游玩。"), 12, Muted)];
        for (const auto& Machine : Library->Published)
        {
            Row(Machine.Name, false, [this, Id = Machine.Id]
            {
                if (const auto* Entry = Library->Published.FindByPredicate([&](const auto& Level){ return Level.Id == Id; }))
                    PlayPublished(*Entry);
            }, [this, Id = Machine.Id]{ ExportPublished(Id); });
        }
        return;
    }
    if (Library->Workspaces.IsEmpty())
        SavedList->AddSlot().Padding(0, 5)[Label(TEXT("保存画布后可在这里载入。"), 12, Muted)];
    for (const auto& Workspace : Library->Workspaces)
    {
        Row(Workspace.Name, Workspace.Id == Draft.Id, [this, Id = Workspace.Id]
        {
            RequestReplace([this, Id]
            {
                if (const auto* Entry = Library->Workspaces.FindByPredicate([&](const auto& Saved){ return Saved.Id == Id; }))
                    Replace(*Entry, FText::FromString(TEXT("已载入画布。")));
            });
        });
    }
}

void SBogCourseEditor::NumberRow(const TCHAR* Title, double Min, double Max, double Step,
    TFunction<double()> Read, TFunction<void(double)> Write, bool bWrapTyped)
{
    const int32 Target = Selected;
    const FGuid MachineId = ActiveMachine()->Id;
    const auto IsCurrent = [this, Target, MachineId]
    {
        const auto* Machine = ActiveMachine();
        return Machine && Machine->Id == MachineId && Selected == Target &&
            (Target == INDEX_NONE || Machine->Parts.IsValidIndex(Target));
    };
    const auto Apply = [this, IsCurrent, Write = MoveTemp(Write)](double Value)
    {
        if (!bTesting && IsCurrent() && FMath::IsFinite(Value)) Write(Value);
    };
    Inspector->AddSlot().AutoHeight().Padding(0, 0, 0, 9)
    [SNew(SHorizontalBox)
     + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Label(Title, 12, Muted)]
     + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
     [SNew(SBox).WidthOverride(93)
      [SNew(SBogVerticalSpinBox).Style(NumberStyle()).Font(BogWorkshopFont(13)).ContentPadding(FMargin(7, 4))
       .ToolTipText(FText::FromString(TEXT("左键上下拖动调整，单击输入。Ctrl 微调，Shift 加速。")))
       .IsEnabled_Lambda([this]{ return !bTesting; })
       .MinValue(bWrapTyped ? TOptional<double>() : TOptional<double>(Min))
       .MaxValue(bWrapTyped ? TOptional<double>() : TOptional<double>(Max))
       .MinSliderValue(Min).MaxSliderValue(Max).Delta(Step)
       .MinFractionalDigits(Step < 1. ? 1 : 0).MaxFractionalDigits(Step < 1. ? 1 : 0)
       .CtrlMultiplier(.2f).ShiftMultiplier(2.f).EnableWheel(false)
       .ClearKeyboardFocusOnCommit(true)
       .Value_Lambda([IsCurrent, Read]{ return IsCurrent() ? Read() : 0.; })
       .OnValueChanged_Lambda(Apply)
       .OnValueCommitted_Lambda([Apply](double Value, ETextCommit::Type Commit)
       {
           if (Commit != ETextCommit::OnCleared) Apply(Value);
       })]]];
}

void SBogCourseEditor::RefreshInspector()
{
    Inspector->ClearChildren();
    auto* Machine = ActiveMachine();
    if (!Machine)
    {
        Inspector->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Label(TEXT("机器设置"), 18)];
        Inspector->AddSlot().AutoHeight()[Label(TEXT("拖入弹珠机，或点击一台机器。"), 13, Muted)];
        return;
    }
    if (!Machine->Parts.IsValidIndex(Selected))
    {
        Inspector->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Label(TEXT("机器设置"), 20)];
        const FGuid Id = Machine->Id;
        Inspector->AddSlot().AutoHeight().Padding(0, 0, 0, 15)
        [SNew(SEditableTextBox).Style(Skin::Field()).Font(BogWorkshopFont(14)).HintText(FText::FromString(TEXT("关卡发布名称")))
         .ToolTipText(FText::FromString(TEXT("机器名称将作为发布的关卡名称。")))
         .IsReadOnly_Lambda([this]{ return bTesting; })
         .Text_Lambda([this, Id]
         {
             const auto* Current = ActiveMachine();
             return Current && Current->Id == Id ? FText::FromString(Current->Name) : FText::GetEmpty();
         })
         .OnVerifyTextChanged_Lambda([](const FText& Text, FText& Error)
         {
             if (Text.ToString().Len() <= BogCourse::MaxNameLength) return true;
             Error = FText::FromString(TEXT("机器名称最多 32 个字符。"));
             return false;
         })
         .OnTextChanged_Lambda([this, Id](const FText& Text)
         {
             auto* Current = ActiveMachine();
             if (!bTesting && Current && Current->Id == Id && Current->Name != Text.ToString())
             {
                 Current->Name = Text.ToString();
                 bDirty = bRedraw = true;
             }
         })];
        NumberRow(TEXT("机器宽度（cm）"), BogCourse::MinMachineSize, BogCourse::MaxMachineSize, .1,
            [this]{ return ActiveMachine()->Dimensions.X; }, [this](double Value)
            {
                const auto Source = *ActiveMachine();
                ResizeMachine(Source, {Value, Source.Dimensions.Y}, Source.CanvasPosition);
            });
        NumberRow(TEXT("机器长度（cm）"), BogCourse::MinMachineSize, BogCourse::MaxMachineSize, .1,
            [this]{ return ActiveMachine()->Dimensions.Y; }, [this](double Value)
            {
                const auto Source = *ActiveMachine();
                ResizeMachine(Source, {Source.Dimensions.X, Value}, Source.CanvasPosition);
            });
        Inspector->AddSlot().AutoHeight().Padding(0, 7, 0, 12)
        [Label(Orbit.bEnabled ? TEXT("在 2D 正视中拖动机框。") : TEXT("拖机框移动，拖右下角调整长宽。"), 11, Muted)];
        Inspector->AddSlot().AutoHeight()
        [Button(TEXT("移除机器"), [this]{ RemoveMachine(); }, Coral, TAttribute<bool>::CreateLambda([this]{ return !bTesting; }))];
        return;
    }
    Inspector->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
    [Button(TEXT("返回机器设置"), [this]{ Select(INDEX_NONE); }, Muted)];

    const auto Kind = ActiveMachine()->Parts[Selected].Kind;
    const auto& Info = BogCourse::Info(Kind);
    Inspector->AddSlot().AutoHeight().Padding(0, 0, 0, 5)[Label(Info.Name, 23, Info.Color)];
    Inspector->AddSlot().AutoHeight().Padding(0, 0, 0, 15)
    [SNew(STextBlock).Text(FText::FromString(Info.Description)).Font(BogWorkshopFont(12)).ColorAndOpacity(Muted).AutoWrapText(true)];

    const auto Limits = Machine->PositionLimits();
    NumberRow(TEXT("横向 X（cm）"), -Limits.X, Limits.X, .1, [this]{ return ActiveMachine()->Parts[Selected].Position.X; }, [this](double Value)
    {
        MoveSelected({Value, ActiveMachine()->Parts[Selected].Position.Y});
    });
    if (Orbit.bEnabled)
        NumberRow(TEXT("深度 Y（cm）"), -BogCourse::MaxPartDepth, BogCourse::MaxPartDepth, .1,
            [this]{ return ActiveMachine()->Parts[Selected].Depth; }, [this](double Value){ EditParameter(&FBogCoursePart::Depth, Value); });
    NumberRow(Orbit.bEnabled ? TEXT("高度 Z（cm）") : TEXT("高度 Y（cm）"), -Limits.Y, Limits.Y, .1,
        [this]{ return ActiveMachine()->Parts[Selected].Position.Y; }, [this](double Value)
    {
        MoveSelected({ActiveMachine()->Parts[Selected].Position.X, Value});
    });
    if (Orbit.bEnabled && Selected >= 2)
    {
        NumberRow(TEXT("旋转 X（°）"), -180., 180., .1, [this]{ return ActiveMachine()->Parts[Selected].RotateX; },
            [this](double Value){ EditParameter(&FBogCoursePart::RotateX, Value); }, true);
        NumberRow(TEXT("旋转 Y（°）"), -180., 180., .1, [this]{ return -ActiveMachine()->Parts[Selected].Angle; },
            [this](double Value){ EditParameter(&FBogCoursePart::Angle, -Value); }, true);
        NumberRow(TEXT("旋转 Z（°）"), -180., 180., .1, [this]{ return ActiveMachine()->Parts[Selected].RotateZ; },
            [this](double Value){ EditParameter(&FBogCoursePart::RotateZ, Value); }, true);
    }
    else if (Info.bAngle)
        NumberRow(TEXT("角度（°）"), -180., 180., .1, [this]{ return ActiveMachine()->Parts[Selected].Angle; },
            [this](double Value){ EditParameter(&FBogCoursePart::Angle, Value); }, true);
    if (Info.SizeLabel)
        NumberRow(Info.SizeLabel, Info.SizeMin, Info.SizeMax, .1, [this]{ return ActiveMachine()->Parts[Selected].Size; },
            [this](double Value){ EditParameter(&FBogCoursePart::Size, Value); });
    if (Info.PowerLabel)
    {
        const bool bInteger = Kind == EBogCoursePart::PortalIn || Kind == EBogCoursePart::PortalOut || Kind == EBogCoursePart::ItemCandy;
        NumberRow(Info.PowerLabel, Info.PowerMin, Info.PowerMax, bInteger ? 1. : .1, [this]{ return ActiveMachine()->Parts[Selected].Power; },
            [this](double Value){ EditParameter(&FBogCoursePart::Power, Value); });
    }

    if (Kind == EBogCoursePart::PortalIn)
        Inspector->AddSlot().AutoHeight().Padding(0, 4, 0, 4)
        [Label(TAttribute<FText>::CreateLambda([this]
        {
            return FText::FromString(Selected != INDEX_NONE && Trial.PortalExit(Selected) != INDEX_NONE
                ? TEXT("已连接同号出口") : TEXT("待连接同号出口"));
        }), 12, Mint)];
    if (Kind == EBogCoursePart::ItemCandy)
    {
        const int32 Index = Selected;
        const FGuid Id = Machine->Id;
        Inspector->AddSlot().AutoHeight().Padding(0, 0, 0, 9)
        [SNew(SHorizontalBox)
         + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Label(TEXT("影响属性"), 12, Muted)]
         + SHorizontalBox::Slot().AutoWidth()
         [SNew(SComboBox<TSharedPtr<int32>>).OptionsSource(&CandyOptions).InitiallySelectedItem(CandyOptions[ActiveMachine()->Parts[Index].Option])
          .IsEnabled_Lambda([this]{ return !bTesting; })
          .OnGenerateWidget_Lambda([](TSharedPtr<int32> Option) -> TSharedRef<SWidget>{ return Label(BogCandyName(EBogCandy(*Option)), 12); })
          .OnSelectionChanged_Lambda([this, Index, Id](TSharedPtr<int32> Option, ESelectInfo::Type)
          {
              auto* Current = ActiveMachine();
              if (!Option || !Current || Current->Id != Id || Index != Selected || !Current->Parts.IsValidIndex(Index) ||
                  Current->Parts[Index].Option == *Option) return;
              ActiveMachine()->Parts[Index].Option = *Option;
              Changed();
          })
          [Label(TAttribute<FText>::CreateLambda([this, Index, Id]
          {
              return Index == Selected && ActiveMachine() && ActiveMachine()->Id == Id && ActiveMachine()->Parts.IsValidIndex(Index) ? FText::FromString(BogCandyName(EBogCandy(ActiveMachine()->Parts[Index].Option))) : FText::GetEmpty();
          }), 12)]]];
    }

    if (Selected >= 2)
        Inspector->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Button(TEXT("删除选中机关"), [this]{ DeleteSelected(); }, Coral,
            TAttribute<bool>::CreateLambda([this]{ return !bTesting; }))];
}

void SBogCourseEditor::Replace(FBogCourseWorkspace Workspace, FText Feedback)
{
    Selected = INDEX_NONE;
    Draft = MoveTemp(Workspace);
    SelectedMachine = Draft.Machines.IsEmpty() ? INDEX_NONE : 0;
    Armed.Reset();
    bDirty = false;
    bTesting = false;
    Trial = {};
    if (const auto* Machine = ActiveMachine()) Trial.Reset(*Machine);
    Status = MoveTemp(Feedback);
    FitCanvas();
    RefreshInspector();
    RefreshLibrary();
}

void SBogCourseEditor::RequestReplace(TFunction<void()> Action)
{
    if (bDirty)
    {
        ConfirmationTitle = FText::FromString(TEXT("放弃画布中未保存的修改？"));
        PendingAction = MoveTemp(Action);
    }
    else Action();
}

void SBogCourseEditor::Save(bool bCopy)
{
    if (Library->WriteWorkspace(Draft, bCopy, CourseSlot, Status))
    {
        bDirty = false;
        Status = FText::FromString(TEXT("已保存画布及其中的机器。"));
        bShowPublished = false;
        RefreshLibrary();
        RefreshInspector();
    }
}

void SBogCourseEditor::PublishMachine()
{
    const auto* Machine = ActiveMachine();
    if (!Machine || bTesting) return;
    if (Library->Publish(*Machine, CourseSlot, Status))
    {
        Status = FText::FromString(FString::Printf(TEXT("「%s」已发布到本机，可从左侧「已发布」游玩。"), *Machine->Name));
        bShowPublished = true;
        RefreshLibrary();
    }
}

void SBogCourseEditor::ExportPublished(FGuid LevelId)
{
    const auto* Course = Library->Published.FindByPredicate([&](const auto& Level){ return Level.Id == LevelId; });
    if (!Course || bTesting) return;
    FString Path;
    FText Error;
    const void* Parent = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(SharedThis(this));
    if (!BogCourseFile::ChoosePath(Parent, true, Course->Name, Path, Error))
    {
        if (!Error.IsEmpty()) Status = MoveTemp(Error);
        return;
    }
    Status = BogCourseFile::Write(*Course, Path, Error)
        ? FText::FromString(FString::Printf(TEXT("已导出 %s，可把这个文件发给其他玩家。"), *FPaths::GetCleanFilename(Path)))
        : MoveTemp(Error);
}

void SBogCourseEditor::ImportPublished()
{
    if (bTesting) return;
    FString Path;
    FText Error;
    const void* Parent = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(SharedThis(this));
    if (!BogCourseFile::ChoosePath(Parent, false, FString(), Path, Error))
    {
        if (!Error.IsEmpty()) Status = MoveTemp(Error);
        return;
    }
    FBogCustomCourse Course;
    FGuid LevelId;
    bool bAlreadyImported = false;
    if (!BogCourseFile::Read(Path, Course, Error) ||
        !Library->ImportPublished(MoveTemp(Course), CourseSlot, LevelId, bAlreadyImported, Error))
    {
        Status = MoveTemp(Error);
        return;
    }
    RefreshLibrary();
    if (const auto* Imported = Library->Published.FindByPredicate([&](const auto& Level){ return Level.Id == LevelId; }))
    {
        PlayPublished(*Imported);
        PublishedNotice = FText::FromString(bAlreadyImported
            ? TEXT("此关卡已在本机关卡库。点「开始游玩」即可发球。")
            : TEXT("已导入到本机关卡库。点「开始游玩」即可发球。"));
    }
}

void SBogCourseEditor::PlayPublished(const FBogCustomCourse& Machine)
{
    if (bTesting) return;
    Armed.Reset();
    PublishedNotice = FText::GetEmpty();
    ReturnView = View;
    ReturnOrbit = Orbit;
    PublishedRun = Machine;
    Orbit.bEnabled = Machine.IsSpatial();
    bTesting = true;
    Trial.Reset(Machine);
    FitCanvas();
    FSlateApplication::Get().SetKeyboardFocus(Board, EFocusCause::SetDirectly);
}

void SBogCourseEditor::ClosePublished()
{
    PublishedRun.Reset();
    StopTrial();
}

void SBogCourseEditor::StartTrial()
{
    const auto* Machine = PublishedRun ? &PublishedRun.GetValue() : ActiveMachine();
    if (!Machine) return;
    if (!bTesting)
    {
        ReturnView = View;
        ReturnOrbit = Orbit;
        Orbit.bEnabled |= Machine->IsSpatial();
        FitCanvas(true);
    }
    Armed.Reset();
    bTesting = true;
    Trial.Launch(*Machine, BallCount);
    bRedraw = true;
}

void SBogCourseEditor::StopTrial()
{
    bTesting = false;
    Trial = {};
    if (const auto* Machine = ActiveMachine()) Trial.Reset(*Machine);
    View = ReturnView;
    Orbit = ReturnOrbit;
    bRedraw = true;
    FSlateApplication::Get().SetKeyboardFocus(Board, EFocusCause::SetDirectly);
}

FBogCustomCourse* SBogCourseEditor::ActiveMachine()
{
    return Draft.Machines.IsValidIndex(SelectedMachine) ? &Draft.Machines[SelectedMachine] : nullptr;
}

const FBogCustomCourse* SBogCourseEditor::ActiveMachine() const
{
    return Draft.Machines.IsValidIndex(SelectedMachine) ? &Draft.Machines[SelectedMachine] : nullptr;
}

int32 SBogCourseEditor::FindMachine(FVector2D Position) const
{
    for (int32 I = Draft.Machines.Num() - 1; I >= 0; --I)
        if (Draft.Machines[I].CanvasBounds().ExpandBy(BogCourse::CabinetRim).IsInsideOrOn(Position)) return I;
    return INDEX_NONE;
}

void SBogCourseEditor::FitCanvas(bool bSelectedOnly)
{
    FBox2D Bounds(ForceInit);
    double MinDepth = 0., MaxDepth = 0.;
    const auto Include = [&](const FBogCustomCourse& Course)
    {
        Bounds += Course.CanvasBounds();
        if (!Orbit.bEnabled) return;
        for (const auto& Part : Course.Parts)
        {
            const double Extent = (Part.RotateX != 0. || Part.RotateZ != 0.) ? Part.Size * .6 : 18.;
            MinDepth = FMath::Min(MinDepth, Part.Depth - Extent);
            MaxDepth = FMath::Max(MaxDepth, Part.Depth + Extent);
        }
    };
    if (PublishedRun) Include(PublishedRun.GetValue());
    else if (bSelectedOnly && ActiveMachine()) Include(*ActiveMachine());
    else for (const auto& Machine : Draft.Machines) Include(Machine);
    View.Frame(Bounds.bIsValid ? Bounds.ExpandBy(BogCourse::CabinetRim) : Bounds);
    if (Orbit.bEnabled && Bounds.bIsValid)
    {
        Orbit.Depth = (MinDepth + MaxDepth) * .5;
        double Span = View.HalfSpan;
        for (double Depth : {MinDepth, MaxDepth})
            for (double X : {Bounds.Min.X, Bounds.Max.X})
                for (double Y : {Bounds.Min.Y, Bounds.Max.Y})
                {
                    const auto Unit = Orbit.Project(FVector(-Depth, X, Y), View);
                    Span = FMath::Max(Span, 1.12 * View.HalfSpan * FMath::Max(FMath::Abs(Unit.X), FMath::Abs(Unit.Y)));
                }
        View.HalfSpan = Span;
    }
    bRedraw = true;
}

void SBogCourseEditor::SetSpatialView(bool bEnabled)
{
    Orbit.bEnabled = bEnabled;
    FitCanvas(bTesting && !PublishedRun);
    if (!bTesting) RefreshInspector();
    FSlateApplication::Get().SetKeyboardFocus(Board, EFocusCause::SetDirectly);
}

void SBogCourseEditor::SelectMachine(int32 Index)
{
    if (Index == SelectedMachine) return;
    Selected = INDEX_NONE;
    SelectedMachine = Index;
    Armed.Reset();
    Trial = {};
    if (const auto* Machine = ActiveMachine()) Trial.Reset(*Machine);
    RefreshInspector();
    bRedraw = true;
}

void SBogCourseEditor::AddMachine(FVector2D Position)
{
    if (Draft.Machines.Num() >= BogCourse::MaxMachines)
    {
        Status = FText::FromString(TEXT("画布上的机器数量已达上限。"));
        return;
    }
    auto Machine = FBogCustomCourse::Blank();
    int32 Number = Draft.Machines.Num() + 1;
    do Machine.Name = FString::Printf(TEXT("弹珠机 %d"), Number++);
    while (Draft.Machines.ContainsByPredicate([&](const auto& Existing){ return Existing.Name == Machine.Name; }));
    Machine.CanvasPosition = Position;
    SelectMachine(Draft.Machines.Add(MoveTemp(Machine)));
    Changed(FText::FromString(TEXT("已添加弹珠机。")));
}

void SBogCourseEditor::MoveMachine(FVector2D Position)
{
    auto* Machine = ActiveMachine();
    if (!Machine || Machine->CanvasPosition == Position || !FMath::IsFinite(Position.X) || !FMath::IsFinite(Position.Y)) return;
    Machine->CanvasPosition = Position;
    bDirty = bRedraw = true;
    Status = FText::GetEmpty();
}

void SBogCourseEditor::ResizeMachine(const FBogCustomCourse& Source, FVector2D Size, FVector2D Center)
{
    auto* Machine = ActiveMachine();
    if (!Machine || Machine->Id != Source.Id || (Machine->Dimensions == Size && Machine->CanvasPosition == Center)) return;
    *Machine = Source;
    Machine->Resize(Size, Center);
    Changed();
}

void SBogCourseEditor::RemoveMachine()
{
    if (!ActiveMachine()) return;
    const FGuid Id = ActiveMachine()->Id;
    ConfirmationTitle = FText::FromString(TEXT("移除这台机器及其内部机关？"));
    PendingAction = [this, Id]
    {
        const int32 Index = Draft.Machines.IndexOfByPredicate([&](const auto& Machine){ return Machine.Id == Id; });
        if (Index == INDEX_NONE) return;
        Draft.Machines.RemoveAt(Index);
        SelectMachine(INDEX_NONE);
        Changed(FText::FromString(TEXT("已从画布移除机器。")));
    };
}

void SBogCourseEditor::Select(int32 Index)
{
    Armed.Reset();
    if (Selected == Index) return;
    Selected = Index;
    RefreshInspector();
    bRedraw = true;
}

void SBogCourseEditor::DeleteSelected()
{
    auto* Machine = ActiveMachine();
    if (!Machine || Selected < 2 || !Machine->Parts.IsValidIndex(Selected)) return;
    Machine->Parts.RemoveAt(Selected);
    Select(INDEX_NONE);
    Changed(FText::FromString(TEXT("已删除机关。")));
}

void SBogCourseEditor::AddPart(EBogCoursePart Kind, FVector2D Position, bool bRepeat, double Depth)
{
    if (Kind == EBogCoursePart::Count)
    {
        AddMachine(Position);
        if (bRepeat) Armed = Kind;
        return;
    }

    const int32 Index = FindMachine(Position);
    if (!Draft.Machines.IsValidIndex(Index) || !Draft.Machines[Index].CanvasBounds().IsInsideOrOn(Position))
    {
        Armed = Kind;
        Status = FText::FromString(TEXT("请把机关放进一台弹珠机里。"));
        return;
    }
    SelectMachine(Index);
    auto& Machine = Draft.Machines[Index];
    if (Machine.Parts.Num() >= BogCourse::MaxParts)
    {
        Status = FText::FromString(TEXT("每台机器最多摆放 64 个机关。"));
        return;
    }
    auto Part = BogCourse::MakePart(Kind, Machine.ClampLocal(Position - Machine.CanvasPosition));
    Part.Depth = Depth;
    Select(Machine.Parts.Add(Part));
    Changed();
    if (bRepeat) Armed = Kind;
}

void SBogCourseEditor::DuplicateSelected()
{
    auto* Machine = ActiveMachine();
    if (!Machine || Selected < 2 || !Machine->Parts.IsValidIndex(Selected)) return;
    if (Machine->Parts.Num() >= BogCourse::MaxParts)
    {
        Status = FText::FromString(TEXT("每台机器最多摆放 64 个机关。"));
        return;
    }
    auto Copy = Machine->Parts[Selected];
    Copy.Position = Machine->ClampLocal(Copy.Position + FVector2D(18., -18.));
    Select(Machine->Parts.Add(Copy));
    Changed(FText::FromString(TEXT("已复制机关及参数。")));
}

void SBogCourseEditor::Arm(EBogCoursePart Kind)
{
    Armed = Kind;
    FSlateApplication::Get().SetKeyboardFocus(Board, EFocusCause::SetDirectly);
}

void SBogCourseEditor::MoveSelected(FVector2D Position)
{
    auto* Machine = ActiveMachine();
    if (!Machine || !Machine->Parts.IsValidIndex(Selected)) return;
    const FVector2D Bounded = Machine->ClampLocal(Position);
    if (Machine->Parts[Selected].Position == Bounded) return;
    Machine->Parts[Selected].Position = Bounded;
    Changed();
}

void SBogCourseEditor::EditParameter(double FBogCoursePart::* Field, double Value)
{
    auto* Machine = ActiveMachine();
    if (!Machine || !Machine->Parts.IsValidIndex(Selected)) return;
    auto& Part = Machine->Parts[Selected];
    const auto& Info = BogCourse::Info(Part.Kind);
    double Bounded = FRotator::NormalizeAxis(FMath::Fmod(Value, 360.));
    if (Field == &FBogCoursePart::Depth) Bounded = FMath::Clamp(Value, -BogCourse::MaxPartDepth, BogCourse::MaxPartDepth);
    if (Field == &FBogCoursePart::Size) Bounded = FMath::Clamp(Value, Info.SizeMin, Info.SizeMax);
    if (Field == &FBogCoursePart::Power) Bounded = FMath::Clamp(Value, Info.PowerMin, Info.PowerMax);
    if (Field == &FBogCoursePart::Power && (Part.Kind == EBogCoursePart::PortalIn || Part.Kind == EBogCoursePart::PortalOut))
        Bounded = FMath::RoundToDouble(Bounded);
    if (Field == &FBogCoursePart::Power && Part.Kind == EBogCoursePart::ItemCandy) Bounded = Bounded < 0. ? -1. : 1.;
    if (Part.*Field == Bounded) return;
    Part.*Field = Bounded;
    const bool bRotation = Field == &FBogCoursePart::Angle || Field == &FBogCoursePart::RotateX || Field == &FBogCoursePart::RotateZ;
    Changed(Value == Bounded || bRotation ? FText::GetEmpty() :
        FText::FromString(FString::Printf(TEXT("参数已调整到允许值 %.1f。"), Bounded)));
}

void SBogCourseEditor::Changed(FText Feedback)
{
    bDirty = true;
    Status = MoveTemp(Feedback);
    if (const auto* Machine = ActiveMachine()) Trial.Reset(*Machine);
    bRedraw = true;
}

void SBogCourseEditor::Advance(double DeltaSeconds)
{
    Board->UpdateLocators();
    const auto* Machine = PublishedRun ? &PublishedRun.GetValue() : ActiveMachine();
    if (Machine && Trial.State == BogCourse::FTrial::EState::Running)
    {
        Trial.Advance(*Machine, DeltaSeconds);
        bRedraw = true;
    }
    if (bRedraw && Scene.IsValid())
    {
        if (PublishedRun) Scene->Draw(TConstArrayView<FBogCustomCourse>(Machine, 1), View, Orbit, 0, INDEX_NONE, &Trial);
        else Scene->Draw(Draft.Machines, View, Orbit, SelectedMachine, bTesting ? INDEX_NONE : Selected, Machine ? &Trial : nullptr);
        Board->Invalidate(EInvalidateWidgetReason::Paint);
        bRedraw = false;
    }
}

FText SBogCourseEditor::BoardStatus() const
{
    using State = BogCourse::FTrial::EState;
    switch (Trial.State)
    {
    case State::Running:
        return FText::FromString(FString::Printf(TEXT("试跑中   %.2f 秒   过线 %d/%d"), Trial.Elapsed, Trial.FinishedCount(), Trial.Balls.Num()));
    case State::Finished:
    {
        double First = TNumericLimits<double>::Max();
        for (const auto& Ball : Trial.Balls) if (Ball.FinishTime >= 0.) First = FMath::Min(First, Ball.FinishTime);
        return FText::FromString(FString::Printf(TEXT("通过终点 %d/%d   首球 %.2f 秒"), Trial.FinishedCount(), Trial.Balls.Num(), First));
    }
    case State::Missed: return FText::FromString(TEXT("弹珠掉出机器，未通过终点。"));
    case State::TimedOut: return FText::FromString(TEXT("本局超时，未通过终点。"));
    default: break;
    }
    if (PublishedRun) return FText::FromString(TEXT("已发布场景  ·  准备发球"));
    if (Armed == EBogCoursePart::Count) return FText::FromString(TEXT("点击画布放置弹珠机"));
    if (Armed.IsSet()) return FText::FromString(FString::Printf(TEXT("点击机器放置%s"), BogCourse::Info(Armed.GetValue()).Name));
    if (const auto* Machine = ActiveMachine())
        return FText::FromString(FString::Printf(TEXT("%d 台 · %d 个机关"), Draft.Machines.Num(), Machine->Parts.Num() - 2));
    return FText::FromString(FString::Printf(TEXT("关卡画布   ·   %d 台机器"), Draft.Machines.Num()));
}

FText SBogCourseEditor::EditorStatus() const
{
    if (PublishedRun)
    {
        if (Trial.State == BogCourse::FTrial::EState::Ready && !PublishedNotice.IsEmpty()) return PublishedNotice;
        return FText::FromString(Orbit.bEnabled ? TEXT("右键转视角  /  空格加速首球  /  Esc 返回工坊") : TEXT("空格 加速首球  /  Esc 返回工坊"));
    }
    if (bTesting) return FText::FromString(Orbit.bEnabled ? TEXT("右键转视角  /  空格加速首球  /  Esc 返回编辑") : TEXT("空格 加速首球  /  Esc 返回编辑"));
    if (!Status.IsEmpty()) return Status;
    if (Orbit.bEnabled)
        return FText::FromString(bDirty
            ? TEXT("画布未保存  ·  右键转视角  /  中键平移  /  滚轮缩放  /  Ctrl 吸附")
            : TEXT("右键转视角  /  中键平移  /  滚轮缩放  /  F 聚焦  /  Ctrl 吸附"));
    if (bDirty) return FText::FromString(TEXT("画布未保存  ·  滚轮缩放  /  中键平移  /  Ctrl+D 复制机关"));
    return FText::FromString(TEXT("滚轮缩放  /  中键平移  /  F 聚焦机器  /  Home 适配全部"));
}

FReply SBogCourseEditor::OnPreviewKeyDown(const FGeometry&, const FKeyEvent& Event)
{
    if (!PendingAction && bTesting && Event.GetKey() == EKeys::SpaceBar)
    {
        if (PublishedRun && Trial.State == BogCourse::FTrial::EState::Ready) StartTrial();
        else Trial.Boost();
        return FReply::Handled();
    }
    if (!PendingAction && !bTesting && Event.IsControlDown())
    {
        if (Event.GetKey() == EKeys::F)
        {
            Category = EBogCourseCategory::All;
            RefreshPalette();
            FSlateApplication::Get().SetKeyboardFocus(Search, EFocusCause::SetDirectly);
            return FReply::Handled();
        }
        if (Event.GetKey() == EKeys::D)
        {
            DuplicateSelected();
            return FReply::Handled();
        }
    }
    return FReply::Unhandled();
}

FReply SBogCourseEditor::OnKeyDown(const FGeometry&, const FKeyEvent& Event)
{
    if (Event.GetKey() == EKeys::Escape)
    {
        if (PendingAction) PendingAction = nullptr;
        else if (Armed.IsSet()) Armed.Reset();
        else if (PublishedRun) ClosePublished();
        else if (bTesting) StopTrial();
        else RequestReplace([this]{ Close.ExecuteIfBound(); });
        return FReply::Handled();
    }
    return FReply::Unhandled();
}
