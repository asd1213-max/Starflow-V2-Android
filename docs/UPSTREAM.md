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

阶段②（抽离渲染核心 + JNI 桥 + UiState/事件队列 + 假数据驱动总览）：

| 文件 | 类型 | 改动内容与原因 |
|---|---|---|
| `app/src/main/cpp/starflow.cpp` → `app/src/main/cpp/starflow/starflow.cpp` | 移动（`git mv`） | 上游绘制核心归入 `starflow/`，与新增代码分目录 |
| `app/src/main/cpp/starflow.h` → `app/src/main/cpp/starflow/starflow.h` | 移动（`git mv`） | 同上 |
| `app/src/main/cpp/imgui/` → `app/src/main/cpp/starflow/imgui/` | 移动（`git mv`） | 上游 ImGui 原样归入 `starflow/`，文件内容未改 |
| `app/src/main/cpp/starflow/starflow.h` | 上游文件修改 | `Draw` 增加可选 `UiState*` 与事件回调参数（默认空，保持上游行为）；新增回调类型定义 |
| `app/src/main/cpp/starflow/starflow.cpp` | 上游文件修改 | 总览页在 `ui != nullptr` 时改为账号卡片网格（`paintAccounts`）；点击卡片/切页/顶栏/设置/滑条通过事件回调上报；其余绘制代码与参数默认路径不变 |
| `app/src/main/cpp/main.cpp` | 上游文件重写 | 改为 NativeActivity 薄宿主：只处理生命周期与输入转换，渲染/EGL/ImGui/资源交给 `quota::RenderCore` |
| `app/src/main/cpp/CMakeLists.txt` | 上游文件修改 | 加入新增源文件与 `cpp/`、`starflow/` 等 include 目录；库名仍为 `starflow` |
| `build-native.ps1` | 上游文件修改 | 同步新目录结构与新增源文件；包名/版本读取 `gradle.properties`（阶段①改动） |
| `app/src/main/cpp/platform/touch_event.h` | 新增 | 平台无关触摸事件结构 |
| `app/src/main/cpp/platform/render_core.h/.cpp` | 新增 | 抽离的渲染核心：`init/resize/onTouch/renderFrame/destroy` |
| `app/src/main/cpp/ui_state/ui_state.h` | 新增 | `UiState`/`UiAccount`/`UiEvent` 等结构 |
| `app/src/main/cpp/ui_state/ui_state_store.h` | 新增 | 线程安全 UiState 快照存储 |
| `app/src/main/cpp/ui_state/event_queue.h` | 新增 | 线程安全事件队列 |
| `app/src/main/cpp/ui_state/app_state.h` | 新增 | 进程级 UiState/事件队列单例 |
| `app/src/main/cpp/ui_state/ui_state_json.h/.cpp` | 新增 | UiState/事件 JSON 解析与序列化 |
| `app/src/main/cpp/ui_state/fake_ui_state.h/.cpp` | 新增 | 阶段②临时假数据（阶段④前替换） |
| `app/src/main/cpp/bridge/jni_bridge.cpp` | 新增 | JNI 导出 `nativeSetUiState` / `nativePollEvents` |
| `tests/native/ui_state_json_test.cpp` | 新增 | 主机侧 JSON 往返/存储/队列单测 |
| `tests/native/run_native_tests.sh` | 新增 | 主机侧单测运行脚本 |
| `docs/ARCHITECTURE.md` | 新增 | 分层、RenderCore 接口、JNI 协议、线程模型、阶段②现状与 TODO |
| `docs/CHANGELOG.md` | 新增 | 阶段①/②变更记录 |

说明：

- 阶段②未改动 `starflow/imgui/` 下任何文件内容（仅随目录移动），未删减/替换 assets 素材。
- 阶段②实际只有第 1 个内容页（总览）接入了 `UiState`；上游实际是 4 个内容页 + 第 5 个导航项为缩放按钮，与需求文档的 5 页面假设不同，剩余映射留到阶段④/⑥并在 `docs/ARCHITECTURE.md` 记录。

阶段③（Kotlin 业务层 + DeepSeek 适配器 + 账号管理对话框）：

