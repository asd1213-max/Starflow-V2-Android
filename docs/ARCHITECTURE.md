# 架构设计（阶段⑤更新）

## 1. 分层

```
┌─────────────────────────────────────────────────────────┐
│ Kotlin 业务层（阶段③已接入，阶段⑤含悬浮窗服务）           │
│ AppContainer 手动 DI / 账号管理 / Keystore 加密 / Room /  │
│ Retrofit 网络 / 平台适配器 / 中文主界面 / 悬浮窗前台服务   │
└──────────────────────┬──────────────────────────────────┘
                       │ JNI 桥（JSON 状态快照 ↓ / JSON 事件数组 ↑）
┌──────────────────────┴──────────────────────────────────┐
│ C++ 原生层                                                │
│  platform/RenderCore：EGL + ImGui + OpenGL ES + 资源      │
│  （主界面不再用 NativeActivity，只由悬浮窗 SurfaceView 驱动）│
│  starflow/：上游绘制核心（starflow.cpp + imgui）           │
│  ui_state/：UiState、线程安全快照存储、事件队列、JSON 编解码 │
│  bridge/：JNI 导出函数                                     │
└─────────────────────────────────────────────────────────┘
```

约束：

- 绘制核心不碰网络/存储/账号业务；只读不可变 `UiState` 快照、只负责画。
- 业务逻辑不写进 C++；原生层只产出事件，由 Kotlin 消费处理。
- 新增代码与上游文件分目录（`starflow/` 为上游原样+最小改动，其余为我方新增）。

## 2. 目录结构

```
app/src/main/cpp/
  CMakeLists.txt
  main.cpp                       NativeActivity 薄宿主（生命周期/输入转换）
  platform/
    touch_event.h                平台无关触摸事件
    render_core.h/.cpp           渲染核心：init/resize/onTouch/renderFrame/destroy
  starflow/                      上游绘制核心
    starflow.h/.cpp              绘制/动画/交互（最小改动：总览页接 UiState + 事件回调）
    imgui/                       上游 ImGui 原样
  ui_state/
    ui_state.h                   UiState / UiAccount / UiEvent 定义
    ui_state_store.h             线程安全快照存储
    event_queue.h                线程安全事件队列（容量 256，溢出丢最旧）
    app_state.h                  进程级单例（UiStateStore + EventQueue）
    ui_state_json.h/.cpp         JSON 解析/序列化
    fake_ui_state.h/.cpp         阶段②假数据（应用启动已不再注入，仅供原生单测）
  bridge/
    jni_bridge.cpp               JNI 导出（nativeSetUiState / nativePollEvents）
tests/native/
  ui_state_json_test.cpp         主机侧 JSON/存储/队列单测
  run_native_tests.sh
```

## 3. 渲染核心 RenderCore

接口（`platform/render_core.h`）：

```cpp
bool init(ANativeWindow* window, AAssetManager* assets);
void resize(int width, int height);
void onTouch(const TouchEvent& event);
bool renderFrame(float dt);
void destroy();
```

- `init`：创建 EGL Display/Context/Surface、ImGui 上下文与 Android/OpenGL3 后端，加载 `flow.otf`、`sky.rgba`、`backdrop.rgb`、`current.bin`，设置纹理与 `Resources`；与上游 `App::init` 等价。
- `resize`：保存逻辑画布宽高（ImGui `DisplaySize`、`glViewport` 使用）；悬浮窗宿主改变窗口尺寸时调用。
- `onTouch`：把平台触摸事件翻译成 ImGui 鼠标事件；只接受主指针，`Cancel` 会清理按下状态与指针位置。
- `renderFrame`：每帧读取最新 `UiState` 快照调用 `starflow::Draw`，再走 OpenGL ES 3 渲染与 `eglSwapBuffers`。
- `destroy`：按原 `App::release` 顺序清理 ImGui/纹理/EGL。

线程模型：所有 `RenderCore` 方法必须在渲染线程调用。阶段⑤起 `main.cpp` 的 NativeActivity 不再作为启动入口（保留上游代码/构建），正常主界面由 Kotlin `MainActivity` 实现；悬浮窗 `OverlayService` 为 `SurfaceView` 建立专用 GL 线程 `OverlayRenderThread`，通过 JNI（`NativeOverlay.nativeInit(surface, assets)`）把 `Surface` 转成 `ANativeWindow*` 后交给 `RenderCore`，并调用 `setTransparentBackground(true)` 隐藏整屏壁纸、只画星流面板。

NativeActivity 宿主（`main.cpp`）仅负责：

