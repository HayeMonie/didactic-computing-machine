#include "BogCourseEditorData.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "BogCourseFile.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBogCourseTrialTest, "CrownSprint.CourseEditor.Trial",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBogCourseTrialTest::RunTest(const FString& Parameters)
{
    using namespace BogCourse;
    const auto Run = [](const FBogCustomCourse& Course, int32 Frames)
    {
        FTrial Trial;
        Trial.Launch(Course);
        for (int32 I = 0; I < Frames && Trial.State == FTrial::EState::Running; ++I) Trial.Advance(Course, 1. / 60.);
        return Trial;
    };

    const FBogCustomCourse Example = FBogCustomCourse::Example();
    TestTrue(TEXT("Starter course is valid"), Example.IsValid());
    const auto StarterTrial = Run(Example, 1210);
    TestTrue(*FString::Printf(TEXT("Starter course finishes (x=%.2f y=%.2f t=%.2f)"),
        StarterTrial.Balls[0].Position.X, StarterTrial.Balls[0].Position.Y, StarterTrial.Elapsed), StarterTrial.State == FTrial::EState::Finished);

    auto Course = FBogCustomCourse::Blank();
    TestTrue(TEXT("Straight drop crosses the finish"), Run(Course, 180).State == FTrial::EState::Finished);
    Course.Parts[1].Position.X = 330.;
    TestTrue(TEXT("A drop outside the finish width misses"), Run(Course, 180).State == FTrial::EState::Missed);

    Course.Parts.Add(MakePart(EBogCoursePart::Belt, FVector2D::ZeroVector));
    const auto Forward = Run(Course, 76);
    Course.Parts[2].Power *= -1.;
    const auto Reverse = Run(Course, 76);
    TestTrue(TEXT("Opposite belt speeds propel the marble in opposite directions"), Forward.Balls[0].Position.X > 4. && Reverse.Balls[0].Position.X < -4.);

    Course.Parts[2] = MakePart(EBogCoursePart::Disk, FVector2D::ZeroVector);
    const auto Clockwise = Run(Course, 55);
    Course.Parts[2].Power *= -1.;
    const auto Counterclockwise = Run(Course, 55);
    TestTrue(TEXT("Disk rotation changes the exit direction"), Clockwise.Balls[0].Position.X < -4. && Counterclockwise.Balls[0].Position.X > 4.);

    Course.Parts[2] = MakePart(EBogCoursePart::Jump, FVector2D::ZeroVector);
    Course.Parts[2].Angle = 0.;
    Course.Parts[2].Power = 520.;
    const auto Jump = Run(Course, 58);
    Course.Parts[2].Power = 50.;
    const auto LowJump = Run(Course, 58);
    TestTrue(TEXT("Jump velocity follows the configured power"), Jump.Balls[0].Velocity.Y > LowJump.Balls[0].Velocity.Y + 300.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBogSpatialCourseTest, "CrownSprint.CourseEditor.Spatial",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBogSpatialCourseTest::RunTest(const FString& Parameters)
{
    using namespace BogCourse;
    using Kind = EBogCoursePart;
    using State = FTrial::EState;
    const auto Run = [](const FBogCustomCourse& Course, int32 Frames = 240)
    {
        FTrial Trial;
        Trial.Launch(Course);
        for (int32 I = 0; I < Frames && Trial.State == State::Running; ++I) Trial.Advance(Course, 1. / 60.);
        return Trial;
    };

    auto Course = FBogCustomCourse::Blank();
    Course.Parts[0].Depth = Course.Parts[1].Depth = 120.;
    auto Rail = MakePart(Kind::Rail, FVector2D::ZeroVector);
    Rail.Angle = 0.;
    Course.Parts.Add(Rail);
    TestTrue(TEXT("A rail on another depth does not block the ball"), Run(Course).State == State::Finished);
    Course.Parts[2].Depth = 120.;
    TestTrue(TEXT("A rail at the ball's depth intercepts it"), Run(Course).State == State::Running);
    Course.Parts.SetNum(2);
    Course.Parts[1].Depth = -120.;
    TestTrue(TEXT("Crossing the finish at the wrong depth misses"), Run(Course).State == State::Missed);

    auto Ramp = MakePart(Kind::Belt, FVector2D::ZeroVector);
    Ramp.Depth = 120.;
    Ramp.Angle = 0.;
    Ramp.RotateZ = 60.;
    Course.Parts.Add(Ramp);
    const auto FirstLayer = Run(Course, 145);
    TestTrue(*FString::Printf(TEXT("A turned conveyor sends the ball out of its starting plane (depth %.2f cm)"),
        FirstLayer.Balls[0].Position.Z),
        FMath::Abs(FirstLayer.Balls[0].Position.Z - 120.) > 12.);

    Course.Parts[2] = MakePart(Kind::PortalIn, {0., 145.});
    Course.Parts[2].Depth = 120.;
    auto& Exit = Course.Parts.Add_GetRef(MakePart(Kind::PortalOut, {0., -40.}));
    Exit.Depth = -120.;
    Exit.Angle = -90.;
    TestTrue(TEXT("A pair of portals connects a playable route between two depths"), Run(Course).State == State::Finished);

    Ramp.RotateX = 32.;
    Ramp.RotateZ = -27.;
    const FVector TrialVector(40., 23., 17.);
    const auto TrialResult = Ramp.TrialTilt().RotateVector(TrialVector);
    const auto SceneResult = Ramp.SceneTilt().RotateVector(FVector(-TrialVector.Z, TrialVector.X, TrialVector.Y));
    TestTrue(TEXT("Visual and collision axes agree for compound rotations"),
        SceneResult.Equals(FVector(-TrialResult.Z, TrialResult.X, TrialResult.Y), UE_KINDA_SMALL_NUMBER));

    FCanvasView View;
    View.Center = {325., -80.};
    FOrbitView Orbit;
    Orbit.bEnabled = true;
    Orbit.Depth = 120.;
    const FVector2D Pointer(.38, -.47);
    const FVector Ray = Orbit.RayOrigin(Pointer, View) + Orbit.Rotation().Vector() * 200.;
    TestTrue(TEXT("Picking rays and orbit projection agree"), Orbit.Project(Ray, View).Equals(Pointer, UE_KINDA_SMALL_NUMBER));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBogLayeredExampleTest, "CrownSprint.CourseEditor.LayeredExample",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBogLayeredExampleTest::RunTest(const FString& Parameters)
{
    using namespace BogCourse;
    using State = FTrial::EState;
    const auto Run = [](const FBogCustomCourse& Course)
    {
        FTrial Trial;
        Trial.Launch(Course);
        for (int32 Frame = 0; Frame < 360 && Trial.State == State::Running; ++Frame)
            Trial.Advance(Course, 1. / 60.);
        return Trial.State;
    };

    const auto Example = FBogCustomCourse::LayeredExample();
    if (!TestTrue(TEXT("The layered example is a valid, editable spatial machine"), Example.IsValid() && Example.IsSpatial())) return false;
    TestTrue(TEXT("The example finishes on the back layer"), Run(Example) == State::Finished);
    for (int32 Index = 2; Index < Example.Parts.Num(); ++Index)
    {
        auto Incomplete = Example;
        const auto Removed = Incomplete.Parts[Index].Kind;
        Incomplete.Parts.RemoveAt(Index);
        TestTrue(*FString::Printf(TEXT("The rear finish cannot be reached without %s at index %d"), Info(Removed).Name, Index),
            Run(Incomplete) == State::Missed);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBogCourseLibraryTest, "CrownSprint.CourseEditor.Library",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBogCourseLibraryTest::RunTest(const FString& Parameters)
{
    const FString Slot = TEXT("CourseEditorTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT
    {
        UGameplayStatics::DeleteGameInSlot(Slot + TEXT("_A"), 0);
        UGameplayStatics::DeleteGameInSlot(Slot + TEXT("_B"), 0);
    };

    auto* Legacy = NewObject<UBogCourseLibrary>();
    Legacy->Revision = 1;
    auto Course = FBogCustomCourse::Example();
    const auto LegacyId = Course.Id;
    Legacy->Courses.Add(Course);
    if (!TestTrue(TEXT("Write legacy slot"), UGameplayStatics::SaveGameToSlot(Legacy, Slot + TEXT("_B"), 0))) return false;
    auto* Store = UBogCourseLibrary::Load(Slot);
    if (!TestEqual(TEXT("Legacy course becomes one workspace"), Store->Workspaces.Num(), 1)) return false;
    auto Draft = Store->Workspaces[0];
    if (!TestEqual(TEXT("Legacy machine is retained"), Draft.Machines.Num(), 1)) return false;
    TestEqual(TEXT("Legacy machine ID"), Draft.Machines[0].Id, LegacyId);
    TestEqual(TEXT("Legacy dimensions"), Draft.Machines[0].Dimensions, FVector2D(800., 800.));

    auto Second = FBogCustomCourse::Blank();
    Second.Name = TEXT("测试 — 第二台机器");
    Second.Resize({1050., 1640.}, {1250., -110.});
    Second.Parts.Add(BogCourse::MakePart(EBogCoursePart::Belt, {112.5, 413.75}));
    Second.Parts[2].Angle = -28.5;
    Second.Parts[2].Power = -301.5;
    Draft.Machines.Add(Second);
    FText Error;
    if (!TestTrue(TEXT("Save multiple machines"), Store->WriteWorkspace(Draft, false, Slot, Error))) return false;
    if (!TestTrue(TEXT("Publish independently"), Store->Publish(Draft.Machines[1], Slot, Error))) return false;
    Draft.Machines[1].Parts[2].Power = 100.;
    if (!TestTrue(TEXT("Editing the draft can be saved separately"), Store->WriteWorkspace(Draft, false, Slot, Error))) return false;

    auto* Reloaded = UBogCourseLibrary::Load(Slot);
    if (!TestEqual(TEXT("One workspace reloads"), Reloaded->Workspaces.Num(), 1)) return false;
    if (!TestEqual(TEXT("Both machines reload"), Reloaded->Workspaces[0].Machines.Num(), 2)) return false;
    if (!TestEqual(TEXT("One published level reloads"), Reloaded->Published.Num(), 1)) return false;
    const auto& Saved = Reloaded->Workspaces[0].Machines[1];
    const auto& Published = Reloaded->Published[0];
    TestEqual(TEXT("Workspace placement"), Saved.CanvasPosition, Second.CanvasPosition);
    TestEqual(TEXT("Published level has its own origin"), Published.CanvasPosition, FVector2D::ZeroVector);
    TestEqual(TEXT("Published retains machine dimensions"), Published.Dimensions, Second.Dimensions);
    TestEqual(TEXT("Published keeps Unicode name"), Published.Name, Second.Name);
    TestEqual(TEXT("Published retains original parameter"), Published.Parts[2].Power, -301.5);
    TestEqual(TEXT("Workspace keeps the subsequent edit"), Saved.Parts[2].Power, 100.);

    UGameplayStatics::DeleteGameInSlot(Slot + TEXT("_A"), 0);
    auto* Recovered = UBogCourseLibrary::Load(Slot);
    if (TestEqual(TEXT("Missing latest slot falls back to the previous workspace"), Recovered->Workspaces.Num(), 1))
        TestEqual(TEXT("Previous snapshot kept its earlier draft"), Recovered->Workspaces[0].Machines[1].Parts[2].Power, -301.5);

    Draft.Name = TEXT("画布副本");
    if (TestTrue(TEXT("Save an independent copy"), Recovered->WriteWorkspace(Draft, true, Slot, Error)))
    {
        TestNotEqual(TEXT("Copy has a new workspace ID"), Draft.Id, LegacyId);
        TestNotEqual(TEXT("Copy has an independent machine ID"), Draft.Machines[1].Id, Published.Id);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBogCourseWorkspaceTest, "CrownSprint.CourseEditor.Workspace",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBogCourseWorkspaceTest::RunTest(const FString& Parameters)
{
    using namespace BogCourse;
    FCanvasView View;
    View.Center = {180000., -925000.};
    const FVector2D Anchor(.6, -.25);
    const auto World = View.ToWorld(Anchor);
    View.Zoom(-19., Anchor);
    TestTrue(TEXT("Zoom out keeps the world point under the cursor"), View.ToWorld(Anchor).Equals(World, .0001));
    View.Zoom(19., Anchor);
    TestTrue(TEXT("Zoom in keeps the same world point"), View.ToWorld(Anchor).Equals(World, .0001));

    auto Machine = FBogCustomCourse::Blank();
    const auto OldStart = Machine.Parts[0].Position;
    Machine.Resize({440., 2000.}, {125., -310.});
    TestEqual(TEXT("Resize retains a part's world position"), Machine.CanvasPosition + Machine.Parts[0].Position, OldStart);
    TestTrue(TEXT("Rectangular machine validates"), Machine.IsValid());
    Machine.Parts[0].Position = {0., 845.};
    Machine.Parts[1].Position = {0., -845.};
    FTrial Trial;
    Trial.Launch(Machine);
    for (int32 I = 0; I < 360 && Trial.State == FTrial::EState::Running; ++I) Trial.Advance(Machine, 1. / 60.);
    TestTrue(TEXT("Tall machines use their own finish and physical boundaries"), Trial.State == FTrial::EState::Finished);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBogCourseCatalogTest, "CrownSprint.CourseEditor.ExpandedCatalog",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBogCourseCatalogTest::RunTest(const FString& Parameters)
{
    using namespace BogCourse;
    using Kind = EBogCoursePart;
    auto Catalog = FBogCustomCourse::Blank();
    int32 Items = 0;
    for (int32 I = int32(Kind::Belt); I < int32(Kind::Count); ++I)
    {
        const auto Part = MakePart(Kind(I), {-320. + (I % 8) * 80., 220. - (I / 8) * 96.});
        Catalog.Parts.Add(Part);
        TestTrue(*FString::Printf(TEXT("Default parameters are valid for %s"), Info(Part.Kind).Name), Catalog.IsValid());
        if (ItemType(Part.Kind).IsSet()) ++Items;
    }
    TestEqual(TEXT("All in-game prop types are mapped"), Items, int32(EBogItem::Count));
    TestEqual(TEXT("All editor tools fit in a save"), Catalog.Parts.Num(), int32(Kind::Count));

    auto Course = FBogCustomCourse::Blank();
    Course.Parts[1].Position.X = 220.;
    Course.Parts[1].Size = 65.;
    Course.Parts.Add(MakePart(Kind::PortalIn, {0., 165.}));
    Course.Parts.Add(MakePart(Kind::PortalOut, {220., -188.}));
    Course.Parts.Last().Power = 2.;
    FTrial Trial;
    Trial.Launch(Course);
    TestEqual(TEXT("Different channels do not link"), Trial.PortalExit(2), INDEX_NONE);
    for (int32 I = 0; I < 180; ++I) Trial.Advance(Course, 1. / 60.);
    TestTrue(TEXT("Unlinked portal allows the ball to pass through"), Trial.State == FTrial::EState::Missed);
    Course.Parts.Last().Power = 1.;
    Trial.Launch(Course);
    TestEqual(TEXT("Same channel connects the entry and exit"), Trial.PortalExit(2), 3);
    for (int32 I = 0; I < 180; ++I) Trial.Advance(Course, 1. / 60.);
    TestTrue(TEXT("A paired portal can route the ball to the finish"), Trial.State == FTrial::EState::Finished);

    Course = FBogCustomCourse::Blank();
    Course.Parts.Add(MakePart(Kind::ItemWind, {-70., 145.}));
    Trial.Launch(Course);
    for (int32 I = 0; I < 62; ++I) Trial.Advance(Course, 1. / 60.);
    TestTrue(TEXT("Wind pushes a marble in its configured direction"), Trial.Balls[0].Position.X > 25.);
    TestFalse(TEXT("Wind remains available after contact"), Trial.IsConsumed(2));

    Course.Parts[2] = MakePart(Kind::ItemCandy, {0., 165.});
    Course.Parts[2].Option = int32(EBogCandy::Bounce);
    Course.Parts[2].Power = -1.;
    Trial.Launch(Course, 3);
    for (int32 I = 0; I < 180; ++I) Trial.Advance(Course, 1. / 60.);
    TestEqual(TEXT("Three test marbles complete the blank course"), Trial.FinishedCount(), 3);
    TestTrue(TEXT("Candy is consumed on contact"), Trial.IsConsumed(2));
    TestEqual(TEXT("Candy applies the chosen attribute and sign"), Trial.Balls[0].Effects.Attr[int32(EBogCandy::Bounce)], -1);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBogCourseTransferTest, "CrownSprint.CourseEditor.FileTransfer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBogCourseTransferTest::RunTest(const FString& Parameters)
{
    const FString Path = FPaths::ProjectSavedDir() / (TEXT("分享关卡-") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".bogcourse"));
    const FString Slot = TEXT("CourseTransferTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT
    {
        IFileManager::Get().Delete(*Path, false, false, true);
        UGameplayStatics::DeleteGameInSlot(Slot + TEXT("_A"), 0);
        UGameplayStatics::DeleteGameInSlot(Slot + TEXT("_B"), 0);
    };

    auto Original = FBogCustomCourse::Example();
    Original.Name = TEXT("分享关卡 · {测试} \"二\"");
    Original.Resize({975.2, 1243.5}, FVector2D::ZeroVector);
    Original.CanvasPosition = {2400., -1460.};
    auto& Candy = Original.Parts.Add_GetRef(BogCourse::MakePart(EBogCoursePart::ItemCandy, {316.875, -83.7}));
    Candy.Option = int32(EBogCandy::Bounce);
    Candy.Power = -1.;
    FText Error;
    if (!TestTrue(TEXT("Export a complete machine"), BogCourseFile::Write(Original, Path, Error))) return false;
    FBogCustomCourse Imported;
    if (!TestTrue(TEXT("Read the exported file"), BogCourseFile::Read(Path, Imported, Error))) return false;
    TestEqual(TEXT("Name survives transfer"), Imported.Name, Original.Name);
    TestEqual(TEXT("Dimensions survive transfer"), Imported.Dimensions, Original.Dimensions);
    TestTrue(TEXT("All part positions and parameters survive transfer"), Imported.Parts == Original.Parts);
    TestEqual(TEXT("Workshop coordinates stay private"), Imported.CanvasPosition, FVector2D::ZeroVector);
    TestFalse(TEXT("The file has no local ID"), Imported.Id.IsValid());

    auto* Library = UBogCourseLibrary::Load(Slot);
    auto Existing = FBogCustomCourse::Blank();
    Existing.Name = Original.Name;
    if (!TestTrue(TEXT("Save a different release with the same name"), Library->Publish(Existing, Slot, Error))) return false;
    FGuid ImportedId;
    bool bAlreadyImported = false;
    if (!TestTrue(TEXT("Import a release"), Library->ImportPublished(Imported, Slot, ImportedId, bAlreadyImported, Error))) return false;
    TestFalse(TEXT("New imports are added"), bAlreadyImported);
    TestNotEqual(TEXT("Import does not replace a same-named course"), ImportedId, Existing.Id);
    auto* Reloaded = UBogCourseLibrary::Load(Slot);
    if (!TestEqual(TEXT("Both levels reload"), Reloaded->Published.Num(), 2)) return false;
    TestTrue(TEXT("Previously imported file can be opened again"), Reloaded->ImportPublished(Imported, Slot, ImportedId, bAlreadyImported, Error));
    TestTrue(TEXT("Identical files use the existing release"), bAlreadyImported);
    TestEqual(TEXT("Reimport does not make a duplicate"), Reloaded->Published.Num(), 2);

    TestFalse(TEXT("A version-one export opens at zero depth"), Imported.IsSpatial());
    auto Spatial = Original;
    Spatial.Parts[0].Depth = 225.;
    Spatial.Parts[1].Depth = -200.;
    Spatial.Parts[2].Depth = 87.4;
    Spatial.Parts[2].RotateX = 24.5;
    Spatial.Parts[2].RotateZ = -82.25;
    if (!TestTrue(TEXT("Export a spatial machine"), BogCourseFile::Write(Spatial, Path, Error))) return false;
    if (!TestTrue(TEXT("Reopen a spatial machine"), BogCourseFile::Read(Path, Imported, Error))) return false;
    TestTrue(TEXT("Depth and three-axis rotation survive transfer"), Imported.Parts == Spatial.Parts);
    TestTrue(TEXT("Import the spatial release"), Reloaded->ImportPublished(Imported, Slot, ImportedId, bAlreadyImported, Error));
    Reloaded = UBogCourseLibrary::Load(Slot);
    const auto* Reopened = Reloaded->Published.FindByPredicate([ImportedId](const auto& Course){ return Course.Id == ImportedId; });
    TestTrue(TEXT("Spatial transforms survive save and reload"), Reopened && Reopened->Parts == Spatial.Parts);
    Spatial.Parts[2].Depth = BogCourse::MaxPartDepth + 1.;
    TestFalse(TEXT("Out-of-range transforms cannot be exported"), BogCourseFile::Write(Spatial, Path, Error));

    TestTrue(TEXT("Write invalid input fixture"), FFileHelper::SaveStringToFile(TEXT("{\"format\":\"CrownSprintCourse\",\"version\":9001}"), *Path));
    TestFalse(TEXT("Unsupported versions are rejected"), BogCourseFile::Read(Path, Imported, Error));
    TestTrue(TEXT("Writing again can replace an existing export"), BogCourseFile::Write(Original, Path, Error));
    FString Text;
    if (!TestTrue(TEXT("Read fixture JSON"), FFileHelper::LoadFileToString(Text, *Path))) return false;
    Text = Text.Replace(TEXT("\"ItemCandy\""), TEXT("\"UnknownPart\""));
    TestTrue(TEXT("Write unknown part fixture"), FFileHelper::SaveStringToFile(Text, *Path));
    TestFalse(TEXT("Unknown parts are rejected"), BogCourseFile::Read(Path, Imported, Error));
    return true;
}
#endif
