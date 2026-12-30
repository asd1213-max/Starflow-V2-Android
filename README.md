# 星额浮窗

在安卓手机上查看各大 AI 平台余额/额度的中文工具。主界面是常规中文卡片界面；需要时开启悬浮窗，屏幕边缘出现星章悬浮球，点击后展开为**全屏横屏**的 Starflow 星流面板，覆盖在任意应用之上，收起后回到原应用。

## 功能

- **常规中文主界面**：账号卡片列表（平台、别名、余额/剩余%、状态点、最近刷新）、手动刷新、添加/编辑/删除/启停/排序账号、详情对话框（余额明细/额度窗口/数据来源/打开控制台）、历史对话框（近 7/30 天曲线、日均消耗、预计可用天数）。
- **全屏横屏悬浮窗**：前台服务 + `TYPE_APPLICATION_OVERLAY`；悬浮球可拖动、贴边吸附、记忆位置；点击展开全屏横屏星流面板（复用上游开窗/收起动画）；支持返回键/返回手势收起；系统栏沉浸隐藏且边缘可呼出；锁屏自动收起；静止状态零渲染。
- **五页星流面板**：①总览 ②平台详情 ③历史与告警（7/30 天曲线、告警阈值）④刷新与浮窗设置（刷新间隔、透明度、开机自启、防截屏、开场动画、低额度提醒）⑤账号管理（列表与添加/编辑入口）。
- **自动刷新与告警**：前台服务按间隔刷新（1/5/15/30 分钟/手动），失败指数退避；WorkManager 后台兜底（≥15 分钟）；低额度系统通知（每账号阈值 + 30 分钟冷却）。
- **安全**：API Key 使用 Android Keystore AES-256-GCM 加密后存 Room，只展示脱敏指纹；不写日志；禁止明文流量；数据不参与备份/迁移；无统计/广告 SDK。
- **引导页**：首次启动引导授权悬浮窗权限、通知权限与 ColorOS 保活设置；未授权时功能安全降级。

## 平台支持

| 平台 | 接口 | 鉴权 | 说明 |
|---|---|---|---|
| DeepSeek | `GET https://api.deepseek.com/user/balance` | Bearer | 官方接口；多币种 `balance_infos[]` 逐项展示 |
| 智谱 GLM | `GET https://bigmodel.cn/api/monitor/usage/quota/limit` | 原始 Key（不加 Bearer） | Coding Plan 非官方监控接口（可能变更，已标注）；解析 5 小时/周 Prompt 池与 MCP 月额度，展示用量/百分比/重置时间；按量付费账号请用控制台（手动记录兜底未实现） |
| Moonshot / Kimi | `GET https://api.moonshot.cn/v1/users/me/balance` | Bearer | 官方接口；`available/voucher/cash` 余额 |
| 硅基流动 | `GET https://api.siliconflow.cn/v1/user/info` | Bearer | 官方接口；`totalBalance/balance/chargeBalance` |
| OpenRouter | `GET https://openrouter.ai/api/v1/credits` | Bearer | 官方接口；剩余 = `total_credits − total_usage` |

所有适配器均在 `data/provider/` 按 `QuotaProvider` 契约实现，新增平台见 [docs/PROVIDER_GUIDE.md](docs/PROVIDER_GUIDE.md)。错误统一分类为中文提示 + 下一步建议（401/402/403/429/5xx/超时/断网/解析失败）。

## 构建

环境：JDK 17、Android SDK 35、NDK r27c（`27.2.12479018`）、CMake 3.22.1。`local.properties` 写入 `sdk.dir=...`（不入库）。

```bash
# Debug（本项目 wrapper 的 Gradle 分发地址使用腾讯镜像，便于国内网络）
./gradlew assembleDebug
# 产物：app/build/outputs/apk/debug/app-debug.apk

# Release（未配置签名时为 app-release-unsigned.apk）
./gradlew assembleRelease
# 发布签名：复制 keystore.properties.example 为 keystore.properties 并填写真实密钥（已被 .gitignore 忽略）
```

也可继续使用原 `build-native.ps1` 直编 C++ 原生库（Windows/PowerShell），Kotlin 业务层由 Gradle 构建。

## 目录结构

```
app/src/main/cpp/
  starflow/      上游 Starflow 绘制核心 + ImGui（最小改动）
  platform/      RenderCore（EGL/ImGui/OpenGL ES 资源与渲染核心）
  ui_state/      UiState/事件队列/JSON 编解码
  bridge/        JNI 桥（状态、事件、悬浮窗 SurfaceView 渲染）
app/src/main/java/com/example/quotafloat/
  data/          模型、Room、Keystore、网络、平台适配器、DataStore 设置、告警
  overlay/       悬浮窗前台服务、状态机、GL 线程、面板视图
  work/          WorkManager 后台兜底刷新
  ui/            原生对话框、历史曲线
  bridge/        Kotlin <-> JNI
  receiver/      开机自启
docs/            架构、上游清单、平台指南、变更记录
```

## 隐私与素材说明

- API Key 仅保存在本机，经 Android Keystore 加密；不进入日志/崩溃报告/备份。
- 应用不收集、不上传任何账号数据；网络仅访问上表平台官方/监控接口，只允许 HTTPS。
- 上游 Starflow 仓库无项目级 LICENSE，素材源于参考视频；本项目先作个人使用。公开分发/上架前需联系上游作者确认或替换素材。上游文件集中在 `cpp/starflow/`，便于后续替换。
- 中文字体为思源黑体（Source Han Sans CN Regular，OFL-1.1，许可证见 `assets/OFL-SourceHanSans.txt`）。

## 文档

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)
- [docs/PROVIDER_GUIDE.md](docs/PROVIDER_GUIDE.md)
- [docs/UPSTREAM.md](docs/UPSTREAM.md)
- [docs/CHANGELOG.md](docs/CHANGELOG.md)

## 已知限制

- 智谱按量付费余额无公开接口，手动记录兜底尚未实现，目前只提供 Coding Plan 监控接口与控制台跳转。
- 全屏横屏依赖 `WindowManager.LayoutParams.screenOrientation = LANDSCAPE`，已在模拟器验证生效；如个别 ColorOS 版本忽略该设置，需改用透明 Activity 备选方案。
- 悬浮窗透明度对 SurfaceView 的实际透明效果、ColorOS 后台保活/自启动拦截需真机确认；真实 DeepSeek/智谱 Key 的端到端刷新与低额度通知也需真机用真实账号验收。
