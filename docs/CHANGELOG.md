# 变更记录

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