| 文件 | 类型 | 改动内容与原因 |
|---|---|---|
| `build.gradle` | 上游文件修改 | 声明 Kotlin 2.2.21、serialization、KSP 2.2.21-2.0.5 插件版本 |
| `gradle.properties` | 上游文件修改 | 增加 `android.useAndroidX=true`、`kotlin.code.style=official` |
| `app/build.gradle` | 上游文件修改 | 应用 Kotlin/KSP 插件，Java 17，添加 Room/DataStore/协程/serialization/Retrofit/OkHttp 依赖与测试依赖，配置 `room.schemaLocation` |
| `app/src/main/AndroidManifest.xml` | 上游文件修改 | 添加 `INTERNET`；`application` 改为 `.QuotaApp`，移除 `hasCode=false`，加 `networkSecurityConfig`/`dataExtractionRules`/`usesCleartextTraffic=false`；Activity 改为 `.MainActivity`（NativeActivity 子类），保留 `lib_name=starflow`、横屏与 configChanges |
| `app/src/main/cpp/main.cpp` | 上游文件修改 | 移除阶段②假数据 seed 调用与头文件引用；状态改由 Kotlin 推送 |
| `app/src/main/cpp/starflow/starflow.cpp` | 上游文件修改 | 月牙第 5 项不再切换缩放，改为发 `account_manage_requested` 事件；总览空状态文案与引导 |
| `app/src/main/cpp/ui_state/ui_state.h` | 上游文件修改 | 新增事件枚举 `AccountManageRequested = 13` |
| `app/src/main/cpp/ui_state/ui_state_json.cpp` | 上游文件修改 | 事件名映射新增 `account_manage_requested` |
| `app/src/main/java/com/example/quotafloat/**` | 新增 | Kotlin 业务层：`QuotaApp`、`MainActivity`、`di/AppContainer`、`bridge/NativeBridge`/`UiStatePublisher`、`data/model`、`data/security`、`data/network`、`data/provider`（契约/注册表/DeepSeek）、`data/db`、`data/settings`、`ui/AccountDialogs` |
| `app/src/main/res/layout/*.xml`、`res/xml/*.xml` | 新增 | 账号编辑器/管理器/行布局；网络安全配置与数据提取排除规则 |
| `app/src/test/**` | 新增 | DeepSeek 解析单测（成功/401/429/畸形/不可用/测活复用）、KeyMasking 单测、脱敏 fixtures |
| `app/schemas/.../1.json` | 新增 | Room schema 导出并入库（后续变更需 Migration） |
| `docs/ARCHITECTURE.md`、`docs/CHANGELOG.md` | 更新 | 阶段③架构/协议/线程模型与变更记录 |

说明：

- 阶段③未改动 `starflow/imgui/` 与 assets 素材；`app/src/main/cpp/ui_state/fake_ui_state.*` 保留供原生单测使用，但应用启动不再注入。
- `build-native.ps1` 未纳入 Kotlin 构建（Kotlin 业务层通过 Gradle 构建）。

阶段④（总览/详情/历史接真实数据）：

