# 架构设计（阶段③更新）

## 1. 分层

```
┌─────────────────────────────────────────────────────────┐
│ Kotlin 业务层（阶段③已接入）                             │
│ AppContainer 手动 DI / 账号管理 / Keystore 加密 / Room /  │
│ Retrofit 网络 / 平台适配器 / 原生对话框（悬浮窗服务阶段⑤） │
└──────────────────────┬──────────────────────────────────┘
                       │ JNI 桥（JSON 状态快照 ↓ / JSON 事件数组 ↑）
┌──────────────────────┴──────────────────────────────────┐
│ C++ 原生层                                                │
│  platform/RenderCore：EGL + ImGui + OpenGL ES + 资源      │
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
    fake_ui_state.h/.cpp         阶段②临时假数据（阶段④前移除）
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

线程模型：所有 `RenderCore` 方法必须在渲染线程调用。`main.cpp` 的 NativeActivity 主循环线程即渲染线程；阶段⑤悬浮窗会为 `SurfaceView` 建立专用 GL 线程，通过 JNI 把 `Surface` 转成 `ANativeWindow*` 后交给 `RenderCore`。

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
  "accounts": [
    {
      "id": "deepseek-main",
      "platform": "DeepSeek",
      "alias": "主力 Key",
      "primaryValue": "12.34 CNY",
      "secondaryValue": "granted",
      "status": 0
    }
  ]
}
```

- `revision`：快照版本；传 0 时由原生自动递增。
- `refreshing` / `lastRefreshText`：预留给总览刷新状态显示。
- `accounts[]`：总览卡片；`status` 0=正常青绿、1=偏低琥珀、2=告警玫红、3=失效灰。
- 字段类型不符的可选字段会被忽略；根节点/数组结构非法、缺少 `id` 时整体拒绝并保留旧快照。
- `accounts` 最多 64 项；当前 UI 网格展示前 15 项（后续分页/滚动在阶段④补）。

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

### 4.4 线程模型

- 渲染线程（NativeActivity 主循环线程；阶段⑤为悬浮窗 GL 线程）只做 `RenderCore::renderFrame`，不进行 IO、不调用网络/存储。
- Kotlin 网络/存储放在协程 IO 线程，组装好不可变 JSON 后调用 `nativeSetUiState`；`UiStateStore` 用互斥锁保护 `shared_ptr` 替换，读取端每帧只在锁内拷贝一次指针。
- 渲染线程把事件写入 `EventQueue`（互斥锁）；Kotlin 在自己的线程调用 `nativePollEvents()` 取走并回到主线程处理。禁止跨线程直接改 ImGui 状态。
- 禁止在渲染线程做任何 JNI 回调进 Kotlin；事件只进队列。

## 5. 阶段③的 UI 接入现状

- 总览页（第 1 个导航页）由 `UiState.accounts` 驱动：3 列 × 5 行网格，每格显示状态点、平台名、别名、核心数字、次要信息；点击卡片发出 `account_selected`。
- 上游实际只有 4 个内容页（`page` 0..3），月牙第 5 项（action id 14）原来是缩放按钮；阶段③把它改为「账号管理」入口（只发 `account_manage_requested` 事件，不切页），阶段⑥再决定是否扩成完整账号管理页。
- 其余页面（原动效开关/滑条/配色/设置）暂时保留上游原样，仅把部分操作通过事件回调上报，作为阶段④/⑥替换前的占位。
- 阶段③已移除 `main.cpp` 的假数据注入；`UiState` 由 Kotlin `UiStatePublisher` 从 Room 读取账号后经 JNI 推送。当前总览卡片先显示平台/别名/`--`（灰度状态），额度数字与刷新状态在阶段④接入。
- 无账号时总览显示 `No accounts yet` 与引导文案；点击月牙最下方图标打开账号管理对话框。账号新增/编辑时通过 DeepSeek 适配器测活（真实 401 已验证），成功后 AES-256-GCM 加密入库。
- 字体 `flow.otf` 是上游子集字体，只包含原有 UI 用到的少数汉字；新界面若需显示任意中文别名/平台名，阶段④前需增加 CJK 回退字体（不改动/不删减上游素材，新增字体文件即可）。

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
| `data/security/` | Android Keystore AES-256-GCM（`quotafloat_credentials`），密文与 IV 分列保存；纯函数 `KeyMasking` 生成脱敏指纹 |
| `data/settings/SettingsRepository.kt` | DataStore Preferences：刷新间隔、告警开关/阈值、语言、配色 |
| `ui/AccountDialogs.kt` + `res/layout/` | 原生 `AlertDialog`：账号列表（添加/编辑/删除/启停/上移下移）+ 添加/编辑对话框（平台选择、别名、密码型 API Key；测活后保存） |

线程模型补充：`MainActivity` 主线程轮询原生事件队列并操作对话框；对话框的测活/入库通过 `runAsync` 切到 `Dispatchers.IO` 后回主线程；`UiStatePublisher` 在 IO 线程写 `UiStateStore`，渲染线程每帧只读快照。API Key 不进日志、不进 UI 明文、不进备份（`dataExtractionRules` 排除全部数据）；网络仅 HTTPS，`networkSecurityConfig` 禁止明文与用户 CA。

## 7. 已知 TODO

- 阶段④：总览/详情/历史接真实数据；补刷新按钮与刷新中状态、搜索过滤、详情页与历史曲线；把阶段③验证通过的额度快照写入 Room 并展示到卡片。
- 阶段⑤：悬浮窗服务与 GL 线程托管 `RenderCore`（JNI 创建/销毁实例），处理 `Surface` 生命周期。
- 阶段⑥：其余平台、告警、设置项与完整页面映射。
- 阶段⑦：把主机单测接入 Gradle/CI，补 JNI 往返测试与真机验收清单。
- `build-native.ps1` 已同步新目录结构，但本机为 Linux 无 PowerShell，尚未实际执行验证。
- 阶段③的账号保存（Keystore 加密 + Room 写入）因缺真实 Key 尚未在模拟器上端到端保存验证；401 测活错误链路已实测。
