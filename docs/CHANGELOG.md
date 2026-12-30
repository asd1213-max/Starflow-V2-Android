# 变更记录

## 成品轮（2026-12-30）

- **全屏横屏浮窗**：`OverlayStateMachine`（BALL/EXPANDING/FULL_PANEL/COLLAPSING）+ `OverlayService` 全屏 `TYPE_APPLICATION_OVERLAY` 窗口（`screenOrientation=LANDSCAPE`、`FLAG_LAYOUT_IN_SCREEN|NO_LIMITS`、挖孔模式、沉浸系统栏、返回键/手势收起、原生 fold 动画收起）；悬浮球支持拖动/贴边/位置记忆/长按菜单；静止仅悬浮球、零渲染；锁屏自动收起；通知栏“恢复悬浮球/关闭悬浮窗”。
- **五页全部落位**：总览/详情/历史与告警阈值/刷新与浮窗设置（刷新间隔、透明度、开机自启、防截屏、开场动画、低额度提醒）/账号管理列表与添加编辑入口。
- **平台适配器补齐**：智谱 GLM Coding Plan（原始 Key、非官方标注、5h/周 Prompt 池与 MCP 月额度、重置时间）、Moonshot/Kimi、硅基流动、OpenRouter；全部配脱敏 fixtures 与单测（成功/401/429/畸形）。
- **刷新与告警**：前台服务定时刷新 + 失败指数退避；WorkManager 周期兜底（15 分钟、失败重试）；低额度系统通知（每账号阈值 + 30 分钟冷却）；开机自启接收器。
- **引导页**：首次启动权限引导（悬浮窗/通知/ColorOS 保活步骤与状态）。
- **工程化**：Gradle Wrapper（腾讯镜像分发）、Release 签名模板、`assembleRelease` 验证通过、README/PROVIDER_GUIDE/架构/上游清单更新。
- 界面默认中文；修复 targetSdk 35 状态栏遮挡。

## 阶段⑤（2026-12-30）

- 主界面改为常规中文安卓界面（标准 `Activity` + 卡片列表/工具栏/详情与历史对话框），不再以全屏星流面板作为启动页；默认语言改为中文（`Options.english=false`）。
- 新增悬浮窗前台服务 `OverlayService` + GL 线程 `OverlayRenderThread` + JNI `NativeOverlay`：星章悬浮球（拖动/贴边/长按菜单）、点击展开透明背景星流面板（SurfaceView + `RenderCore::setTransparentBackground`）、常驻通知、悬浮窗权限引导、Android 14+ `specialUse` 前台服务声明。
- 悬浮窗事件由服务消费（刷新/选账号/历史区间/打开控制台/收起/跳转主界面）；主界面与悬浮窗共用 UiState 与事件队列。
- 新增 `DashboardMath`、`HistoryDialog`、`LineChartView` 与主界面布局/卡片/详情/历史布局；修复 targetSdk 35 edge-to-edge 状态栏遮挡。
- 已验证：`assembleDebug`/单元测试通过；模拟器中文主界面、详情/历史对话框、悬浮球显示、点击展开透明星流面板正常。

## 阶段④（2026-12-30）

- 新增 `QuotaRepository`：刷新单个/全部启用账号，成功快照（JSON payload）与历史使用记录写入 Room，失败记录最近错误；新增 `usage_records` 区间查询。
- `UiStatePublisher` 扩展：生成总览真实余额/状态点/最后刷新时间、选中账号详情（余额/赠金/充值、窗口、来源、错误）、历史（点列、日均消耗、预计可用天数）；`refresh/select/setHistoryRange` 状态流。
- `MainActivity` 消费 `account_selected / refresh_requested / open_console_requested / history_range_changed`，悬停自动刷新（超过刷新间隔时）；对话框保存后立即刷新新账号额度。
- C++：顶栏新增刷新图标；总览显示最后刷新/刷新中与真实余额；新增详情页与历史页（DrawList 折线 + 渐变填充、7D/30D 切换、数据不足提示）；扩展 UiState JSON 解析/序列化与事件枚举。
- 新增思源黑体 CJK 回退字体（OFL 许可入库），修复中文别名与新文案缺字；`ui_state_json_test` 补充详情/历史/新事件往返测试。
- 验证：原生单测与 Kotlin 单测通过；`gradle assembleDebug` 通过；模拟器用测试数据库验证总览/详情/历史页显示，刷新按钮事件与 7D/30D 切换事件日志正常。

## 阶段③（2026-12-30）

- 接入 Kotlin 业务层：Gradle Kotlin/KSP/serialization 插件、Room + DataStore + Retrofit/OkHttp + kotlinx.serialization；手动 DI（`AppContainer`）。
- 新增领域模型与统一错误分类 `QuotaError`；Android Keystore AES-256-GCM 凭据加密与 `KeyMasking` 脱敏指纹。
- 实现 `QuotaProvider` 契约/注册表与 DeepSeek 适配器（官方 `GET /user/balance`）；配脱敏 JSON fixture 的解析单元测试（成功/401/429/畸形响应/不可用）。
- Room 建表 `accounts`/`quota_snapshots`/`usage_records`，schema 导出到 `app/schemas/` 并入库。
- 新增 `NativeActivity` 子类 `MainActivity`、`QuotaApp`、`NativeBridge`、`UiStatePublisher`：Kotlin 轮询原生事件队列，把 Room 账号状态推给原生总览；移除原生假数据 seed。
- 月牙第 5 个导航项改为「账号管理」入口（发出 `account_manage_requested`），新增原生账号管理/添加/编辑对话框，DeepSeek 测活失败展示中文错误。
- 已验证：Kotlin 单测 9 项通过（DeepSeek 6 + KeyMasking 3）；`gradle assembleDebug` 通过；模拟器 401 测活链路与对话框流程正常。

## 阶段②（2026-12-30）

- 抽离平台无关渲染核心 `quota::RenderCore`（`init/resize/onTouch/renderFrame/destroy`），NativeActivity 主界面改为薄宿主，为悬浮窗 SurfaceView 复用做准备。
- 将上游 C++ 绘制核心与 ImGui 移入 `cpp/starflow/`，新增代码分入 `platform/`、`ui_state/`、`bridge/`。
- 新增线程安全 `UiStateStore`、`EventQueue` 与 JSON 编解码；新增 JNI 桥 `nativeSetUiState` / `nativePollEvents`。
- 总览页接入 `UiState`：显示假数据账号卡片（平台/别名/核心数字/状态点），点击上报 `account_selected`。
- 新增主机侧单测 `tests/native/ui_state_json_test.cpp` 与架构文档 `docs/ARCHITECTURE.md`。
- 已验证：主机单测通过；`gradle assembleDebug` 通过；模拟器安装运行，假数据总览页显示正常，点击账号事件经事件队列到达调试日志。

## 阶段①（2026-12-30）

- fork 上游 `Starflow-V2-Android` v2.0（commit `1ec9312`），建立 `feature/quota-float` 分支，`upstream` 指向原仓库。
- 集中配置应用标识：包名 `com.example.quotafloat`、应用名「星额浮窗」、版本 `1.0.0`（versionCode 1）。
- 新增 `docs/UPSTREAM.md` 记录基线与改动清单。
- 原版主界面构建与模拟器运行验证通过。