- `APP_CMD_INIT_WINDOW` → `renderer.init(window, assetManager)` + `resize(窗口宽高)`；
- `APP_CMD_TERM_WINDOW` → `renderer.destroy()`；
- 焦点/前台变化 → 维护 `running()`，失焦/暂停时调用 `onTouch(Cancel)`；
- `APP_CMD_WINDOW_RESIZED` / `APP_CMD_CONTENT_RECT_CHANGED` → `resize`；
- 触摸事件转换为主指针的 `TouchEvent`，渲染失败时按上游行为重建或退出。

与原 `main.cpp` 的差异：不再直接持有 EGL/ImGui/资源；不再把键盘事件透传给 ImGui（面板当前没有系统键盘输入，文本输入走 Kotlin 原生对话框），BACK 键不消费。

## 4. 状态与事件

### 4.1 UiState JSON（Kotlin → 原生）

选择 JSON 而不是 JNI 结构体：字段会随阶段④-⑥持续增加，JSON 便于 kotlinx.serialization 扩展与单测，解析只在状态变化时发生一次，渲染线程每帧仅拷贝 `shared_ptr` 快照。

```json
{
  "revision": 3,
  "refreshing": false,
  "lastRefreshText": "21:30",
  "selectedAccountId": "deepseek-main",
  "accounts": [
    {
      "id": "deepseek-main",
      "platform": "DeepSeek",
      "alias": "主力 Key",
      "primaryValue": "12.34 CNY",
      "secondaryValue": "granted",
      "status": 0
    }
  ],
  "detail": {
    "accountId": "deepseek-main",
    "platform": "DeepSeek",
    "alias": "主力 Key",
    "status": 0,
    "consoleUrl": "https://platform.deepseek.com/",
    "sourceNote": "DeepSeek 官方接口 GET /user/balance",
    "lastRefreshText": "21:30",
    "errorText": "",
    "balances": [
      {"currency": "CNY", "total": "110.00", "granted": "10.00", "toppedUp": "100.00"}
    ],
    "windows": []
  },
  "history": {
    "accountId": "deepseek-main",
    "rangeDays": 7,
    "currency": "CNY",
    "points": [{"t": 1700000000000, "v": 110.25}],
    "averagePerDay": 9.75,
    "estimatedDaysRemaining": 10.31
  }
}
```

- `revision`：快照版本；传 0 时由原生自动递增。
- `refreshing` / `lastRefreshText`：刷新状态与最近成功刷新时间（HH:mm）。
- `selectedAccountId` / `detail` / `history`：当前选中账号的详情页与历史页数据；`detail`/`history` 可为 `null`。
- `history.averagePerDay` / `estimatedDaysRemaining` 为 `null` 表示数据不足（跨度不足 1 天或点数不足），原生显示“数据不足”提示，不瞎算。
- `accounts[]`：总览卡片；`status` 0=正常青绿、1=偏低琥珀、2=告警玫红、3=失效灰。
- 字段类型不符的可选字段会被忽略；根节点/数组结构非法、缺少 `id` 时整体拒绝并保留旧快照。
- `accounts` 最多 64 项；当前 UI 网格展示前 15 项（分页/滚动留待后续）。

### 4.2 JNI 桥（`bridge/jni_bridge.cpp`）

Kotlin 侧对应类（`bridge/NativeBridge.kt`，阶段③已创建）：

```kotlin
package com.example.quotafloat.bridge

object NativeBridge {
    init { System.loadLibrary("starflow") }
    external fun nativeSetUiState(json: String): Boolean
    external fun nativePollEvents(): String
}
```

- `nativeSetUiState(json)`：解析并替换快照，失败返回 false。
- `nativePollEvents()`：一次性取出事件队列并序列化为 JSON 数组（空队列返回 `[]`）。
- 导出符号：`Java_com_example_quotafloat_bridge_NativeBridge_nativeSetUiState` / `..._nativePollEvents`。
- 阶段⑤新增悬浮窗桥 `bridge/NativeOverlay.kt`：`nativeInit(surface, assets)` 返回句柄；`nativeResize/nativeTouch/nativeRender/nativeDestroy` 均在悬浮窗 GL 线程调用；`nativeRender` 返回 1 正常 / 0 需重建 / -1 已销毁。

### 4.3 事件数组（原生 → Kotlin）

```json
[{"type":"account_selected","target":"deepseek-main","value":0,"text":""}]
```

稳定事件名：

| type | 说明 |
|---|---|
| `page_changed` | 切页，`value` = 页号，`target` = 页号字符串 |
| `account_selected` | 点击总览账号卡片，`target` = account.id，`value` = 展示索引 |
| `refresh_requested` | 刷新（预留给手动刷新按钮） |
| `toggle_changed` | 设置开关，`target` = 控件名，`value` = 0/1 |
| `slider_changed` | 滑条释放，`target` = 索引，`value` = 新值 |
| `palette_changed` | 配色切换，`value` = 配色索引 |
| `language_changed` | 中英文切换，`value` = 0/1 |
| `reset_requested` | 恢复默认 |
| `panel_centered` | 面板位置复位 |
| `overlay_hide_requested` | 收起/隐藏浮窗，`value` = 是否收起 |
| `search_requested` / `close_requested` / `settings_changed` | 预留 |
| `account_manage_requested` | 点击月牙第 5 个导航项，请求打开原生账号管理对话框 |
| `refresh_requested` | 点击顶栏刷新按钮；`target` 为空=刷新全部启用账号，非空=刷新该账号 |
| `open_console_requested` | 详情页点击“打开控制台”，`target` = 官方控制台 URL（仅允许 https） |
| `history_range_changed` | 历史页切换 7D/30D，`value` = 7 或 30 |

