# 星流 · Starflow V9 清晰版 v9.0

> **Android 横屏视觉演示 · NativeActivity + Dear ImGui · OpenGL ES 3.0**
>
> V9 重点：**手机横屏清晰度**。47 个英文标签与图标按轮廓重排/重绘，中文和扩展页文字按实际屏幕尺寸光栅化，壁纸、星章、油彩与暮紫画材离线分层处理至 1920×1080。

![Starflow V9 预览](https://raw.githubusercontent.com/qiuye1314/Starflow-V2-Android/v9.0/docs/Starflow-V9.png)

## 🎯 本版要点

| 项 | 内容 |
|---------|------|
| 版本 | 9.0（versionCode 9），包名 `studio.starflow.panel` |
| 平台 | Android 8.0+ / API 26+，arm64-v8a / x86_64，OpenGL ES 3.0 |
| 清晰度 | 47 个英文标签用 Flow 字体重新排印；星标、侧栏图标、顶键、开关、滚动条与滑条按轮廓重绘；中文按实际屏幕尺寸光栅化 |
| 画材 | 壁纸、开场星章、油彩与暮紫画材离线分层处理；EGL 保留原生缓冲尺寸，片元着色器改用 highp |
| 交互 | 五页开关与滑条、搜索示范、长按约 29.93 秒自动演示；支持拖动与倾斜 |
| 权限 | 无联网、存储、Root 或跨应用悬浮窗权限 |
| 构建 | NDK 直编（`build-native.ps1`）；可选 Gradle 工程 |

![V8 与 V9 清晰度对照](https://raw.githubusercontent.com/qiuye1314/Starflow-V2-Android/v9.0/docs/Starflow-V9-Compare.png)

## 📱 已编译 APK（测试观看）

Release 附件中的 `Starflow-V9.apk` 为已编译版本（arm64-v8a / x86_64，测试用 DEMO 签名），安装后可直接测试观看，无需自行编译。

源码包 `Starflow-V9-Android.zip` 仍单独提供；自行编译的 APK 若签名不同，可能无法覆盖安装已装的测试版，必要时先卸载同包名应用。

## 📦 下载与构建

下载本 Release 的 `Starflow-V9-Android.zip`，解压后进入含 `settings.gradle` 的目录：

```powershell
./build-native.ps1 -Sdk 'C:\Android\Sdk' -BuildTools '35.0.0'
```

需要 PowerShell 7、JDK 17、NDK r27c（27.2.12479018）、Android SDK Platform 35 和 Build Tools 35.0.0。脚本直接编译 arm64-v8a / x86_64，经过资源链接、对齐和签名后生成 `build-native/Starflow.apk`。

## 📄 说明

- 壁纸、画材和字体由用户提供的素材处理而成；若用于公开分发，请先确认素材权利。
- Dear ImGui v1.93.1 为 MIT 许可；Flow SC Medium 为 Noto Sans SC Medium 子集，SIL OFL 1.1。
- 本仓库目前未附带项目级 LICENSE，使用前请以仓库 README 为准。
- 交付说明：未在安卓真机上验证，也未运行可选的 Gradle 流程；验证为同一套源码的 Windows DX11 WARP 离屏逻辑回归。
