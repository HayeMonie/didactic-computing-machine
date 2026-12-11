# クラウンスプリント工房 · Crown Sprint Workshop

[English](README.md) · [简体中文](README.zh-CN.md) · **日本語**

Unreal Engine 5.9 を使用した Windows 向けの 3D ビー玉レース・コース制作プロジェクトです。プロジェクト名は `KaijiPachinko3D` です。デフォルトマップの **Bog（沼地）** は、縦型の多層ビー玉マシンです。レース前にギミックを配置して注目するビー玉を選び、スタート後は 15 個のビー玉がレールや回転盤、王冠の最終区間を抜ける様子を観戦できます。運命カード、アクティブスキル、アイテム無制限モードを通してレースに介入できます。

**ビー玉工房**では、外見、軌跡エフェクト、物理特性を設定し、作ったビー玉を出走枠に登録できます。**コース工房**では、多層のマシンを組み立てて部品の設定を調整し、試走できます。完成したコースはローカルのライブラリに保存したり、`.bogcourse` ファイルに書き出して共有したりできます。

## 起動とプレイ

1. Windows 64 ビット、Unreal Engine 5.9、および互換性のある MSVC x64/x86 ツールチェーンと Windows SDK を含む Visual Studio または Build Tools を用意します。
2. プロジェクトのルートで `Launch-CrownSprintWorkshop.cmd` を実行します。スクリプトは Epic Games Launcher に登録された UE 5.9 を探し、Win64 Development Editor ターゲットをビルドしてエディターを起動します。環境変数 `CROWN_UE_ROOT` でもエンジンの場所を指定できます。
3. Unreal Editor で `Bog` を開き、**Play（プレイ）**をクリックします。先にビー玉工房が表示された場合は閉じるとレース準備画面に戻ります。

| キー | 操作 |
| --- | --- |
| `Enter` / `Space` | 通常のレース準備画面でカウントダウンを開始し、ビー玉を発走させる |
| `V` | 通常のレース準備画面で試走を開始 |
| `F5` | 王冠の最終区間にある、ばね付きワープ溝をプレビュー |
| `F6` | アイテム無制限モードを切り替え |
| `F7` | ビー玉工房を開く |
| `F9` | コース工房を開く |

`F5`、`F6`、`F7`、`F9` はプレイ中のレース準備段階で使用します。別の PC での動作手順は配布用ガイドを参照してください。 [START-HERE.md（中国語）](START-HERE.md)

## プロジェクトの構成

Unreal の C++ ランタイムモジュールは `KaijiPachinko3D` です。`APachinkoGameMode` が準備、カウントダウン、レース、結果表示を制御し、`APachinkoMachine` がマシンと物理シーンを構築します。両方の工房は Slate を使ってゲームビューポートに組み込まれています。コース工房の `FTrial` は固定ステップで試走を計算し、メインレースでは UE の物理コンポーネントを使用します。

```mermaid
flowchart TD
    Map[デフォルトマップ Bog] --> Mode[APachinkoGameMode]
    Mode --> Machine[APachinkoMachine とレースの物理演算]
    Mode --> Rules[カードとアイテムの効果]
    Mode --> Display[カメラ・HUD・音・照明]
    Mode --> Marbles[ビー玉工房]
    Marbles --> Roster[ローカルのビー玉ライブラリと出走枠]
    Roster --> Mode
    Mode --> Courses[コース工房]
    Courses --> Trial[3D プレビューと固定ステップの試走]
    Courses --> Store[ローカルのコースライブラリと bogcourse ファイル]
```

