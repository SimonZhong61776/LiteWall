<div align="center">

# 轻幕 LiteWall

> [中文](#轻幕-litewall) · [English](#english)

### 把 AI 生成的视频，变成你的动态桌面壁纸

**一个由 AI 构建（AI-built）的超轻量、低功耗 Windows 原生动态视频壁纸软件**

[![AI-built](https://img.shields.io/badge/AI--built-%E7%94%B1-AI%20%E6%9E%84%E5%BB%BA-7c3aed?style=flat-square)](#ai-built声明)
[![Windows 10/11 x64](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-0f766e?style=flat-square&logo=windows11&logoColor=white)](#系统要求)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599c?style=flat-square&logo=cplusplus&logoColor=white)](#技术栈)
[![Single EXE](https://img.shields.io/badge/EXE-486%20KB-0f766e?style=flat-square)](#超级轻量化)
[![Low Power](https://img.shields.io/badge/%E4%BD%8E%E5%8A%9F%E8%80%97-hardware%20decode-166534?style=flat-square)](#低功耗设计)
[![License MIT](https://img.shields.io/badge/License-MIT-f59e0b?style=flat-square)](LICENSE)

<img src="docs/screenshots/wallpaper-playing.png" width="860" alt="轻幕 LiteWall 正在桌面播放动态壁纸">

<sub>原生 Win32 · Direct3D 11 · DirectComposition · Media Foundation · 无 Electron / WebView2 / .NET / Qt</sub>

</div>

---

## 为什么做 LiteWall？

**AI 视频时代已经到来。**

过去制作一段高质量动态视频需要专业设备、剪辑软件和大量时间；现在，只要把想法写成提示词，AI 就能生成一段属于自己的视频：一束极光、一次火箭发射、一片会呼吸的星云、一个只存在于想象中的世界。

但这些视频通常只被下载到文件夹里，或者留在聊天窗口、播放器中看几秒。**LiteWall 想做的，是把 AI 视频真正带到桌面：让 AI 生成的视频直接作为动态壁纸，每天打开电脑都能看到。**

同时，我们也希望它足够轻、足够省电：

- 不需要为了一个桌面背景安装几百 MB 的浏览器内核；
- 不需要时刻联网、登录账号或上传你的视频；
- 在笔记本上使用电池时，懂得适时停下来。

这就是 **轻幕 LiteWall**：一个很小、很安静，却能让 AI 视频成为日常桌面体验的 Windows 原生软件。

## AI-built 声明

**这是一个由 AI 构建的项目。**

从需求梳理、界面设计、C++/Win32 实现、Direct3D/Media Foundation 管线、性能与流畅度调试、自动化测试到发布文档，AI 深度参与了整个构建过程；人类负责提出目标、体验产品并做最终把关。我们希望用这个项目验证并展示：**AI 不仅能生成内容，也能帮助普通创作者把想法做成真正可用、可发布的原生软件。**

> 这是一个实验性但认真的作品。所有性能数字与验证过程都公开在 [验证记录](docs/verification.md) 中，包括踩过的坑。

## 核心特点

### 超级轻量化

| 项目 | LiteWall |
| --- | --- |
| 程序本体 | **单文件约 486 KB**（497,664 字节） |
| 运行时依赖 | 仅使用 Windows 系统组件，C 运行库静态链接 |
| 不包含 | Electron、WebView2、.NET、Qt、第三方解码库 |
| 安装方式 | 免安装，下载即用；无后台服务、无驱动、无网络权限 |
| 界面 | 原生 GDI+ 自绘；设置窗口隐藏时释放缓冲与缩略图 |

### 低功耗设计

- **GPU 硬件解码**：使用 Media Foundation `SourceReader`，解码后的 NV12 纹理直接留在显卡，由 VideoProcessor 转为 RGB；默认不启用软件解码。
- **只取视频帧**：不创建音频解码和播放链路，壁纸始终静音。
- **默认 24 FPS 上限**：可选 15 / 24 / 30 / 60；真正的逐帧节流，不依赖容器声明帧率。
- **使用电池时暂停**（默认开启）：离电后停止解码；手动打开、重新选片或点击“继续播放”可临时覆盖。
- **桌面被遮挡时暂停**（默认开启）：桌面被全屏/最大化窗口完全遮挡时停止解码；进一步释放解码器、交换链、D3D11 设备并回收工作集，约 **3 MB 工作集 / 1 MB 专用工作集**，恢复可见时从原时间戳附近继续。
- **按需初始化**：未选片时不创建 D3D11 与 GDI+ 资源。

### 为动态壁纸认真做的细节

- **三种画面适配**：铺满裁切、完整显示（黑边）、原始尺寸居中。
- **紧凑合成缓冲**：720p 源只分配源尺寸级缓冲，由 DirectComposition 缩放/定位到全屏，避免分配大尺寸交换链。
- **流畅帧调度**：3 帧有界解码预取队列吸收偶发解码长尾；保留帧严格按源时间戳呈现；系统卡顿后自动重锚时间线，只承受一次真实停顿。
- **Windows 11 24H2+ raised 桌面支持**：将合成表面挂入 shell 在 Progman 下创建的全尺寸子 `WorkerW`，位于系统壁纸之上、桌面图标之下，重启后仍可见。
- **纯本地、隐私友好**：不联网、不收集遥测、不需要账号；你的 AI 视频只留在自己的电脑上。

## 实测表现

测试环境：Windows 11 家庭中文版 Build 26300、2560×1600、NVIDIA GeForce RTX 4070 Laptop、插电。素材为 1280×720@24 H.264。

| 场景 | 工作集 | 专用工作集 | 提交内存 | GPU 提交 |
| --- | --- | --- | --- | --- |
| 静默空闲、尚未选片 | 14.4 MB | 1.8 MB | 2.5 MB | 不初始化 |
| 720p@24 播放、桌面可见、无设置窗口 | 76.8 MB | 37.2 MB | 99.6 MB | 53.3 MB |
| 被全屏/最大化窗口遮挡，自动休眠 | 3.0 MB | 1.1 MB | 10.6 MB | ≈0 MB |

- 可见播放 CPU 实测约 **2.9% / 单逻辑核心**（用户 10 秒 AI 火箭片段连续 50 秒、5 个完整循环）；不同 GPU、素材与唤醒阶段会有波动。
- 50 秒连续播放：5 × 241 帧全部呈现，平均间隔 41.7 ms，节奏错失 0，迟到超过 25 ms 的帧 0。
- 休眠状态下解码线程与帧定时器停止，CPU 采样为 0。
- 更多数字、失败方案和逐项复现实验见 [docs/verification.md](docs/verification.md)。

> 性能数据来自一台特定笔记本，仅用于展示量级；不同显卡驱动、分辨率和视频编码会有差异。

## 截图

| 桌面播放 | 设置面板 |
| --- | --- |
| ![铺满桌面的北极光动态壁纸](docs/screenshots/wallpaper-playing.png) | ![轻幕设置面板与动态壁纸](docs/screenshots/settings-and-wallpaper.png) |

| 居中模式 | 空状态 |
| --- | --- |
| ![原始尺寸居中的动态壁纸](docs/screenshots/wallpaper-center.png) | ![欢迎界面](docs/screenshots/welcome.png) |

## 快速开始

### 下载

前往 **[Releases](https://github.com/SimonZhong61776/LiteWall/releases/latest)** 下载：

- `LiteWall-v1.0.0-win64.zip`：便携包，含主程序、使用说明与极光演示片；
- `LiteWall.exe`：单文件主程序；
- `SHA256SUMS.txt`：文件校验值。

> 可执行文件未做商业代码签名，Windows SmartScreen 可能给出首次运行提示；请核对 SHA-256 后选择“更多信息 → 仍要运行”。软件不联网、不需要管理员权限。

### 三步开始

1. 解压并运行 `LiteWall.exe`（Windows 10/11 x64）。
2. 点击 **选择视频**，或把 MP4 拖到设置窗口。
3. 关闭设置窗口，轻幕留在系统托盘继续播放。

### AI 视频工作流

```text
写下想法 / 提示词
        ↓
用 AI 视频工具生成一段视频
        ↓
导出为 MP4（推荐 H.264 / AVC，YUV 4:2:0）
        ↓
在 LiteWall 选择该文件 → 静音循环，成为桌面壁纸
```

不需要上传到任何壁纸平台，也不需要把视频转换成专用格式；LiteWall 直接播放本地文件。

## 使用说明

| 操作 | 方式 |
| --- | --- |
| 选择视频 | 点击“选择视频”、拖入窗口，或 `Ctrl+O` |
| 暂停 / 继续 | 设置窗口按钮、托盘菜单，或 `Ctrl+P` |
| 隐藏设置 | `Esc` 或点击右上角 ×，程序留在托盘继续运行 |
| 退出 | 右键托盘图标 → 退出轻幕 |
| 恢复桌面 | 点击“恢复桌面”，停用视频并回到系统静态壁纸 |
| 画面适配 | 铺满裁切 / 完整显示 / 居中 |
| 帧率上限 | 15 / 24 / 30 / 60 FPS |
| 省电开关 | 使用电池时自动暂停；桌面被遮挡时自动暂停；系统节电模式始终优先暂停 |
| 开机启动 | 设置面板底部开关；静默进入托盘 |

**电池暂停说明**：使用电池自动启动时默认按设置暂停；手动打开、重新选片或点击“继续播放”会为本次运行启用覆盖并立即播放，同时保留开关原值。插拔电源或重新打开该开关后恢复策略。

**居中模式说明**：保持视频原始像素尺寸；例如 1280×720 视频在 2560×1600 桌面上会居中显示，四周为黑色桌面区域。想让视频铺满整个桌面，请选择“铺满裁切”。

更多说明见 [docs/使用说明.txt](docs/使用说明.txt)。

## 系统要求

- Windows 10 / Windows 11 x64；已在 Windows 11 Build 26300 的 raised 桌面上实机验证。
- 推荐支持硬件视频解码的显卡（NVIDIA / AMD / Intel GPU 均可；使用系统已安装的 Media Foundation 解码器）。
- 推荐 H.264 MP4；其他格式取决于系统已安装的解码器与容器支持。
- 仅支持视频流播放，音频被忽略；不支持交互式网页壁纸、在线壁纸商店或自动更新。

## 技术栈

- **语言与构建**：C++20 / Win32 / MSVC，静态链接 C 运行库，单个约 486 KB 原生 EXE。
- **界面**：原生 GDI+ 自绘 520×700 DIP 设置面板，按需初始化；隐藏到托盘时释放后台缓冲与缩略图。
- **图形**：Direct3D 11 + DirectComposition；紧凑源尺寸级交换链 + 1×1 黑色底层；视频处理器 NV12→BGRA；raised 桌面使用 `WS_EX_LAYERED` 表面挂入 shell 子 `WorkerW`。
- **视频**：Media Foundation `SourceReader` 异步硬件解码；低延迟队列 + 3 帧预取；EOS 排空队列后循环；支持从休眠时间戳 seek 恢复。
- **调度**：独立高精度可等待计时器线程；纯函数节能决策与帧节流；系统停顿后的时间线重同步。
- **可靠性**：295 项核心逻辑检查；包括适配几何、渲染计划、节能优先级、帧节奏与重同步阈值。

```text
src/
├── main.cpp / app.cpp          启动、单实例激活、托盘、配置
├── wallpaper_engine.cpp        生命周期、休眠/唤醒、节能状态机
├── video_player.cpp            SourceReader、预取队列、帧调度
├── gfx.cpp                     D3D11 + DirectComposition + VideoProcessor
├── desktop_host.cpp            raised WorkerW / 经典 WorkerW 挂载
├── settings_window.cpp         GDI+ 面板与异步缩略图
└── core/                       纯逻辑：geometry / pacing / scheduler / config
tests/test_core.cpp             295 项断言，无外部测试框架
scripts/                        构建、测试、打包与素材生成
docs/                           设计、计划、验证记录、使用说明、截图
```

## 从源码构建

需要 Visual Studio 2022（或更新）的 **Desktop development with C++** 工作负载与 Windows SDK（实测 MSVC 14.44 / SDK 10.0.26100）。

```bat
git clone https://github.com/SimonZhong61776/LiteWall.git
cd LiteWall
scripts\test.cmd
scripts\build.cmd
```

- 测试输出：`PASS: 295 checks`
- 构建产物：`build\LiteWall.exe`
- 打包（需要 Python 3，并将生成物写入 `dist\`）：`python -X utf8 scripts\package.py`

## 文档

- [设计说明](docs/design.md)：架构、内存优化、流畅度设计、电池覆盖与宿主选择
- [验证记录](docs/verification.md)：实测数据、截图、像素级运动验证与所有根因复盘
- [开发计划](docs/plan.md)：项目阶段与取舍
- [使用说明](docs/使用说明.txt)：面向用户的简明手册

## 已知限制与路线

- Windows x64 桌面；其他平台尚未支持。
- 可执行文件未签名；SmartScreen 首次提示属于当前发布状态。
- 启动时采用系统默认 GPU；低端核显、AMD/Intel 平台上的性能数字尚待更多实测。
- 不内置视频生成；LiteWall 专注做“本地 AI 视频的轻量桌面播放器”，与任意 AI 视频生成工具配合使用。
- 欢迎在 [Issues](https://github.com/SimonZhong61776/LiteWall/issues) 反馈 AI 生成视频的兼容性、不同 GPU/DPI/多显示器环境下的表现。

## License

[MIT](LICENSE) © 2026 SimonZhong61776

---

<div align="center">

**轻幕 LiteWall — 让 AI 生成的每一个世界，都成为你每天打开的桌面。**

如果这个项目对你有帮助，欢迎点一个 Star ⭐

</div>

---

## English

# LiteWall — Turn AI-Generated Videos into Your Desktop Wallpaper

**An AI-built, ultra-lightweight, low-power native Windows dynamic video wallpaper.**

[![AI-built](https://img.shields.io/badge/AI--built-active-7c3aed?style=flat-square)](#ai-built)
[![Windows 10/11 x64](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-0f766e?style=flat-square)](https://github.com/SimonZhong61776/LiteWall/releases/latest)
[![Single EXE](https://img.shields.io/badge/EXE-486%20KB-0f766e?style=flat-square)](#ultra-lightweight)
[![License MIT](https://img.shields.io/badge/License-MIT-f59e0b?style=flat-square)](LICENSE)

## Why LiteWall?

**The AI video era is here.** A good idea and a prompt can now produce a personal, high-quality video — an aurora, a rocket launch, a breathing nebula, a world that exists only in imagination. Too often those videos stay in a downloads folder or a chat window and are watched once.

**LiteWall brings AI-generated videos to the place you see every day: the desktop.** Pick a local MP4 and it becomes a silent, looping video wallpaper. At the same time, LiteWall stays small and considerate of battery life: no browser runtime bundled for a background, no account, no uploads, and no reason to keep decoding when the wallpaper is hidden or the laptop is on battery.

## AI-built

**This is an AI-built project.** AI was deeply involved in the entire process: requirements, interface design, C++/Win32 implementation, the Direct3D and Media Foundation pipeline, performance and smoothness debugging, automated tests, and release documentation. The human owner set the goals, used the product, and made the final calls. LiteWall is both a useful tool and a demonstration that AI can help an individual creator ship a real, native, publicly released application.

## Highlights

### Ultra-lightweight

- **One native executable, about 486 KB** (497,664 bytes).
- C++20 + Win32 with the C runtime statically linked; only Windows system components are used.
- **No Electron, WebView2, .NET, Qt, third-party decoder libraries, drivers, services, or network permissions.**
- No installation: download, unzip, run.
- The compact settings panel is drawn with native GDI+, initialized only when first opened, and releases its back buffer and thumbnail when hidden to the tray.

### Low power by design

- **GPU hardware decoding** through Media Foundation `SourceReader`: decoded NV12 frames stay on the GPU and are converted by the video processor.
- **Video stream only** — no audio decoder and no audio output. Wallpapers are always silent.
- **24 FPS default cap**, with 15 / 24 / 30 / 60 options. Frame throttling is real and independent of the container's declared frame rate.
- **Pause on battery** (on by default): stop decoding when unplugged. Manually opening the app, choosing a video, or pressing **Continue** explicitly overrides the pause for the current session while preserving the setting.
- **Pause when occluded** (on by default): when the desktop is completely covered, LiteWall goes beyond pausing — it releases the decoder, swapchain, and D3D11 device, and trims the working set to about **3 MB working set / 1 MB private working set**. When the desktop is visible again it resumes near the saved timestamp.
- **Lazy initialization**: no D3D11 or GDI+ resources are created before a video is selected.

### Thoughtful wallpaper engineering

- Three fit modes: **Cover**, **Contain**, and **Center** at original pixel size.
- **Compact composition buffers**: a 720p source uses source-sized buffers scaled and positioned by DirectComposition rather than a large full-screen swapchain.
- **Smooth playback**: a bounded three-frame decode-ahead queue absorbs occasional decoder-callback spikes; kept frames are presented at their source timestamps; after an OS-level stall, the timeline is re-anchored so one real pause does not turn into a burst of catch-up frames.
- **Windows 11 24H2+ raised desktop support**: the layered composition surface is parented into the shell-created full-screen child `WorkerW` under `Progman`, above the system wallpaper and below desktop icons. This was verified to stay visible after a reboot and after Explorer recreates the host.
- **Local and private**: no telemetry, no network access, no account. AI-generated videos never leave your machine.

## Measured performance

Test machine: Windows 11 Home (China) Build 26300, 2560×1600, NVIDIA GeForce RTX 4070 Laptop, plugged in, 1280×720@24 H.264 source.

| Scenario | Working set | Private working set | Commit | GPU committed |
| --- | --- | --- | --- | --- |
| Idle, silent start, no video | 14.4 MB | 1.8 MB | 2.5 MB | Not initialized |
| 720p@24 playing, desktop visible, settings hidden | 76.8 MB | 37.2 MB | 99.6 MB | 53.3 MB |
| Fully occluded, automatic hibernation | 3.0 MB | 1.1 MB | 10.6 MB | ≈0 MB |

- Visible playback CPU measured about **2.9% of one logical core** on a 10-second AI-generated rocket clip played for 50 seconds across five complete loops. Results vary with GPU, driver, codec, and wake state.
- 50-second run: **5 × 241 frames presented, 0 pacing misses, 0 frames more than 25 ms late**, average interval 41.7 ms.
- In hibernation the decode and frame-timer threads stop; CPU samples are 0.
- More data, including failed experiments and reproduction details, is in [docs/verification.md](docs/verification.md). Figures are from one laptop and show the order of magnitude; other hardware will differ.

## Quick start

Download from **[Releases](https://github.com/SimonZhong61776/LiteWall/releases/latest)**:

- `LiteWall-v1.0.0-win64.zip` — recommended portable package with the app, user guide, and aurora demo clip
- `LiteWall.exe` — standalone executable
- `SHA256SUMS.txt` — checksums

1. Run `LiteWall.exe` on Windows 10/11 x64.
2. Click **Choose video** or drag an MP4 into the window.
3. Close the panel; LiteWall stays in the system tray and loops the video silently.

The executable is not commercially code-signed, so SmartScreen may show a first-run warning. Verify the SHA-256 and choose "More info → Run anyway" if you trust the build. The app does not access the network or require administrator rights.

### AI video workflow

```text
Write a prompt / idea
        ↓
Generate a video with an AI video tool
        ↓
Export as MP4 (H.264 / AVC, YUV 4:2:0 recommended)
        ↓
Select it in LiteWall → silent looping desktop wallpaper
```

No upload to a wallpaper platform and no proprietary conversion step: LiteWall plays your local file directly.

## Usage

| Action | How |
| --- | --- |
| Choose a video | Button, drag-and-drop, or `Ctrl+O` |
| Pause / continue | Panel button, tray menu, or `Ctrl+P` |
| Hide settings | `Esc` or the × button; the app keeps running in the tray |
| Exit | Tray icon → Exit |
| Restore desktop | Removes the video wallpaper and returns to the static Windows wallpaper |
| Fit mode | Cover / Contain / Center |
| FPS cap | 15 / 24 / 30 / 60 |
| Power options | Pause on battery; pause when occluded; battery saver always wins unless explicitly overridden |
| Start with Windows | Toggle at the bottom of the panel; starts silently in the tray |

**Battery pause:** silent `--autostart` follows the setting. A visible manual launch, choosing/dropping a video, or clicking **Continue** enables a session-only battery override and starts playback immediately without changing the saved toggle. A power-source change or re-enabling the toggle restores the configured behavior.

**Center mode:** keeps the source's native pixel size. A 1280×720 video is centered on a 2560×1600 desktop with black desktop margins; choose **Cover** to fill the screen.

See [docs/使用说明.txt](docs/使用说明.txt) (Chinese user guide) for more details.

## Requirements and current limits

- Windows 10 / Windows 11 x64; verified on Windows 11 Build 26300 with the raised desktop topology.
- A GPU with hardware video decoding is recommended. LiteWall uses the system's installed Media Foundation decoders.
- H.264 MP4 is recommended; other formats depend on installed system decoders/containers.
- Video stream only; audio is ignored. Interactive web wallpapers, an online wallpaper store, auto-update, and code signing are not included in v1.0.0.

## Tech stack

- **Language/build:** C++20, Win32, MSVC 14.44, Windows SDK 10.0.26100; statically linked C runtime; LTCG + `/O2`; single native EXE.
- **UI:** native GDI+ drawn 520×700 DIP panel; lazy GDI+ startup; async shell thumbnail extraction on a worker thread; back buffer and thumbnail released when hidden.
- **Graphics:** Direct3D 11 + DirectComposition; compact source-sized swapchains, a 1×1 black backdrop visual for letterboxing/pillarboxing, VideoProcessor NV12→BGRA. Raised desktops use a `WS_EX_LAYERED` alpha-255 surface parented into the shell child `WorkerW` created with `0x052C(0,1)`; classic WorkerW topologies remain supported.
- **Video:** Media Foundation `SourceReader`; low-latency hardware decode; bounded 3-frame prefetch; EOS waits for the queue to drain before looping; wake from hibernation seeks near the last presented timestamp.
- **Scheduling:** dedicated high-resolution waitable timer; pure scheduling/geometry/power-policy logic separated under `src/core/`; timeline resynchronization after long stalls.
- **Quality:** **295 core assertions** with no external test framework.

## Build from source

Requires Visual Studio 2022 (or newer) with the **Desktop development with C++** workload and Windows SDK. Tested with MSVC 14.44 / SDK 10.0.26100.

```bat
git clone https://github.com/SimonZhong61776/LiteWall.git
cd LiteWall
scripts\test.cmd
scripts\build.cmd
```

- Tests print `PASS: 295 checks`.
- Output: `build\LiteWall.exe`.
- Packaging requires Python 3 and writes release files into `dist\`: `python -X utf8 scripts\package.py`.

## Documentation

- [Design notes (Chinese)](docs/design.md)
- [Verification and benchmark log (Chinese)](docs/verification.md)
- [Development plan (Chinese)](docs/plan.md)
- [User guide (Chinese)](docs/使用说明.txt)
- [v1.0.0 release notes](docs/release-v1.0.0.md)

## License

[MIT](LICENSE) © 2026 SimonZhong61776

---

**LiteWall — let every world AI creates become the desktop you open every day.**
