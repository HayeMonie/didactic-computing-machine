# Crown Sprint Workshop

**English** · [简体中文](README.zh-CN.md) · [日本語](README.ja.md)

Crown Sprint Workshop is a 3D marble racing and course-building project for Windows, built with Unreal Engine 5.9. Its project name is `KaijiPachinko3D`. The default map, **Bog**, is a vertical, multi-level marble machine. Set up obstacles and pick a marble to follow, then open the gate and watch 15 marbles race through tracks, turntables, and the Crown finale. Fate Cards, active skills, and Unlimited Items mode give you more ways to influence the race.

The **Marble Workshop** lets you customize a marble's appearance, trail, and physical attributes and add it to the racing roster. The **Course Workshop** lets you build multi-level machines, tune parts, and run trials. Save courses to the local library or export them as `.bogcourse` files to share.

## Launch and play

1. Install Unreal Engine 5.9 and a Visual Studio or Build Tools installation with a compatible MSVC x64/x86 toolchain and Windows SDK. The project targets 64-bit Windows.
2. Run `Launch-CrownSprintWorkshop.cmd` from the project root. It finds the UE 5.9 installation registered with Epic Games Launcher, builds the Win64 Development Editor target, and launches the editor. Set `CROWN_UE_ROOT` to specify the engine installation path.
3. Open the `Bog` map in Unreal Editor and click **Play**. If the Marble Workshop opens first, close it to return to race setup.

| Key | Action |
| --- | --- |
| `Enter` / `Space` | Start the countdown and release the marbles in standard race setup |
| `V` | Start a trial in standard race setup |
| `F5` | Preview the spring portal chute from the Crown finale |
| `F6` | Toggle Unlimited Items mode |
| `F7` | Open the Marble Workshop |
| `F9` | Open the Course Workshop |

Use `F5`, `F6`, `F7`, and `F9` during the setup phase in Play mode. The distribution notes cover setup on a second PC. [START-HERE.md (Chinese)](START-HERE.md)

## Project architecture

The project registers one Unreal C++ runtime module, `KaijiPachinko3D`. `APachinkoGameMode` drives setup, countdown, racing, and results. `APachinkoMachine` builds the machine and its physical scene. Both workshops integrate with the game viewport through Slate. The Course Workshop has a fixed-step simulator, `FTrial`. The main race uses UE physics components.

```mermaid
flowchart TD
    Map[Default map Bog] --> Mode[APachinkoGameMode]
    Mode --> Machine[APachinkoMachine and race physics]
    Mode --> Rules[Card and item effects]
    Mode --> Display[Camera, HUD, audio and lighting]
    Mode --> Marbles[Marble Workshop]
    Marbles --> Roster[Local marble library and race roster]
    Roster --> Mode
    Mode --> Courses[Course Workshop]
    Courses --> Trial[3D preview and fixed-step trials]
    Courses --> Store[Local course library and bogcourse files]
```

