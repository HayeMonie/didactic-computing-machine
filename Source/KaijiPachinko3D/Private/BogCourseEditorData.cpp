#include "BogCourseEditorData.h"

#include "Kismet/GameplayStatics.h"

namespace
{
using namespace BogCourse;

FString SlotName(const FString& Base, int32 Side)
{
    return Base + (Side == 0 ? TEXT("_A") : TEXT("_B"));
}

template <typename T>
bool EntriesAreValid(const TArray<T>& Entries, int32 Limit)
{
    if (Entries.Num() > Limit) return false;
    TSet<FGuid> Ids;
    for (const auto& Entry : Entries)
    {
        if (!Entry.Id.IsValid() || Ids.Contains(Entry.Id) || !Entry.IsValid()) return false;
        Ids.Add(Entry.Id);
    }
    return true;
}

bool LibraryIsValid(const UBogCourseLibrary& Store, int32 Side)
{
    if (Store.Revision <= 0 || Store.Revision % 2 != Side) return false;
    if (Store.Version == 1) return EntriesAreValid(Store.Courses, UBogCourseLibrary::MaxCourses);
    return Store.Version == 2 && EntriesAreValid(Store.Workspaces, UBogCourseLibrary::MaxCourses) &&
        EntriesAreValid(Store.Published, UBogCourseLibrary::MaxPublished);
}

bool ValidName(const FString& Name)
{
    return !Name.TrimStartAndEnd().IsEmpty() && Name.Len() <= MaxNameLength;
}
}

FQuat FBogCoursePart::SceneTilt() const
{
    return FQuat(FVector::UpVector, FMath::DegreesToRadians(RotateZ)) *
        FQuat(FVector::RightVector, FMath::DegreesToRadians(RotateX));
}

FQuat FBogCoursePart::TrialTilt() const
{
    return FQuat(FVector::RightVector, FMath::DegreesToRadians(-RotateZ)) *
        FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-RotateX));
}

bool FBogCustomCourse::IsSpatial() const
{
    return Parts.ContainsByPredicate([](const FBogCoursePart& Part){ return Part.IsSpatial(); });
}

bool FBogCustomCourse::IsValid() const
{
    if (!ValidName(Name) || !FMath::IsFinite(CanvasPosition.X) || !FMath::IsFinite(CanvasPosition.Y) ||
        ClampMachineSize(Dimensions) != Dimensions || Parts.Num() < 2 || Parts.Num() > MaxParts ||
        Parts[0].Kind != EBogCoursePart::Start || Parts[1].Kind != EBogCoursePart::Finish) return false;
    for (int32 I = 0; I < Parts.Num(); ++I)
    {
        const auto& Part = Parts[I];
        if (Part.Kind >= EBogCoursePart::Count || (I >= 2 && Part.Kind < EBogCoursePart::Belt) ||
            !FMath::IsFinite(Part.Position.X) || !FMath::IsFinite(Part.Position.Y) ||
            ClampLocal(Part.Position) != Part.Position || !FMath::IsFinite(Part.Angle) ||
            !FMath::IsFinite(Part.Depth) || FMath::Abs(Part.Depth) > MaxPartDepth ||
            !FMath::IsFinite(Part.RotateX) || FMath::Abs(Part.RotateX) > 180. ||
            !FMath::IsFinite(Part.RotateZ) || FMath::Abs(Part.RotateZ) > 180. ||
            FMath::Abs(Part.Angle) > 180. || (I < 2 && (Part.Angle != 0. || Part.RotateX != 0. || Part.RotateZ != 0.))) return false;
        const auto& Rules = Info(Part.Kind);
        if (!FMath::IsFinite(Part.Size) || !FMath::IsFinite(Part.Power) ||
            Part.Size < Rules.SizeMin || Part.Size > Rules.SizeMax || Part.Power < Rules.PowerMin || Part.Power > Rules.PowerMax) return false;
        if (Part.Kind == EBogCoursePart::PortalIn || Part.Kind == EBogCoursePart::PortalOut)
        {
            if (FMath::RoundToDouble(Part.Power) != Part.Power) return false;
        }
        if (Part.Kind == EBogCoursePart::ItemCandy)
        {
            if (Part.Option < 0 || Part.Option >= int32(EBogCandy::Count) || (Part.Power != -1. && Part.Power != 1.)) return false;
        }
        else if (Part.Option != 0) return false;
    }
    return true;
}

