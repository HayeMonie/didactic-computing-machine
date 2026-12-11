#include "PachinkoGameMode.h"

#include "BogCourseEditorScene.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "SBogCourseEditor.h"

bool APachinkoGameMode::OpenCourseEditor()
{
    if (CourseEditorScreen || WorkshopScreen || SpringPortalCourse || Phase != EBogRacePhase::Build || GUsingNullRHI) return false;
    auto* PC = GetWorld()->GetFirstPlayerController();
    auto* Viewport = GetWorld()->GetGameViewport();
    if (!PC || !Viewport) return false;

    CourseEditorScene = GetWorld()->SpawnActor<ABogCourseEditorScene>(FVector(0., 40000., 4000.), FRotator::ZeroRotator);
    if (!CourseEditorScene || !CourseEditorScene->Build(*Machine))
    {
        if (CourseEditorScene) CourseEditorScene->Destroy();
        CourseEditorScene = nullptr;
        SetStatus(TEXT("赛道工坊资源加载失败。"), false);
        return false;
    }

    bShowWorkshopOnLaunch = false;
    SAssignNew(CourseEditorScreen, SBogCourseEditor).Scene(CourseEditorScene)
        .Close(FSimpleDelegate::CreateUObject(this, &APachinkoGameMode::CloseCourseEditor, true));
    Viewport->AddViewportWidgetContent(CourseEditorScreen.ToSharedRef(), 110);
    FInputModeUIOnly Input;
    Input.SetWidgetToFocus(CourseEditorScreen.ToSharedRef());
    Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(Input);
    PC->bShowMouseCursor = true;
    return true;
}

void APachinkoGameMode::CloseCourseEditor(bool bRestoreInput)
{
    if (!CourseEditorScreen) return;
    // The closing Slate event can still be on the stack.
    RetiringCourseEditor = MoveTemp(CourseEditorScreen);
    if (auto* Viewport = GetWorld()->GetGameViewport())
        Viewport->RemoveViewportWidgetContent(RetiringCourseEditor.ToSharedRef());
    if (CourseEditorScene) CourseEditorScene->Destroy();
    CourseEditorScene = nullptr;

    if (!bRestoreInput) return;
    if (auto* PC = GetWorld()->GetFirstPlayerController())
    {
        FInputModeGameAndUI Input;
        Input.SetHideCursorDuringCapture(false);
        Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(Input);
        PC->bShowMouseCursor = true;
    }
}