| 機能 | コードとアセット | AI に任せる開発作業 | 確認方法 |
| --- | --- | --- | --- |
| レース進行 | [`PachinkoGameMode.cpp`](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp)、[`Bog.umap`](Content/Maps/Bog.umap) | 準備、カウントダウン、発走、結果をステートマシンで定義する。各段階で受け付ける入力、ビー玉を生成するタイミング、再開時に初期化する状態を決める。 | 準備から結果表示まで進めて、もう一度レースを開始する。球数、順位、前のラウンドの状態が初期化されることを確認する。 |
| マシン、コース、ビー玉の物理演算 | [`PachinkoMachine.cpp`](Source/KaijiPachinko3D/Private/PachinkoMachine.cpp)、[`PachinkoGameMode.cpp`](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp) | 発走口からゴールまでの最小のコースを作り、レール、回転盤、ガイド板などを区間ごとに追加する。座標変換、衝突チャンネル、単位、ギミックが加える力を明記する。 | 同じシードで変更前後を比較する。球の詰まり、すり抜け、狭い通路の閉塞、ゴールの判定漏れを調べ、再現できるシーンを残す。 |
| 王冠の最終区間とばねワープ | [`SpringPortalCourse.cpp`](Source/KaijiPachinko3D/Private/SpringPortalCourse.cpp)、[`SpringPortalCourseDefinition.h`](Source/KaijiPachinko3D/Public/SpringPortalCourseDefinition.h)、[`CourseModules/Finale`](Content/CourseModules/Finale) | ばねの推力、風が作用する範囲、ワープの位置を `UDataAsset` に定義する。Actor が同じ設定を F5 プレビューと本番レースの両方で使うようにする。 | F5 プレビューで球を落とし、リセットする。本番レースでギミックに入り、抜けられることを確認する。連続でワープに入る動作も試す。 |
| 運命カードとアクティブスキル | [`PachinkoRogue.cpp`](Source/KaijiPachinko3D/Private/PachinkoRogue.cpp)、[`PachinkoSkill.cpp`](Source/KaijiPachinko3D/Private/PachinkoSkill.cpp)、[`FateCards`](Content/FateCards) | カード ID、発動条件、対象、継続時間、リセット条件を決める。カードデータを効果の処理、HUD、カード画像につなぐ。 | カードの選択、有効・無効な対象、効果終了、ラウンド切り替えを試す。カードの説明と実際の効果を照合する。 |
| アイテム無制限 | [`BogInfiniteItems.h`](Source/KaijiPachinko3D/Public/BogInfiniteItems.h)、[`PachinkoInfiniteItems.cpp`](Source/KaijiPachinko3D/Private/PachinkoInfiniteItems.cpp) | アイテムの配置、衝突、取得や発動、消費、効果終了の条件を決める。配置チェック、モデル、ビー玉ごとの状態をつなぐ。 | F6 モードで配置、撤回、通路の確保、効果の発動、再開時の初期化を確認する。新しいアイテムは、コース工房の対応部品でも試す。 |
| ビー玉工房 | [`MarbleWorkshop.h`](Source/KaijiPachinko3D/Public/MarbleWorkshop.h)、[`MarbleWorkshop.cpp`](Source/KaijiPachinko3D/Private/MarbleWorkshop.cpp)、[`SBogMarbleWorkshop.cpp`](Source/KaijiPachinko3D/Private/SBogMarbleWorkshop.cpp) | ビー玉の仕様、性能ポイントの上限、外見のプレビュー、Slate の操作、SaveGame、出走枠を実装する。プレビューと本番レースが参照する性能値を確認する。 | ビー玉を作成・保存して出走枠へ登録し、再起動後も作品と出走枠が復元されることを確認する。上限を超えたポイント配分とカスタム物理特性の有効化も試す。 |
| コース工房 | [`SBogCourseEditor.cpp`](Source/KaijiPachinko3D/Private/SBogCourseEditor.cpp)、[`BogCourseEditorData.h`](Source/KaijiPachinko3D/Private/BogCourseEditorData.h)、[`BogCourseEditorCatalog.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorCatalog.cpp)、[`BogCourseEditorScene.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorScene.cpp)、[`BogCourseEditorTrial.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorTrial.cpp) | ワークスペース、マシン、部品を定義し、カタログ、設定欄、3D プレビュー、試走で同じ部品定義を参照する。最小構成のコースで奥行き、回転、選択、衝突方向を確認する。 | F9 で部品を追加・調整し、平面と多層のサンプルを試走する。プレビューと衝突形状が一致し、奥行きの違う位置からのゴール通過が無効になることを確認する。 |
| セーブとコースの共有 | [`BogCourseEditorData.cpp`](Source/KaijiPachinko3D/Private/BogCourseEditorData.cpp)、[`BogCourseFile.cpp`](Source/KaijiPachinko3D/Private/BogCourseFile.cpp) | 下書き、公開コース、バージョン付き `.bogcourse` JSON の保存と検証を実装する。旧形式のセーブや不正データをテスト入力に使う。 | 保存と再読込、別名保存、下書きと公開コースの独立性、エクスポート後の再インポートを確認する。未対応バージョンや不正な部品が拒否されることも確かめる。 |
| カメラ、HUD、音と光の演出 | [`PachinkoHUD.cpp`](Source/KaijiPachinko3D/Private/PachinkoHUD.cpp)、[`PachinkoFeedback.cpp`](Source/KaijiPachinko3D/Private/PachinkoFeedback.cpp)、[`PachinkoGameMode.cpp`](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp) | カウントダウン、衝突、アイテム発動、ゴール通過で表示する HUD 情報と、カメラ・音・光の演出を定義する。 | イベントを再現し、演出のタイミング、数値表示、視認性を確認する。ウィンドウサイズを変えて HUD とクリック領域が一致することも確かめる。 |
| アート素材とパッケージ化 | [`Tripo3D`](Content/Tripo3D)、[`WorkshopUI`](Content/WorkshopUI)、[`PachinkoMaterials`](Content/PachinkoMaterials)、[`PachinkoMaterialCommandlet.cpp`](Source/KaijiPachinko3D/Private/PachinkoMaterialCommandlet.cpp)、[`DefaultGame.ini`](Config/DefaultGame.ini) | 生成ツールでモデル、テクスチャ、UI 画像を作る。コーディングエージェントにパス、スケール、マテリアル設定をそろえさせ、UE ツールで `.uasset` を生成する。モデルや画像の元ファイルもパッケージに含まれることを確認する。 | モデルの向き、スケール、衝突、マテリアル、リソース不足時のログを確認する。エディターをビルドし、パッケージ版でメインマップと両方の工房を開く。 |

## AI で各機能を開発し、組み合わせる方法

以下は同じ構成を作るための再現可能な手順です。コーディングエージェントがプロジェクトを読み書きし、ビルドとテストを実行します。画像・3D 生成ツールで作った素材は、エージェントが UE のツールで取り込み、動作を確認します。人はゲームの目標、参考資料、プレイテストのフィードバックを用意します。コードの実際の境界やアセットの参照パスは、このリポジトリで確認できます。

1. **ルールと受け入れ条件を書く。** ラウンドの開始条件、プレイヤーができること、完了条件を示します。UE 5.9、Win64、対象マップ、座標の単位、必要な C++ コード、アセット、設定、テストを指定します。参考画像を添える場合は既存のデザインに合わせる部分を明記します。
2. **最初に遊べるコースを一本作る。** デフォルトマップ、`GameMode`、マシンの Actor、最小限のコースから始めます。まず球を出してゴールを判定します。エディターでビルドとプレイを確認してから、複数球、結果表示、カード、アイテムを追加します。追加のたびに通常の操作手順で確認します。
3. **機能ごとに実装と検証を行う。** エージェントに既存の入口を読ませ、データの所有者、呼び出し元、初期化とクリーンアップの時期を説明させます。通常、境界、失敗の各ケースを渡します。関連するソース、UE アセット、設定を一緒にコミットし、プロジェクトの通常の入口から動くようにします。
4. **エンジンでアセットを作成・確認する。** 必要なモデル、マテリアル、UI 画像、データアセットと参照パスを一覧にします。生成した素材は UE のツールで取り込み、スケールとマテリアルを設定して保存し、マップを開いて確認します。コース部品は見た目、衝突、試走を確認します。ファイルパスで読み込むモデルや画像はパッケージ版でも確認します。
5. **ビルド、ログ、画面を使って反復する。** まずコンパイルし、関連する自動テストを実行します。見た目や操作感はプレイ、スクリーンショット、ログで確認します。不具合が出たらシード、入力、再現手順を固定し、エージェントに最小の失敗ケースを絞り込ませて再実行します。実行したコマンド、結果、残っている確認項目を記録します。

以下は、部品のデータ定義から試走とファイルのやり取りまでを接続する、コーディングエージェント向けの依頼例です。

```text
UE 5.9 のコース工房に、一方向にだけ通れるゲートを追加してください。
まず BogCourseEditorData.h、BogCourseEditorCatalog.cpp、BogCourseEditorScene.cpp、
BogCourseEditorTrial.cpp、BogCourseFile.cpp と既存のテストを読み、
データ、描画、衝突、保存の接続箇所を整理してください。

既定のサイズ、角度、3D プレビュー、ドラッグ、試走時の衝突を実装します。
通過できる側を決め、プレビューで向きが分かるようにしてください。
保存済み部品の ID と読み込み動作を維持し、.bogcourse の往復を確認してください。

正方向で通過、逆方向で停止、回転後も向きが一致、別の奥行きでは影響を受けない、
という再現可能なテストを追加してください。
ビルドのみのスクリプトと CrownSprint.CourseEditor を実行し、
F9 で部品の追加と試走を確認してください。
変更したファイル、実行したコマンド、結果、残っている確認項目を報告してください。
```

## ビルドと回帰テスト

プロジェクトのルートで PowerShell からビルド確認を実行します。

```powershell
.\Launch-CrownSprintWorkshop.cmd --build-only
```

`CrownSprint.CourseEditor` の自動テストは、試走、立体部品、多層サンプル、ローカルライブラリ、ワークスペース、部品カタログ、ファイルのやり取りをカバーします。Unreal Editor の **Tools → Test Automation** から実行するか、以下のコマンドでレポートを `Saved/Automation/CourseEditor` に出力できます。 [テストのソース](Source/KaijiPachinko3D/Private/BogCourseEditorTests.cpp) · [Epic の自動テスト実行ガイド](https://dev.epicgames.com/documentation/en-us/unreal-engine/run-automation-tests-in-unreal-engine)

```powershell
$ueRoot = 'D:\Epic Games\UE_5.9' # この PC の UE のインストール先に変更
$project = (Resolve-Path '.\KaijiPachinko3D.uproject').Path
$report = Join-Path (Get-Location).Path 'Saved\Automation\CourseEditor'
& "$ueRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $project `
  -unattended -nullrhi -nosound -nosplash `
  '-ExecCmds=Automation RunTest CrownSprint.CourseEditor;Quit' `
  "-ReportExportPath=$report"
```

レポートでデータと試走の動作を確認します。Slate の操作、描画、音、レース全体は画面を表示したプレイセッションで確認してください。複数の機能にまたがる変更では、`Bog` で発走から結果表示と再開まで進め、F7・F9 の工房を開いて戻る操作も試します。

`Bog` の起動時に利用できる開発用の引数も `GameMode` にあります。変更内容に合う検査を選び、ログと終了ステータスを確認してください。 [起動引数の実装](Source/KaijiPachinko3D/Private/PachinkoGameMode.cpp)

| 起動引数 | 確認内容 |
| --- | --- |
| `-BogSeed=6219 -BogSmoke=1` | 指定シードでレースを 1 回実行します。ログの `BOG SMOKE` を確認します。 |
| `-SpringPortalAudit` | ばねワープの自己テストを実行します。ログの `SPRING PORTAL AUDIT` を確認します。 |
| `-BogInfiniteItemsAudit` | アイテムの配置、発動、レース状態を自己テストで確認します。 |
| `-BogWorkshopPersistence=write` / `-BogWorkshopPersistence=read` | テスト用セーブの書き込みと読み込みを別々に起動して実行します。ログの `WS PERSIST` を確認します。 |