### 4.4 线程模型

- 渲染线程（NativeActivity 主循环线程；阶段⑤为悬浮窗 GL 线程）只做 `RenderCore::renderFrame`，不进行 IO、不调用网络/存储。
- Kotlin 网络/存储放在协程 IO 线程，组装好不可变 JSON 后调用 `nativeSetUiState`；`UiStateStore` 用互斥锁保护 `shared_ptr` 替换，读取端每帧只在锁内拷贝一次指针。
- 渲染线程把事件写入 `EventQueue`（互斥锁）；Kotlin 在自己的线程调用 `nativePollEvents()` 取走并回到主线程处理。禁止跨线程直接改 ImGui 状态。
- 禁止在渲染线程做任何 JNI 回调进 Kotlin；事件只进队列。

## 5. 阶段⑤的 UI 现状

- **常规主界面**（`MainActivity : Activity`）：中文深色卡片列表，显示平台/别名/状态点/余额/最近刷新；顶栏刷新；按钮“添加账号 / 账号管理 / 显示悬浮窗”；卡片含“详情 / 历史 / 刷新”；详情对话框显示余额、赠金/充值、额度窗口、错误、数据来源、控制台外链；历史对话框显示自绘曲线 + 7/30 天切换 + 日均消耗/预计可用天数。默认中文（`Options.english=false`），保留顶栏中英文切换（影响悬浮面板）。
- **悬浮窗**（`OverlayService` 前台服务）：`TYPE_APPLICATION_OVERLAY` 星章悬浮球（可拖动、贴边吸附、长按菜单：锁定位置/隐藏 10 分钟/关闭浮窗）；点击悬浮球展开/收起缩小版星流面板（`SurfaceView` + 专用 GL 线程 + 透明背景，面板沿用上游星流 UI 与五个导航行为）；事件队列由服务消费（刷新/选账号/历史区间/打开控制台/收起面板/账号管理跳转主界面）。权限未授予时主界面跳转系统设置，不崩溃；Android 14+ 声明 `foregroundServiceType="specialUse"`，常驻低优先级通知带“关闭悬浮窗”动作。
- 星流面板在悬浮窗中仍为总览/详情/历史页（阶段④绘制代码复用），设置页暂时保留上游原样（阶段⑥替换）。
- `UiState` 由 Kotlin `UiStatePublisher` 从 Room 的账号、快照、历史组装后经 JNI 推送；主界面与悬浮窗共用同一份状态与事件队列。
- 阶段④起：总览显示真实余额/剩余% 与状态点、最后刷新时间；顶栏新增刷新按钮（总览刷新全部启用账号，详情/历史页刷新当前账号）；点击卡片进入平台详情页（余额/赠金/充值、额度窗口、数据来源、最近刷新、错误信息、“打开控制台”）；第 3 个内容页为历史页（7/30 天曲线，DrawList 自绘折线+渐变填充，日均消耗/预计可用天数，数据不足明确提示）。
- 字体：上游 `flow.otf` 为子集字体；阶段④新增 `assets/SourceHanSansCN-Regular.otf`（思源黑体，OFL-1.1，许可证 `assets/OFL-SourceHanSans.txt`）以 MergeMode 合并为 CJK 回退字体，解决中文别名与新文案缺字；原字体/素材未删改。

## 6. Kotlin 业务层（阶段③）

包名 `com.example.quotafloat`，目录 `app/src/main/java/com/example/quotafloat/`：