| Feature | Code and assets | Development task for AI | Acceptance checks |
| --- | --- | --- | --- |
| Race flow | [`PachinkoGameMode.cpp`](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp), [`Bog.umap`](Content/Maps/Bog.umap) | Model setup, countdown, gate release, and results as a state machine with explicit transitions. Define which inputs each phase accepts, when to spawn marbles, and which state to clear on restart. | Run a race from setup through results, then restart. Check marble count, finishing order, and whether the previous round's state was cleared. |
| Machine, track, and marble physics | [`PachinkoMachine.cpp`](Source/KaijiPachinko3D/Private/PachinkoMachine.cpp), [`PachinkoGameMode.cpp`](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp) | Build the shortest playable route from release to finish. Add rails, turntables, and barriers section by section. Specify coordinate transforms, collision channels, units, and the forces each mechanism applies. | Compare runs with the same seed. Check for stuck marbles, tunneling, blocked gaps, and missed finishes. Keep a reproducible scene for each issue. |
| Crown finale and spring portal | [`SpringPortalCourse.cpp`](Source/KaijiPachinko3D/Private/SpringPortalCourse.cpp), [`SpringPortalCourseDefinition.h`](Source/KaijiPachinko3D/Public/SpringPortalCourseDefinition.h), [`CourseModules/Finale`](Content/CourseModules/Finale) | Put spring force, wind fields, and portal positions in a `UDataAsset`. Have the Actor use the same configuration in the F5 preview and the full race finale. | Drop a marble and reset in the F5 preview. Verify that a marble can enter and exit the finale during a race, including repeated portal entries. |
| Fate Cards and active skills | [`PachinkoRogue.cpp`](Source/KaijiPachinko3D/Private/PachinkoRogue.cpp), [`PachinkoSkill.cpp`](Source/KaijiPachinko3D/Private/PachinkoSkill.cpp), [`FateCards`](Content/FateCards) | Define card IDs, triggers, targets, durations, and reset rules. Connect card data to effect logic, the HUD, and card artwork. | Check card selection, valid and invalid targets, expiration, and round reset. Compare actual effects with the descriptions on the cards. |
| Unlimited Items | [`BogInfiniteItems.h`](Source/KaijiPachinko3D/Public/BogInfiniteItems.h), [`PachinkoInfiniteItems.cpp`](Source/KaijiPachinko3D/Private/PachinkoInfiniteItems.cpp) | Define placement, collision, pickup or activation, consumption, and expiration. Connect placement validation, visible models, and the status effects on each marble. | In F6 mode, verify placement, removal, route clearance, activation, and cleanup on restart. When adding an item, check its matching Course Workshop part as well. |
| Marble Workshop | [`MarbleWorkshop.h`](Source/KaijiPachinko3D/Public/MarbleWorkshop.h), [`MarbleWorkshop.cpp`](Source/KaijiPachinko3D/Private/MarbleWorkshop.cpp), [`SBogMarbleWorkshop.cpp`](Source/KaijiPachinko3D/Private/SBogMarbleWorkshop.cpp) | Implement marble specifications, the attribute budget, appearance preview, Slate controls, SaveGame persistence, and roster slots. Check the attributes used by both the preview and the main race. | Design and save a marble, equip it, and restart. Confirm the design and roster slot reload. Test an over-budget allocation and a race with custom physics enabled. |
| Course Workshop | [`SBogCourseEditor.cpp`](Source/KaijiPachinko3D/Private/SBogCourseEditor.cpp), [`BogCourseEditorData.h`](Source/KaijiPachinko3D/Private/BogCourseEditorData.h), [`BogCourseEditorCatalog.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorCatalog.cpp), [`BogCourseEditorScene.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorScene.cpp), [`BogCourseEditorTrial.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorTrial.cpp) | Define workspaces, machines, and parts. Connect the catalog, property editor, 3D preview, and trial simulation to shared part definitions. Use a minimal course to test depth, rotation, object selection, and collision directions. | Add and adjust parts in F9. Run both the flat and layered examples. Check that the preview matches the collision geometry and a finish crossed at the wrong depth counts as a miss. |
| Saves and course exchange | [`BogCourseEditorData.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorData.cpp), [`BogCourseFile.cpp`](Source/KaijiPachinko3D/Private/BogCourseFile.cpp) | Define persistence and validation for drafts, published courses, and versioned `.bogcourse` JSON. Use legacy saves and malformed input as fixtures. | Check save and reload, independent copies, separation of drafts from published courses, and export/import round trips. Verify that unsupported versions and invalid parts are rejected. |
| Camera, HUD, and audiovisual feedback | [`PachinkoHUD.cpp`](Source/KaijiPachinko3D/Private/PachinkoHUD.cpp), [`PachinkoFeedback.cpp`](Source/KaijiPachinko3D/Private/PachinkoFeedback.cpp), [`PachinkoGameMode.cpp`](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp) | Specify the HUD data and camera, sound, and lighting cues for countdowns, collisions, item activations, and finishes. | Replay each event to check timing, readouts, and visibility. Resize the window and check HUD alignment with clickable areas. |
| Art assets and packaging | [`Tripo3D`](Content/Tripo3D), [`WorkshopUI`](Content/WorkshopUI), [`PachinkoMaterials`](Content/PachinkoMaterials), [`PachinkoMaterialCommandlet.cpp`](Source/KaijiPachinko3D/Private/PachinkoMaterialCommandlet.cpp), [`DefaultGame.ini`](Config/DefaultGame.ini) | Generate models, textures, and UI images. Have the coding agent standardize paths, scale, and material parameters, create `.uasset` files with UE tools, and check that loose models and images are staged during packaging. | Check model orientation, scale, collision, materials, and missing-resource logs. Build the editor and open the main map and both workshops in a packaged run. |

## Build and integrate each feature with AI

This is a repeatable development workflow. A coding agent reads and edits the project, runs the build, and executes tests. Image or 3D generation tools produce source assets, and the agent imports and verifies them with Unreal tools. You provide the game design, visual references, and playtest feedback. The repository provides concrete examples of the interfaces and asset paths the agent can use.