FVector2D BogCourse::FOrbitView::Project(FVector Point, const FCanvasView& View) const
{
    const FVector Local = Rotation().UnrotateVector(Point - Center(View));
    return FVector2D(Local.Y, Local.Z) / View.HalfSpan;
}

FVector BogCourse::FOrbitView::RayOrigin(FVector2D Unit, const FCanvasView& View) const
{
    return Center(View) + Rotation().RotateVector(FVector(0., Unit.X, Unit.Y) * View.HalfSpan);
}

FVector2D FBogCustomCourse::PositionLimits() const
{
    return Dimensions * .5 - FVector2D(MachinePadding, MachinePadding);
}

FVector2D FBogCustomCourse::ClampLocal(FVector2D Position) const
{
    const auto Limits = PositionLimits();
    return {FMath::Clamp(Position.X, -Limits.X, Limits.X), FMath::Clamp(Position.Y, -Limits.Y, Limits.Y)};
}

FBox2D FBogCustomCourse::CanvasBounds() const
{
    const auto Half = Dimensions * .5;
    return {CanvasPosition - Half, CanvasPosition + Half};
}

void FBogCustomCourse::Resize(FVector2D NewDimensions, FVector2D NewCenter)
{
    Dimensions = ClampMachineSize(NewDimensions);
    const auto Offset = CanvasPosition - NewCenter;
    CanvasPosition = NewCenter;
    for (auto& Part : Parts) Part.Position = ClampLocal(Part.Position + Offset);
}

FBogCustomCourse FBogCustomCourse::Blank()
{
    FBogCustomCourse Course;
    Course.Id = FGuid::NewGuid();
    Course.Name = TEXT("未命名赛道");
    Course.Parts = {MakePart(EBogCoursePart::Start, {0., 335.}), MakePart(EBogCoursePart::Finish, {0., -330.})};
    return Course;
}

FBogCustomCourse FBogCustomCourse::Example()
{
    FBogCustomCourse Course = Blank();
    Course.Name = TEXT("重力回廊");
    Course.Parts[0].Position.X = -190.;
    Course.Parts[1].Position.X = -95.;
    Course.Parts[1].Size = 600.;
    auto& Belt = Course.Parts.Add_GetRef(MakePart(EBogCoursePart::Belt, {-145., 205.}));
    Belt.Angle = -15.;
    Belt.Power = 180.;
    auto& Jump = Course.Parts.Add_GetRef(MakePart(EBogCoursePart::Jump, {27., 55.}));
    Jump.Angle = 35.;
    Jump.Size = 180.;
    Jump.Power = 255.;
    auto& Disk = Course.Parts.Add_GetRef(MakePart(EBogCoursePart::Disk, {10., -103.}));
    Disk.Power = -160.;
    auto& Rail = Course.Parts.Add_GetRef(MakePart(EBogCoursePart::Rail, {-105., -200.}));
    Rail.Angle = -22.;
    Rail.Size = 186.;
    return Course;
}