| 文件 | 类型 | 改动内容与原因 |
|---|---|---|
| `app/src/main/java/.../data/db/QuotaRepository.kt` | 新增 | 刷新编排、快照/历史落库、最近错误与历史查询 |
| `app/src/main/java/.../data/db/Daos.kt` | 修改 | 新增 `usage_records` 区间查询 `since()` |
| `app/src/main/java/.../bridge/UiStatePublisher.kt` | 修改 | 生成总览/详情/历史 UiState；`refresh/select/setHistoryRange` |
| `app/src/main/java/.../MainActivity.kt` | 修改 | 消费刷新/选账号/打开控制台/历史区间事件；打开外部控制台（仅 https）；悬停自动刷新 |
| `app/src/main/java/.../ui/AccountDialogs.kt` | 修改 | 保存账号/新 Key 后立即刷新一次额度 |
| `app/src/main/java/.../di/AppContainer.kt` | 修改 | 组装 `QuotaRepository` 并注入发布器 |
| `app/src/main/cpp/ui_state/ui_state.h` | 修改 | 新增 `UiDetail/UiHistory` 结构与事件 `OpenConsoleRequested/HistoryRangeChanged` |
| `app/src/main/cpp/ui_state/ui_state_json.cpp` | 修改 | 解析/序列化 detail/history 与新事件名 |
| `app/src/main/cpp/platform/render_core.cpp` | 修改 | 合并思源黑体 CJK 回退字体（仅覆盖常用简体字） |
| `app/src/main/cpp/starflow/starflow.cpp` | 修改 | 新增详情页/历史页绘制、顶栏刷新图标、7D/30D 与控制台按钮命中、事件上报；总览显示最后刷新/刷新中 |
| `app/src/main/assets/SourceHanSansCN-Regular.otf`、`OFL-SourceHanSans.txt` | 新增 | CJK 回退字体与 OFL-1.1 许可证（未删改上游素材） |
| `tests/native/ui_state_json_test.cpp` | 修改 | 补充详情/历史/新事件往返断言 |
| `docs/ARCHITECTURE.md`、`docs/CHANGELOG.md` | 更新 | 阶段④协议、UI 与变更记录 |

说明：

- 阶段④新增开源字体素材属于“新增”而非替换，上游 `flow.otf` 及其余素材保持原样。
- 阶段④界面验证使用调试库中的未加密测试数据（测试账号/快照/历史点），真实 Key 端到端仍未验证。

阶段⑤（中文常规主界面 + 悬浮窗服务）：

| 文件 | 类型 | 改动内容与原因 |
|---|---|---|
| `app/src/main/AndroidManifest.xml` | 修改 | 新增 `SYSTEM_ALERT_WINDOW`/`FOREGROUND_SERVICE`/`FOREGROUND_SERVICE_SPECIAL_USE`/`POST_NOTIFICATIONS`；`MainActivity` 改为普通 Activity（去掉 NativeActivity 元数据/横屏/全屏主题，应用主题改为 `Theme.Material.NoActionBar`）；注册 `OverlayService`（`foregroundServiceType="specialUse"`） |
| `app/src/main/java/.../MainActivity.kt` | 重写 | 标准 Activity 中文主界面（刷新、添加/管理账号、悬浮窗开关、账号卡片、详情/历史对话框、edge-to-edge insets） |
| `app/src/main/java/.../ui/AccountDialogs.kt` | 修改 | 暴露 `showAddAccount()` 供主界面“添加账号”按钮调用 |
| `app/src/main/cpp/starflow/starflow.h` | 修改 | `Options.english` 默认改为 `false`（默认中文） |
| `app/src/main/cpp/platform/render_core.h/.cpp` | 修改 | 新增 `setTransparentBackground(bool)`：透明清屏且不绘制全屏壁纸，供悬浮窗使用 |
| `app/src/main/cpp/bridge/jni_bridge.cpp` | 修改 | 新增 `NativeOverlay` JNI 导出（init/resize/touch/render/destroy） |
| `app/src/main/java/.../overlay/OverlayService.kt`、`OverlayRenderThread.kt` | 新增 | 悬浮球/展开面板前台服务与专用 GL 渲染线程 |
| `app/src/main/java/.../bridge/NativeOverlay.kt` | 新增 | 悬浮窗 JNI 桥 |
| `app/src/main/java/.../data/DashboardMath.kt` | 新增 | 主界面状态/余额/历史统计共用计算 |
| `app/src/main/java/.../ui/HistoryDialog.kt`、`LineChartView.kt` | 新增 | 主界面历史对话框与自绘折线图 |
| `app/src/main/res/layout/activity_main.xml`、`item_quota_card.xml`、`dialog_account_detail.xml`、`dialog_history.xml`、`res/drawable/bg_app.xml`、`bg_card.xml` | 新增 | 中文主界面/卡片/详情/历史布局与背景 |
| `docs/ARCHITECTURE.md`、`docs/CHANGELOG.md` | 更新 | 阶段⑤架构与变更记录 |

说明：