1. **Start with rules and acceptance criteria.** Describe how a round starts, what the player can do, and what counts as completion. Specify UE 5.9, Win64, the target map, coordinate units, and the C++, assets, config, and tests to deliver. Attach visual references and identify which parts should follow the established style.
2. **Build one playable route.** Start with the default map, `GameMode`, a machine Actor, and a short track. Release one marble and detect its finish. Once the project builds and plays in the editor, add multiple marbles, results, cards, and items. Exercise the normal entry point after each addition.
3. **Deliver and verify one feature at a time.** Have the agent read existing entry points and explain who owns the data, who calls the feature, and when it initializes and cleans up. Specify normal, edge, and failure cases. Commit related source, asset, and config changes together so the feature runs from the main project.
4. **Create and inspect assets in Unreal.** Ask the agent for an asset list and reference paths. Generate source assets, then use Unreal tools to import, scale, assign materials, and save them. Load the map to inspect the result. For course parts, check appearance, collision, and trial behavior. Verify loose models and textures in a packaged build as well.
5. **Iterate using builds, logs, and visuals.** Compile first, then run the relevant automation. For appearance and game feel, use Play mode, screenshots, and logs. When a problem occurs, record the seed, inputs, and reproduction steps, then ask the agent to isolate the smallest failing case and rerun it. Record the commands run, the results, and any checks still pending.

The following example prompt takes a course part from data definition through play and file exchange.

```text
Add a one-way barrier to the UE 5.9 Course Workshop.
Read BogCourseEditorData.h, BogCourseEditorCatalog.cpp, BogCourseEditorScene.cpp,
BogCourseEditorTrial.cpp, BogCourseFile.cpp, and the existing tests first.
Identify where to connect the data, visuals, collision, and persistence.

Implement default dimensions, angle, 3D preview, dragging, and collision in trials.
Define which side lets the ball through and make that direction visible in the preview.
Preserve saved part IDs and loading behavior, and verify a .bogcourse round trip.

Add repeatable checks for forward passage, backward blocking, rotation, and depth isolation.
Run the build-only script and the CrownSprint.CourseEditor suite.
In F9, verify that the part can be added and tested.
Report changed files, commands run, results, and remaining checks.
```

## Build and regression checks

Run this from PowerShell in the project root for a build check.

```powershell
.\Launch-CrownSprintWorkshop.cmd --build-only
```

The `CrownSprint.CourseEditor` suite covers trials, spatial parts, the layered example, the local library, workspaces, the parts catalog, and file exchange. Run it under **Tools → Test Automation** in Unreal Editor or use the command below to write a report to `Saved/Automation/CourseEditor`. [Test source](Source/KaijiPachinko3D/Private/BogCourseEditorTests.cpp) · [Epic's guide to running automation tests](https://dev.epicgames.com/documentation/en-us/unreal-engine/run-automation-tests-in-unreal-engine)

```powershell
$ueRoot = 'D:\Epic Games\UE_5.9' # Set your local UE installation path
$project = (Resolve-Path '.\KaijiPachinko3D.uproject').Path
$report = Join-Path (Get-Location).Path 'Saved\Automation\CourseEditor'
& "$ueRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $project `
  -unattended -nullrhi -nosound -nosplash `
  '-ExecCmds=Automation RunTest CrownSprint.CourseEditor;Quit' `
  "-ReportExportPath=$report"
```

Use the report to validate data and trial behavior. Check Slate controls, visuals, audio, and the full race in a rendered session. For changes that cross feature boundaries, start a race from `Bog`, finish and restart it, then open and exit both the F7 and F9 workshops.

`GameMode` also accepts development flags when launching into `Bog`. Choose the relevant check and inspect the log and exit status. [Startup argument implementation](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp)

| Launch argument | Check |
| --- | --- |
| `-BogSeed=6219 -BogSmoke=1` | Runs one race with the specified seed. Check `BOG SMOKE` in the log. |
| `-SpringPortalAudit` | Runs the spring portal self-check. Check `SPRING PORTAL AUDIT` in the log. |
| `-BogInfiniteItemsAudit` | Checks Unlimited Items placement, activation, and race state. |
| `-BogWorkshopPersistence=write` / `-BogWorkshopPersistence=read` | Launch twice to write and read the test save. Check `WS PERSIST` in the log. |