FBogCustomCourse FBogCustomCourse::LayeredExample()
{
    using Kind = EBogCoursePart;
    constexpr double Front = 120.;
    constexpr double Rear = -170.;

    auto Course = Blank();
    Course.Name = TEXT("双层跳台");
    Course.Parts[0].Position = {-225., 310.};
    Course.Parts[0].Depth = Front;
    Course.Parts[1].Position = {55., -315.};
    Course.Parts[1].Depth = Rear;
    Course.Parts[1].Size = 220.;

    auto& Approach = Course.Parts.Add_GetRef(MakePart(Kind::Rail, {-155., 170.}));
    Approach.Depth = Front;
    Approach.Angle = -20.;
    Approach.Size = 236.;

    auto& Launch = Course.Parts.Add_GetRef(MakePart(Kind::Jump, {45., 75.}));
    Launch.Depth = Front;
    Launch.Angle = 8.;
    Launch.RotateX = 30.;
    Launch.Size = 145.;
    Launch.Power = 240.;

    auto& Landing = Course.Parts.Add_GetRef(MakePart(Kind::Rail, {250., -98.}));
    Landing.Depth = Rear;
    Landing.Angle = 23.;
    Landing.RotateX = -17.;
    Landing.Size = 175.;
    return Course;
}

bool FBogCourseWorkspace::IsValid() const
{
    return ValidName(Name) && EntriesAreValid(Machines, MaxMachines);
}

void FCanvasView::Zoom(double Steps, FVector2D Anchor)
{
    const auto Fixed = ToWorld(Anchor);
    HalfSpan = FMath::Clamp(HalfSpan * FMath::Pow(1.2, -Steps), 6., 1.e12);
    Center = Fixed - Anchor * HalfSpan;
}

void FCanvasView::Frame(const FBox2D& Bounds)
{
    if (!Bounds.bIsValid)
    {
        *this = FCanvasView{};
        return;
    }
    Center = Bounds.GetCenter();
    const auto Size = Bounds.GetSize();
    HalfSpan = FMath::Clamp(FMath::Max(Size.X, Size.Y) * .61, 6., 1.e12);
}

double FCanvasView::GridStep() const
{
    return 40. * FMath::Pow(2., FMath::FloorToDouble(FMath::Log2(HalfSpan / 400.)));
}

FBogCourseWorkspace FBogCourseWorkspace::WithMachine(FBogCustomCourse Machine)
{
    FBogCourseWorkspace Workspace;
    Workspace.Name = Machine.Name;
    Workspace.Machines.Add(MoveTemp(Machine));
    return Workspace;
}

UBogCourseLibrary* UBogCourseLibrary::Load(const FString& SlotBase)
{
    UBogCourseLibrary* Latest = nullptr;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FString Slot = SlotName(SlotBase, Side);
        if (!UGameplayStatics::DoesSaveGameExist(Slot, 0)) continue;
        auto* Candidate = Cast<UBogCourseLibrary>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
        if (Candidate && LibraryIsValid(*Candidate, Side) && (!Latest || Candidate->Revision > Latest->Revision)) Latest = Candidate;
    }
    if (!Latest) Latest = NewObject<UBogCourseLibrary>();
    if (Latest->Version == 1)
    {
        for (auto& Course : Latest->Courses)
        {
            const FGuid OldId = Course.Id;
            auto Workspace = FBogCourseWorkspace::WithMachine(MoveTemp(Course));
            Workspace.Id = OldId;
            Latest->Workspaces.Add(MoveTemp(Workspace));
        }
        Latest->Courses.Reset();
        Latest->Version = 2;
    }
    return Latest;
}

