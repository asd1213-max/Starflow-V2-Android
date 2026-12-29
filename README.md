# Starflow V2 · Android / Dear ImGui

> **Android 横屏视觉演示 · NativeActivity + Dear ImGui · OpenGL ES 3.0**
>
> 根据一段 1280×720、约 33 秒的演示片重做，主要对齐约 22.25 秒的蓝金正面画面。使用原片分离的画面素材和估计的流动方向，**不是原作者的工程，也不是在界面里播放视频**。
>
> 包名 `studio.starflow.panel` · 版本 2.0（2）· Android 8.0+ / API 26+ · arm64-v8a / x86_64

---

## 🎯 版本要点

| 项 | 内容 |
|---------|------|
| 形态 | 独立 NativeActivity 横屏应用；无网络、悬浮窗或存储权限，不需要 Root |
| 画面 | Dear ImGui + OpenGL ES 3.0；sky、backdrop、current.bin、flow.otf 全部随包附带 |
| 动效 | 上下边缘向右流动、右翼向右上方翻卷、星团附近较慢的局部旋转；Brush Flow / Parallax 可开关 |
| 交互 | 左侧月牙五项、右上四个按钮；按住画面拖动锁定位置；设置页恢复默认 |
| 状态 | 仅在当前进程中保留，不落盘 |
| 构建 | NDK 直接构建（`build-native.ps1`）；另附可选 Gradle 工程（AGP 8.7.3 / Gradle 8.9） |

> 原片的桌面图标、音轨、具体功能和程序控制都不在应用内；演示中的各开关只作用于本应用的视觉效果。部分文字、图标、紫色配色及转场为本次重绘或近似实现。

---

## 🎮 使用

- Android 8.0 及以上（API 26+），arm64-v8a / x86_64，OpenGL ES 3.0。独立 NativeActivity，无网络、悬浮窗或存储权限，不需要 Root。包名 studio.starflow.panel，版本 2.0（2）。仅在当前进程中保留状态。
- 默认是原片比例和英文细字。左侧月牙从上到下：效果、动态、配色、设置、原片比例/手机放大。右上四个按钮依次为切换配色、切换中英文、面板居中、收起。收起后点圆形图标恢复。
- 不用触摸就能看到上下边缘向右流动、右翼向右上方翻卷，星团附近有较慢的局部旋转。第一行左侧 **Brush Flow / 流动笔触** 开关控制流动层，第三列 **Parallax / 视差** 控制透视。左侧第二项中的 **Flow speed / 流动速度** 拖动调速；**Still Mode / 减少动态** 会冻结动画。每个开关可点整个单元格。
- 按住左侧风景、顶端或面板空白处拖动。锁定位置后手指仍能控制倾斜；松手后透视回正。设置页可恢复默认。演示视频中的浅色触点只用于指示操作。

## 🛠 构建

解压后打开含 settings.gradle 的 Starflow 目录。所需纹理、流场、字体和 Dear ImGui 已随包附上；正常构建不需要原始视频、Python 或 Node.js。

### 已采用的直接构建方式（Windows）

使用 PowerShell 7、JDK 17、NDK 27.2.12479018、Android SDK Platform 35 和 Build Tools。示例：

~~~powershell
./build-native.ps1 -Sdk 'C:\Android\Sdk' -BuildTools '35.0.0'
~~~

如不在一个 SDK 目录，可单独传 -Ndk、-Tools、-PlatformResources（通常是 android.jar）。脚本直接编译两种 ABI，经过资源链接、对齐和签名生成 build-native/Starflow.apk，默认创建并复用本地 build-native/debug.p12。可用 -DemoKey 传入上一版该脚本自行生成的调试证书路径。此选项仅用于此示例的 debug 别名格式，不要传生产密钥。源码包内没有证书私钥。自行编译的 APK 如果签名不同则无法覆盖安装同包名的交付版。

### 可选 Gradle 工程

Android Studio 打开项目并同步，使用 JDK 17、AGP 8.7.3、Gradle 8.9、NDK r27c、CMake 3.22.1、SDK 35。未附 Gradle wrapper。有本地 Gradle 可执行 `gradle :app:assembleDebug`。交付采用 NDK 直接构建，未实际运行 Gradle，也未在安卓真机上测试。预览为同一 starflow.cpp、字体和纹理的 Windows DX11 WARP 离屏渲染。

## 🧩 动态画层与接入

1. app/src/main/cpp/starflow.h 与 starflow.cpp 为独立绘制模块。参考 main.cpp 的 App::init：sky.rgba 是 1800×900、从上至下、直通 alpha 的 RGBA8，另用 MakeViolet 生成暮紫版；backdrop.rgb 为 640×360 RGB8 的独立背景；current.bin 由 Resources::LoadCurrent 校验和展开。GPU 纹理均使用双线性采样、边缘钳位。EGL 上下文重建时须重新上传资源。
2. current.bin 是 201×101 的稀疏运动网格源数据，逐行写出，每节点 19 字节：权重 1 字节，以及 9 对位移分量，每分量解码为 (byte−128)/3 参考像素。权重为零的节点不位移。每个局部方向来自用户片段的相邻帧光流及边缘切向校正。Panel::current 对两组相隔半周期的 UV 路径交替采样和混合，让纹理顺着弧线通过；星心、文字和开关不经过这层变形。速度改变只影响时间累积，不会跳回起点。
3. 跨帧保留 State 和 Resources。进入 ImGui::NewFrame 后调用 `starflow::Draw(state, resources, false);`，再调用 ImGui::Render。false 表示以宿主场景为底，不画示例壁纸。设置 FontDataOwnedByAtlas=false 时要把字体内存保留到 ImGui 上下文销毁。勿编译重复的 ImGui 核心或重复提交触摸事件。
4. 触点和 DisplaySize 都是同坐标系的屏幕像素；Projection::project 与 inverse 负责透视和命中，Layout 计算缩放与边界。自绘控件用前景绘制列表，和其他界面混合时请主动协调输入归属。Options 改默认值；effects、paintPage、locate、action 同步维护文字、布局与交互。flow.otf 仅包含当前中文和基础拉丁字符；扩展文案时要补字。
5. 如需重做美术资源，tools/make_art.py 仅适用于提供的原始 33.25 秒视频（编码和剪辑需相同）。先安装 numpy、Pillow、opencv-python-headless 4.11.0.86 和 ffmpeg，执行 `python tools/make_art.py "原始视频.mp4" --out art-check`。不传 --out 会写入 app/src/main/assets。建议先输出至临时目录核对；其他片源须调整取帧、遮罩及速度场，不可直接套用。

## 📄 素材与许可

Dear ImGui v1.93.1 的 MIT 许可见 app/src/main/cpp/imgui/LICENSE.txt。Flow SC Medium 为 Noto Sans SC Medium 子集，SIL OFL 1.1 见 app/src/main/assets/OFL.txt。画面底图和壁纸由用户提供的参考视频处理而来，未附原视频；若计划对外发布，请另行确认相关素材授权。
