# 上游基线与改动记录

> 目的：明确本项目基于哪个上游版本、改了哪些上游文件，便于上游更新时同步合并。

## 基线

| 项目 | 值 |
|---|---|
| 上游仓库 | https://github.com/qiuye1314/Starflow-V2-Android |
| 基线标签 | `v2.0`（https://github.com/qiuye1314/Starflow-V2-Android/releases/tag/v2.0 ） |
| 基线 commit | `1ec931236e6409c1b20e3e3d73b371c87455a333` |
| 建立日期 | 2026-12-30 |
| 开发分支 | `feature/quota-float` |
| 远端约定 | `upstream` = 原仓库；fork 建好后 `origin` = 我方 fork |

## 我方改动清单（文件级）

阶段①（fork 基线与应用标识改造）：

| 文件 | 类型 | 改动内容与原因 |
|---|---|---|
| `gradle.properties` | 新增 | 集中配置 `appPackage` / `appVersionCode` / `appVersionName`，换包名或升版本只改这一处 |
| `app/build.gradle` | 上游文件修改 | `namespace`、`applicationId` 改为读取 `gradle.properties` 的 `com.example.quotafloat`；版本改为 `1.0.0`（versionCode 1），不沿用上游 2.0 |
| `app/src/main/AndroidManifest.xml` | 上游文件修改 | 应用名 `android:label` 改为「星额浮窗」；其余（NativeActivity、横屏、图标）保持原样 |
| `build-native.ps1` | 上游文件修改 | 包名与版本号改为从 `gradle.properties` 读取，去掉硬编码 `studio.starflow.panel` / `2` / `2.0`，保证直编脚本与 Gradle 构建一致 |
| `docs/UPSTREAM.md` | 新增 | 记录基线、改动清单与上游合并方法 |

说明：

- 本阶段未改动任何 C++ 绘制代码、ImGui/OpenGL ES 管线、assets 素材与 UI 交互，主界面保持上游原样。
- `local.properties`、`build/`、`.cxx/` 等属本机/构建产物，已被 `.gitignore` 忽略，不入库。

## 后续阶段填写规则

每阶段结束时：

1. 若改动了上游文件，在本表追加一行，写明文件、改动内容与原因。
2. 我方新增文件（如 `cpp/bridge/`、`cpp/ui_state/`、Kotlin 业务层等）也追加到表内，标注「新增」即可。
3. 同步更新 `docs/CHANGELOG.md`。

## 合并上游更新

```bash
git fetch upstream --tags
git switch feature/quota-float
git merge upstream/<新的基线标签或分支>
```

合并要点：

- 冲突优先检查上表列出的上游改动文件（`app/build.gradle`、`AndroidManifest.xml`、`build-native.ps1`）。
- 上游若更新了 `cpp/imgui/`、`cpp/starflow.cpp`、`assets/`，保持「原样覆盖」原则，除非确有需要，不引入我方修改。
- 合并后重新跑 `gradle assembleDebug` 与第⑪节测试清单，通过后更新本文件「基线」表格中的标签与 commit。

## 授权说明

上游仓库目前无项目级 LICENSE，素材源于参考视频。本项目先作个人使用；公开分发/上架前需联系上游作者确认或替换素材。目录上已将上游原样文件与我方新增文件分开，便于确认授权后替换素材或整理分发。