bool UBogCourseLibrary::WriteWorkspace(FBogCourseWorkspace& Draft, bool bCopy, const FString& SlotBase, FText& Error)
{
    FBogCourseWorkspace Entry = Draft;
    Entry.Name.TrimStartAndEndInline();
    if (!Entry.IsValid())
    {
        Error = FText::FromString(TEXT("请检查画布名称、机器名称和机关参数。"));
        return false;
    }

    TArray<FBogCourseWorkspace> Updated = Workspaces;
    const int32 Index = bCopy ? INDEX_NONE : Updated.IndexOfByPredicate([&](const FBogCourseWorkspace& Existing) { return Existing.Id == Entry.Id; });
    if (Updated.ContainsByPredicate([&](const FBogCourseWorkspace& Existing)
    {
        return (bCopy || Existing.Id != Entry.Id) && Existing.Name.Equals(Entry.Name, ESearchCase::IgnoreCase);
    }))
    {
        Error = FText::FromString(TEXT("已有同名画布。请换一个名称。"));
        return false;
    }
    if (Index == INDEX_NONE)
    {
        if (Updated.Num() >= MaxCourses)
        {
            Error = FText::FromString(TEXT("本地画布已达上限。可载入已有画布并更新。"));
            return false;
        }
        Entry.Id = FGuid::NewGuid();
        if (bCopy) for (auto& Machine : Entry.Machines) Machine.Id = FGuid::NewGuid();
    }
    else Updated.RemoveAt(Index);

    Updated.Insert(Entry, 0);
    if (!WriteSnapshot(MoveTemp(Updated), Published, SlotBase, Error)) return false;
    Draft = MoveTemp(Entry);
    return true;
}

bool UBogCourseLibrary::Publish(const FBogCustomCourse& Machine, const FString& SlotBase, FText& Error)
{
    auto Entry = Machine;
    Entry.Name.TrimStartAndEndInline();
    Entry.CanvasPosition = FVector2D::ZeroVector;
    if (!Entry.Id.IsValid() || !Entry.IsValid())
    {
        Error = FText::FromString(TEXT("请先填写机器名并检查机关参数。"));
        return false;
    }
    auto Updated = Published;
    Updated.RemoveAll([&](const auto& Level){ return Level.Id == Entry.Id; });
    if (Updated.Num() >= MaxPublished)
    {
        Error = FText::FromString(TEXT("已发布关卡数量达到本地上限。"));
        return false;
    }
    Updated.Insert(MoveTemp(Entry), 0);
    return WriteSnapshot(Workspaces, MoveTemp(Updated), SlotBase, Error);
}

bool UBogCourseLibrary::ImportPublished(FBogCustomCourse Course, const FString& SlotBase, FGuid& LevelId, bool& bAlreadyImported, FText& Error)
{
    bAlreadyImported = false;
    Course.Name.TrimStartAndEndInline();
    Course.CanvasPosition = FVector2D::ZeroVector;
    if (!Course.IsValid())
    {
        Error = FText::FromString(TEXT("关卡里的机器尺寸或机关参数无效。"));
        return false;
    }
    if (const auto* Existing = Published.FindByPredicate([&](const auto& Level)
    {
        return Level.Name == Course.Name && Level.Dimensions == Course.Dimensions && Level.Parts == Course.Parts;
    }))
    {
        bAlreadyImported = true;
        LevelId = Existing->Id;
        return true;
    }

    Course.Id = FGuid::NewGuid();
    const FGuid ImportedId = Course.Id;
    if (!Publish(Course, SlotBase, Error)) return false;
    LevelId = ImportedId;
    return true;
}

bool UBogCourseLibrary::WriteSnapshot(TArray<FBogCourseWorkspace> NewWorkspaces, TArray<FBogCustomCourse> NewPublished,
    const FString& SlotBase, FText& Error)
{
    // Alternate slots so an interrupted write leaves the latest complete library available.
    auto* Snapshot = NewObject<UBogCourseLibrary>();
    Snapshot->Version = 2;
    Snapshot->Revision = Revision + 1;
    Snapshot->Workspaces = MoveTemp(NewWorkspaces);
    Snapshot->Published = MoveTemp(NewPublished);
    if (!UGameplayStatics::SaveGameToSlot(Snapshot, SlotName(SlotBase, Snapshot->Revision % 2), 0))
    {
        Error = FText::FromString(TEXT("写入存档失败。当前草稿仍可编辑并重试。"));
        return false;
    }
    Revision = Snapshot->Revision;
    Version = Snapshot->Version;
    Workspaces = MoveTemp(Snapshot->Workspaces);
    Published = MoveTemp(Snapshot->Published);
    return true;
}
