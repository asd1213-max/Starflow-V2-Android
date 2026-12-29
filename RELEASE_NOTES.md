# Starflow V2 · Android 视觉演示 v2.0

> **Android 横屏视觉演示 · NativeActivity + Dear ImGui · OpenGL ES 3.0**
>
> 根据 1280×720、约 33 秒的演示片重做，主要对齐约 22.25 秒的蓝金正面画面。使用原片分离的画面素材和估计的流动方向，**不是原作者的工程，也不是在界面里播放视频**。

## 🎯 本版要点

| 项 | 内容 |
|---------|------|
| 版本 | 2.0（versionCode 2），包名 `studio.starflow.panel` |
| 平台 | Android 8.0+ / API 26+，arm64-v8a / x86_64，OpenGL ES 3.0 |
| 画面 | 蓝金正面画面、暮紫配色、流动笔触、视差与星团附近较慢的局部旋转 |
| 交互 | 左侧月牙五项、右上四个按钮；拖动锁定位置；设置页恢复默认 |
| 权限 | 无网络、悬浮窗或存储权限，不需要 Root |
| 构建 | NDK 直编（`build-native.ps1`）；另附可选 Gradle 工程 |

## 📦 下载与构建

下载本 Release 的 `Starflow-V2-Android.zip`，解压后进入含 `settings.gradle` 的目录：

```powershell
./build-native.ps1 -Sdk 'C:\Android\Sdk' -BuildTools '35.0.0'
```

需要 PowerShell 7、JDK 17、NDK 27.2.12479018、Android SDK Platform 35 和 Build Tools 35.0.0。
脚本会直接编译 arm64-v8a / x86_64，经过资源链接、对齐和签名后生成 `build-native/Starflow.apk`。

所需纹理、流场、字体和 Dear ImGui 已随包附上，正常构建不需要原始视频、Python 或 Node.js。

## 📄 说明

- 画面底图和壁纸由参考视频处理而来，未附原视频；若用于公开分发，请先确认素材授权。
- Dear ImGui v1.93.1 为 MIT 许可；Flow SC Medium 为 Noto Sans SC Medium 子集，SIL OFL 1.1。
- 本仓库目前未附带项目级 LICENSE，使用前请以仓库 README 为准。