- 阶段⑤起启动入口为常规 Kotlin `MainActivity`；上游 `main.cpp` 的 NativeActivity 代码仍保留并可编译，但不再在 Manifest 中注册/启动，星流面板仅由悬浮窗 `SurfaceView` 渲染（避免两个 ImGui 上下文冲突）。
- 悬浮窗使用上游星流 UI 与新增的中文文案/思源黑体回退字体；上游素材未删改。

成品轮（全屏横屏浮窗 + 剩余功能）：

| 文件 | 类型 | 改动内容与原因 |
|---|---|---|
| `app/src/main/cpp/starflow/starflow.h` | 修改 | `State` 新增设置页本地字段、`tab[5]`（五页导航） |
| `app/src/main/cpp/starflow/starflow.cpp` | 修改 | 五页导航（第 5 页账号管理）、设置页/账号页/历史告警阈值绘制、设置事件上报、收起动画状态字段复用；沿用上游绘制核心与素材 |
| `app/src/main/cpp/ui_state/ui_state.h` | 修改 | 新增 `UiSettings`、`AccountAddRequested` |
| `app/src/main/cpp/ui_state/ui_state_json.cpp` | 修改 | 解析/序列化 settings、新增事件名 |
| `app/src/main/cpp/platform/render_core.h/.cpp` | 修改 | 新增 `setPanelClosed`/`panelFoldDone`（收起动画由原生驱动） |
| `app/src/main/cpp/bridge/jni_bridge.cpp` | 修改 | NativeOverlay 新增 `nativeSetClosed`/`nativeFoldDone`；全屏模式不启用透明背景 |
| `app/src/main/java/.../overlay/OverlayService.kt`、`OverlayStateMachine.kt`、`OverlayPanelView.kt`、`OverlayRenderThread.kt` | 新增/修改 | 四态状态机、全屏横屏窗口、返回键拦截、悬浮球位置记忆、锁屏收起、设置应用、事件消费、定期刷新 |
| `app/src/main/java/.../data/provider/{zhipu,moonshot,siliconflow,openrouter}/**`、`ProviderCommon.kt`、`di/AppContainer.kt` | 新增/修改 | 其余平台适配器与注册表接入 |
| `app/src/main/java/.../data/{DashboardMath,QuotaAlerts}.kt`、`work/RefreshWorker.kt`、`receiver/BootReceiver.kt`、`GuideActivity.kt` | 新增 | 共享展示计算、低额度告警、WorkManager 兜底、开机自启、首次引导 |
| `app/src/main/java/.../MainActivity.kt`、`ui/AccountDialogs.kt`、`ui/HistoryDialog.kt`、`ui/LineChartView.kt`、`data/settings/SettingsRepository.kt`、`bridge/UiStatePublisher.kt` | 修改/新增 | 中文主界面、账号/历史对话框、设置项与推送、全屏刷新返回结果 |
| `app/src/main/res/layout/*.xml`、`res/drawable/*.xml` | 新增 | 主界面/账号卡片/详情/历史/引导页布局与背景 |
| `build.gradle`、`gradle.properties`、`app/build.gradle`、`gradlew*`、`gradle/wrapper/*`、`keystore.properties.example`、`app/proguard-rules.pro`、`.gitignore` | 修改/新增 | Kotlin/KSP/WorkManager 依赖、Release 签名模板、Gradle Wrapper、混淆保留规则 |
| `app/src/test/java/.../ProviderAdaptersTest.kt`、`fixtures/{zhipu,moonshot,siliconflow,openrouter}/**` | 新增 | 其余平台脱敏 fixtures 与成功/401/429/畸形单测 |
| `README.md`、`docs/PROVIDER_GUIDE.md`、`docs/ARCHITECTURE.md`、`docs/CHANGELOG.md` | 更新/新增 | 成品文档 |

说明：

- 成品轮仍复用上游 Starflow 绘制核心与素材，未替换 UI 框架；新增的文件多为业务层/原生窗口集成。
- 全屏横屏当前采用首选方案（WindowManager overlay + `screenOrientation`），尚未在 ColorOS 真机完成横屏覆盖验证；如系统忽略该参数，需要切换为透明 Activity 备选方案。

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