| 目录/文件 | 职责 |
|---|---|
| `QuotaApp.kt` / `di/AppContainer.kt` | Application 与手动 DI 容器（选择手动 DI：依赖线性、避免 Hilt 注解处理与构建开销）；`QuotaApp.onCreate` 初始化 Room、仓库、注册表、发布器 |
| `MainActivity.kt` | 继承 `android.app.NativeActivity`，保留原生渲染；100ms 轮询 `NativeBridge.nativePollEvents()` 消费事件；提供 `runAsync` 给对话框做 IO |
| `bridge/NativeBridge.kt` | `System.loadLibrary("starflow")`；`nativeSetUiState` / `nativePollEvents` 与 C++ 符号一致 |
| `bridge/UiStatePublisher.kt` | 从 Room 读取账号生成 UiState JSON 推送原生（阶段④补额度快照） |
| `data/model/` | `ProviderDefinition`、`Account`、`Credential`、`AccountInfo`、`Balance`、`QuotaWindow`、`UsageRecord`、`QuotaSnapshot`、`AppSettings`、密封类 `QuotaError`（每种带中文提示与建议） |
| `data/provider/QuotaProvider.kt` | 适配器契约 + `ProviderRegistry`；UI/JNI 层不出现 `when(providerId)`；HTTP 错误统一映射 |
| `data/provider/deepseek/DeepSeekProvider.kt` | DeepSeek 官方 `GET https://api.deepseek.com/user/balance`（Bearer），解析 `is_available` + `balance_infos[]`；已核对官方文档 |
| `data/network/NetworkClient.kt` | OkHttp/Retrofit + kotlinx.serialization 工厂（超时 15/20s，不做请求日志以免泄露 Key） |
| `data/db/` | Room 三张表：`accounts`、`quota_snapshots`、`usage_records`；`AccountRepository` 封装加密与排序；schema 导出到 `app/schemas/` 并入库 |
| `data/db/QuotaRepository.kt` | 阶段④新增：刷新单个/全部账号，成功快照与历史点写 Room，记录最近错误；提供最新快照与区间历史查询 |
| `data/security/` | Android Keystore AES-256-GCM（`quotafloat_credentials`），密文与 IV 分列保存；纯函数 `KeyMasking` 生成脱敏指纹 |
| `data/settings/SettingsRepository.kt` | DataStore Preferences：刷新间隔、告警开关/阈值、语言、配色 |
| `ui/AccountDialogs.kt` + `res/layout/` | 原生 `AlertDialog`：账号列表（添加/编辑/删除/启停/上移下移）+ 添加/编辑对话框（平台选择、别名、密码型 API Key；测活后保存） |
| `ui/HistoryDialog.kt`、`ui/LineChartView.kt` | 主界面历史对话框：自绘折线 + 渐变填充、7/30 天切换、日均/预计天数 |
| `overlay/OverlayService.kt`、`overlay/OverlayRenderThread.kt` | 悬浮窗前台服务（悬浮球、拖动吸附、长按菜单、SurfaceView 面板、通知、事件消费）与 GL 渲染线程 |
| `bridge/NativeOverlay.kt` | 悬浮窗 JNI 桥（init/resize/touch/render/destroy） |
| `data/DashboardMath.kt` | 主界面/对话框共用的状态、余额文本、时间与历史统计计算 |

线程模型补充：主界面 `MainActivity` 用标准 Activity 更新 UI，对话框的测活/入库通过 `runAsync` 切到 `Dispatchers.IO` 后回主线程；悬浮窗服务在主线程轮询/消费原生事件，渲染只在 `OverlayRenderThread`；`UiStatePublisher` 写 `UiStateStore`，渲染线程每帧只读快照。API Key 不进日志、不进 UI 明文、不进备份（`dataExtractionRules` 排除全部数据）；网络仅 HTTPS，`networkSecurityConfig` 禁止明文与用户 CA。

阶段④刷新链路：原生点击操作 → `EventQueue` → `MainActivity` 消费 → `UiStatePublisher.refresh(target)`（先推 refreshing=true 快照，`Dispatchers.IO` 下调用适配器，成功后写 `quota_snapshots`/`usage_records`，再推最终快照）。`MainActivity.onResume` 会在账号数据超过 `settings.refreshIntervalMinutes`（默认 5 分钟）时自动刷新一次；真正的后台/前台定时刷新与 WorkManager 兜底留待阶段⑤。

## 7. 已知 TODO

- 阶段④已完成：总览/详情/历史接真实数据、刷新按钮与刷新中状态、快照/历史落库、详情页与历史曲线；搜索过滤留待后续。
- 阶段⑤已完成：悬浮窗悬浮球/前台服务/权限引导/展开面板（透明星流面板 + GL 线程）与中文常规主界面。
- 阶段⑥：其余平台、告警、设置项与完整页面映射。
- 阶段⑦：把主机单测接入 Gradle/CI，补 JNI 往返测试与真机验收清单。
- `build-native.ps1` 已同步新目录结构，但本机为 Linux 无 PowerShell，尚未实际执行验证。
- 阶段③/④的真实 Key 端到端（Keystore 保存 + 刷新成功）尚未用真实账号验证；401 测活错误链路已实测，阶段④的详情/历史界面用未加密测试数据验证。
- 悬浮窗面板尺寸当前按主屏宽度 94% 计算（竖屏约 1015x507px）；悬浮球坐标使用 `displayMetrics`，在部分异形屏/分屏下可能需要改用窗口度量。长按菜单在部分系统上可能受悬浮窗对话框限制，已加异常保护。
