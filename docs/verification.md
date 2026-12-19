# 轻幕 LiteWall 验证记录

验证日期：2026-12-18

## 环境与构建

| 项目 | 内容 |
| --- | --- |
| 系统 | Microsoft Windows 11 家庭中文版，10.0.26300，x64 |
| 显示 | 2560×1600 物理分辨率，125% 缩放（120 DPI） |
| 显卡 | NVIDIA GeForce RTX 4070 Laptop GPU（驱动 32.0.16.2124），混合显卡笔记本 |
| 电源 | 插电状态 |
| 编译器 | MSVC 14.44.35207，Windows SDK 10.0.26100.0 |
| 构建命令 | `cmd /c scripts\build.cmd`，`/W4` 无警告 |
| 成品 | `LiteWall.exe`，497,664 字节（486.0 KiB） |
| 便携包 | `LiteWall-v1.0.0-win64.zip`，844,464 字节，含主程序、使用说明与演示片 |
| 校验 | exe SHA-256 `05adc4cc01a84ebfcfca9db6fb746e47632a7dccb35269c3a245d0cc894ed89b`；zip SHA-256 `e62f5d4c5fec72fab57e5090c54cdd0599c0e3508e64fee4e6f7389058ed07f7` |
| 逻辑测试 | `cmd /c scripts\test.cmd` → `PASS: 295 checks`（退出码 0） |

`dumpbin /dependents` 结果只包含系统 DLL：`USER32`、`GDI32`、`gdiplus`、`SHELL32`、`ole32`、`dwmapi`、`dcomp`、`d3d11`、`MFPlat`、`MFReadWrite`、`ADVAPI32`、`WTSAPI32`、`COMDLG32`、`KERNEL32`。没有 VC 运行库、.NET、WebView2 或第三方解码库 DLL。

## 单元测试覆盖

`tests/test_core.cpp` 共 295 项检查：

- **几何适配**：16:9→4:3 的 Cover 左右裁切、竖屏→横屏的上下裁切、Contain 的上下/左右留边、Center 的原始尺寸居中/四周留边/双向裁切/奇数尺寸偶对齐、等比例素材、非法尺寸回退、结果始终落在输出范围内。
- **紧凑合成计划**：1280×720 源在 2560×1600 桌面上，Cover/Contain/Center 均只分配 1280×720 缓冲（双缓冲 7.4 MB，而旧全屏方案为 32.8 MB，低于四分之一）；DComp 缩放与偏移满足铺满/完整/居中；4K 源封顶为 2560×1440 或居中 2560×1600；竖屏 1080×1920 生成 900×1600 偶数缓冲；奇数尺寸保持偶数对齐且完整显示不越界。
- **节能决策**：播放、无视频、系统挂起、手动暂停、会话锁定、屏幕关闭、电池、节电模式、桌面遮挡以及三个可配置策略开关的优先级表。
- **帧节奏**：首帧、未到槽位丢帧、槽位过期立即呈现、暂停重置、60 fps→24 上限（6 秒 141–146 帧）、30 fps→24 上限、24 fps 原速、15 fps 低于上限时全部通过、关闭节流。
- **帧节奏回归（2026-12-19）**：`TestPacingKeepsSourceTimestampWhenCapIsHigher` 明确断言 24 fps 源在 60 FPS 上限下，第二、第三帧的呈现时间必须等于各自源时间戳（41.667 ms、83.333 ms），即使上限槽位早于该时间。修复前该项 2 个断言失败，修复后通过。
- **卡顿重同步阈值（2026-12-19）**：`TestTimelineResyncThreshold` 验证 60 FPS 上限下 79 ms 不重锚、100 ms 重锚；15 FPS 上限下 120 ms 不重锚、140 ms 重锚（阈值 `max(80 ms, 2×上限间隔)`）。
- **配置**：默认值、中文/空格/等号/`&` 路径往返、三种适配模式（含 `fit_mode=center`）往返、目录自动创建、覆盖写入、BOM 与 CRLF、坏布尔值/非法帧率/未知键回退、缺失文件默认值。

## 真实桌面验证

验证通过资源管理器启动的普通用户令牌进程完成，进程完整性为 Medium；设置窗口与壁纸窗口均在物理 2560×1600 桌面上观察。

### 1. 桌面挂载与 GPU 解码

- 当前系统 `Progman` 具有 `WS_EX_NOREDIRECTIONBITMAP`，`SHELLDLL_DefView` 是其子窗口；程序识别为 `topology=raised`。
- 壁纸窗口为 `Progman` 子窗口，置于 `SHELLDLL_DefView` 正下方，并将系统自带壁纸 `WorkerW` 压到最底。
- 日志确认 DirectComposition 合成目标创建成功：`VideoSurface: created hwnd=... target=2560x1600 backdrop=1x1`；720p 源只分配 `buffer=1280x720 scale=2.2222 offset=-142.22,0.00` 的紧凑合成缓冲，由 DirectComposition 放大并居中裁切，1×1 黑色底层负责留边。
- 首帧日志：`VideoPlayer: first frame is GPU texture format=103 1280x720 slice=0`，即 Media Foundation 直接产出 NV12 GPU 纹理，经 VideoProcessor 转 RGB 并缩放。
- 全屏截图中桌面图标、任务栏正常覆盖在动态壁纸上，壁纸区域未被普通窗口遮挡。
- 间隔约 1.2 秒的两张桌面截图比较：1,262,461 个像素出现大于 8 的通道差，平均绝对差 25.5，确认画面在运动而非静态缩略图。

![仅动态壁纸与桌面图标](screenshots/wallpaper-playing.png)

![设置面板和其后的动态壁纸](screenshots/settings-and-wallpaper.png)

### 2. 循环与节流（多种格式）

日志中的呈现/丢帧计数在每个循环结束时输出：

| 素材 | 容器/编码 | 文件声明 | 24 FPS 上限下实测 |
| --- | --- | --- | --- |
| `qingmu_aurora_demo.mp4`（8 秒） | MP4 / H.264 | 24 fps | 每循环 `presented=192 dropped=0`，循环边界约 8.0 秒 |
| `test_720p30_audio.mp4`（4 秒，含 AAC） | MP4 / H.264 + AAC | 30 fps | 每循环 `presented=96 dropped=24`，循环间隔约 3.96 秒；音轨被忽略 |
| `test_540p60.mp4`（3 秒） | MP4 / H.264 | 60 fps | `73/107`、`145/215`，约 2.96 秒/循环，平均 24 fps |
| `test_h264.mkv`（4 秒） | MKV / H.264 | Media Foundation 报 15 fps | 仍为 `96/24`、约 4.0 秒/循环；节流不依赖错误元数据 |
| `test_vp9.webm`（2 秒） | WebM / VP9 | 容器报 7.5 fps，实际 15 fps | 2 秒 `presented=30 dropped=0` |

纹理高度按解码器要求对齐（例如 720→752、540→544、270→272），视频处理器按真实显示尺寸裁剪，截图无花屏或绿边。

### 3. 自动遮挡暂停

1. 桌面可见时日志为 `Engine: decision 0 -> 1 (正在播放)`。优化前基线的遮挡测试中，播放 6.02 秒消耗 CPU 46.9 ms（单逻辑核心 0.78%）。
2. 将最大化窗口恢复覆盖桌面后，优化前版本会在下一次 0.8 秒监测停止取帧但保留解码器与 D3D 资源；终版则触发整体休眠并回收工作集：

```text
Engine: hibernate at 7.542s (releasing decoder, swapchain and D3D device)
Engine: idle working set trimmed
Engine: decision 1 -> 0 (桌面被遮挡 · 已暂停)
```

3. 遮挡期间终版 6.0 秒 CPU 采样为 0 ms，GPU 提交接近 0，工作集与提交内存降至内存章节的休眠数值。
4. 最小化覆盖窗口后，约 0.8 秒监测周期内重新创建图形管线并按保存的时间戳续播：

```text
Engine: wake from hibernate at 7.542s
VideoPlayer: resume seek to 7.542s
Engine: decision 0 -> 1 (正在播放)
VideoPlayer: primed ts=6.083s -> state=2
```

从休眠位置附近的关键帧继续，而非从视频开头重播。只保留居中设置窗口而桌面四周可见时，壁纸保持播放，不会因自身设置面板触发休眠。

### 4. 手动暂停、恢复与界面控制

通过向原生设置窗口发送真实坐标的鼠标消息测试点击区域（高 DPI 下由 125% 缩放换算）：

- 点击暂停：`Engine: userPaused=1` → `VideoPlayer: pause` → `Engine: decision 1 -> 0 (手动暂停)`；状态胶囊显示“手动暂停”，按钮变为“继续播放”。
- 再次点击：`userPaused=0` → 恢复播放。
- 选择 30 FPS：`VideoPlayer: settings fps=30 fit=0`，配置文件同步为 `fps_cap=30`。
- 选择“完整显示”：`fit=1`，全屏截图显示上下黑边、视频完整；再切回“铺满裁切”。
- 使用电池自动暂停/遮挡自动暂停两个开关均能即时改写配置并重新评估策略；测试后恢复默认开启。
- 开机自动启动开启后，注册表值为 `"<路径>\LiteWall.exe" --autostart`；关闭后值被删除。
- 点击关闭按钮后 `IsWindowVisible=false`，壁纸继续运行；系统文件选择框能正常打开（标题“选择动态壁纸视频”），取消后界面恢复响应。
- 键盘：`Esc` 隐藏到托盘；`Ctrl+O`、`Ctrl+P` 分别映射到选片与暂停。

### 5. 居中模式（新增）

- 配置写入 `fit_mode=center` 后启动，日志确认 `VideoSurface: render plan video=1280x720 target=2560x1600 fit=2 buffer=1280x720 scale=1.0000 offset=640.00,440.00`；枚举值与设计一致：Cover=0、Contain=1、Center=2。新渲染管线切换 Cover/Contain/Center 时分别记录 `scale=2.2222 offset=-142.22,0.00`、`scale=2.0000 offset=0.00,80.00`、`scale=1.0000 offset=640.00,440.00`，居中像素包围盒复测仍为 `(640,440)–(1920,1160)`。
- 在 2560×1600 桌面上，1280×720 演示片以原始像素尺寸显示在 `x=640..1919`、`y=440..1159` 的居中区域，四周为黑边，未做放大；桌面图标与任务栏保持可见。对截图中央区域做非黑像素包围盒检测，结果为 `(640,440)–(1920,1160)`，尺寸恰为 1280×720。
- 新设置面板保留原有 520×700 DIP 尺寸，在“画面适配”行并排显示“铺满裁切 / 完整显示 / 居中”，当前模式“居中”以白色胶囊与强调色文字标记。
- 依次点击“铺满裁切”和“居中”：日志出现 `VideoPlayer: settings fps=24 fit=0` 与 `fit=2`，配置文件同步写入 `fit_mode=cover`、`fit_mode=center`，再次启动能正确恢复居中。
- 居中模式使用源/目标两个矩形独立表达：小素材走“原尺寸目标矩形居中”，大素材走“源矩形居中裁切”，不会经过缩放；源矩形的起点与宽高保持偶数，满足 NV12 色度对齐。

![设置面板与居中模式壁纸](screenshots/center-mode.png)

![仅显示壁纸时的居中模式：1280×720 原尺寸居中，四周黑边](screenshots/wallpaper-center.png)

### 6. 启动与自恢复

- **无视频首次启动**：只初始化 D3D11 设备与托盘，不创建壁纸窗口；工作集约 53 MB，界面显示空状态引导。
- **损坏视频**：把普通文本文件改名为 `.mp4` 后测试，Media Foundation 返回 `0xC00D3E84`，日志记录 `Engine: open failed 视频打不开，可能文件已损坏或系统缺少对应解码器（0xC00D3E84）`；壁纸窗口与 D3D 设备被释放并清理工作集，界面胶囊变为“视频打开失败”，主视觉区显示原因与错误码。
- **静默自动启动**：使用 `--autostart` 启动后 `MainWindowTitle` 为空、`LiteWall.Settings` 窗口未创建、日志 `startHidden=1`，演示片仍在桌面播放。
- **TaskbarCreated 广播**：向宿主窗口投递注册消息模拟资源管理器重建任务栏：

```text
App: TaskbarCreated
Engine: taskbar recreated, reattaching
Engine: attach surface force=1 ...
VideoSurface: created hwnd=0x1609a0 target=2560x1600 backdrop=1x1
VideoPlayer: surface recreated, re-priming
VideoPlayer: primed ts=2.100s -> state=2
```

旧合成目标被释放，新壁纸窗口重新挂载并从当前时间戳补一帧后继续播放。真实关闭资源管理器进程未在本次会话中执行；重建后的自动重试路径由此消息和 0.8 秒拓扑检查覆盖。

- **显示变化恢复**：向宿主窗口投递 `WM_DISPLAYCHANGE` 后日志出现 `Engine: display change`，合成表面重建、重新挂载、重新预热并继续播放。
- **恢复桌面与退出**：点击“恢复桌面”后日志 `Engine: clear video`，配置 `video_path=` 清空，动态壁纸窗口销毁，原静态 Windows 聚焦壁纸重新可见；向宿主窗口发送 `WM_CLOSE` 后日志依次输出 `Engine: shutdown begin`、`Engine: shutdown complete`，进程退出，托盘图标与开机启动值均清除。

![打开失败状态](screenshots/open-error.png)

## 内存优化实现与实测

优化沿用原有的 Direct3D 11、DirectComposition、Media Foundation 硬件解码和单文件原生架构，未引入第三方库，也未靠持续清空工作集换取读数（那会带来每帧缺页与高 CPU）。

1. **紧凑合成缓冲 + 合成器缩放**：交换链不再按 2560×1600 全屏分配，而是按视频源尺寸、且不超过桌面可用范围生成渲染计划（`ComputeRenderPlan` 纯函数，由三组单元测试覆盖）。720p 源只创建 1280×720×2 的交换链（7.4 MB，原方案 32.8 MB），VideoProcessor 只在本缓冲内完成 NV12→BGRA；最终铺满、完整显示、原始尺寸居中以及黑边由 DirectComposition 的视觉变换和 1×1 黑色底层完成。
2. **低延迟解码队列**：SourceReader 启用 `MF_LOW_LATENCY`，压低硬件解码输出池与写合并缓冲占用。它以少量单核 CPU 换取更低内存；默认“电池时暂停”在离电时仍关闭整条播放管线。
3. **按需初始化**：Engine 初始化不再创建 D3D11 设备，GDI+ 首次打开设置面板时才加载；静默启动且未选片时只保留 Win32 托盘与配置状态。
4. **不可见即整体休眠**：桌面被完全遮挡、锁屏、息屏或系统挂起时，先记录当前呈现时间戳，再关闭 SourceReader、销毁 DirectComposition 交换链与 D3D11 设备，随后对已无活动解码的进程执行一次工作集清理。唤醒时重新按需初始化设备、seek 到休眠时间戳（落到最近关键帧）并重新预热首帧，而不是从视频开头重播。普通手动暂停或仅使用电池但桌面仍可见时，保留静态最后一帧，不做该整体休眠。
5. **界面资源按需持有**：关闭设置窗口到托盘时释放 125% 缩放的后台缓冲与缩略图；重新打开时重建。CPU 与内存数值均来自同一台机器、同一段 720p@24 极光片、2560×1600、插电、静默启动（无设置窗口）。

### 最终基准（终版构建）

| 场景 | 工作集 WS | 专用工作集 Private WS | 提交内存 Commit | GPU 提交 | CPU（单逻辑核心） |
| --- | --- | --- | --- | --- | --- |
| 优化前：静默、无视频（仍初始化 D3D） | 40.2 MB | 10.9 MB | 52.1 MB | — | — |
| **优化后：静默、无视频（不初始化 D3D/GDI+）** | **14.35 MB（−64%）** | **1.83 MB（−83%）** | **2.48 MB（−95%）** | — | 空闲，6 线程 |
| 优化前：桌面可见、720p@24 播放 | 89.5 MB | 47.8 MB | 115.7 MB | 96.2 MB | 约 0.94% |
| **优化后：桌面可见、720p@24 播放** | **76.8 MB（−14%）** | **37.17 MB（−22%）** | **99.62 MB（−14%）** | **53.26 MB（−45%）** | **5.47%**（唤醒后复测 8.59%） |
| 优化前：被最大化窗口完全遮挡（仍有解码与 D3D 资源） | 74.4–111 MB | ≈41 MB | ≈115 MB | ≈96 MB | 约 0.26% |
| **优化后：被最大化窗口完全遮挡（整体休眠）** | **2.97 MB（−96%）** | **1.09 MB（−97%）** | **10.59 MB（−91%）** | **≈0 MB** | **0%**（6 秒采样） |
| 优化后：解除遮挡唤醒并稳定播放 | 59.6–61.3 MB | 34.2–35.9 MB | 98.5–100.7 MB | 53.3–55.3 MB | 唤醒后首轮 10 秒 8.59% |

基准日志（终版）：

```text
Engine: initialized (graphics pipeline starts on demand)
Engine: graphics pipeline initialized lazily gpu=hardware adapter=NVIDIA GeForce RTX 4070 Laptop GPU
VideoSurface: render plan video=1280x720 target=2560x1600 fit=0 buffer=1280x720 scale=2.2222 offset=-142.22,0.00
Engine: hibernate at 7.542s (releasing decoder, swapchain and D3D device)
Engine: idle working set trimmed
Engine: wake from hibernate at 7.542s
VideoPlayer: resume seek to 7.542s
VideoPlayer: primed ts=6.083s -> state=2
```

唤醒后从最近关键帧 6.083 秒开始呈现，很快接续并进入下一次 8 秒循环。自动遮挡、手动暂停/恢复、三档适配、循环、设置面板关闭/重新打开与“恢复桌面”均在终版构建上复测通过；关闭设置后后台缓冲与缩略图释放，恢复桌面后日志先 `Engine: clear video`，随后释放资源并清理工作集，静止数秒后约 WS 7.7 MB / Private WS 3.0 MB / Commit 18.2 MB（此时设置面板可见，GDI+ 与界面缓冲仍持有）。退出时输出 `Engine: shutdown begin/complete`，进程、托盘与开机启动项均清理。

### 对“内存下降 50%”的结论

- **遮挡、锁屏、息屏、挂起、清除壁纸、未选片空闲**：工作集、专用工作集、提交内存下降 **83%–97%**，GPU 提交降至 0；任务管理器“内存”读数从约 41 MB 降到约 1 MB，明确超过 50%。
- **桌面始终可见、持续播放**：系统专用工作集约 **−22%**、GPU 提交约 **−45%**、提交内存约 **−14%**；这一状态没有整体减半，保留完整 24 FPS 硬件解码与高质量合成的开销。
- **代价**：低延迟队列让可见播放时的单核 CPU 占用从约 1% 提升到约 5.5%–8.6%（按逻辑核心计；24 线程 CPU 总占用约 0.2%–0.4%），不可见休眠后为 0，离电时默认仍暂停。

内存数据来自 Windows 性能计数器 `WorkingSet`、`WorkingSetPrivate`、`PrivateBytes` 与 `GPUProcessMemory.TotalCommitted`；数值包含显卡驱动/硬件解码器映射部分，不同 GPU 和驱动版本会有差异。

## 流畅度修复与复测（2026-12-19）

用户反馈播放其 1280×720@24 H.264 火箭片段时卡顿。复现配置取自真实使用现场：`fps_cap=60`、`fit_mode=center`、2560×1600、NVIDIA RTX 4070 Laptop。视频经 `ffprobe` 确认是 CFR 24 fps、241 帧、10.08 秒、约 1.00 Mbps 的普通 MP4，排除异常时间戳或超高码率。为区分“真实呈现延迟”与仅统计上限丢帧，给播放器补充了每帧起点相对源时间戳的迟到量、实际间隔、解码回调往返时间和逐循环汇总日志。

### 根因一：高上限时帧被提前 25–33 ms 调度

旧的 `PlanFrame` 返回 `max(nextSlotMs, nowMs)`。`nextSlotMs` 是上限节流网格；当上限 60 FPS（槽位 16.67 ms）高于源 24 FPS（帧间隔 41.67 ms）时，帧虽然全部保留，却会被安排到比自身时间戳更早的槽位上。实测修复前日志：

```text
VideoPlayer: cycle[loop] frames=241 avgInterval=41.6ms maxInterval=52.7ms
  maxStartLate=0.7ms avgStartLate=-28.4ms late>25ms=0
```

`avgStartLate=-28.4ms` 表示整段画面被提前约 28 ms 呈现，节奏不跟随源时间戳；循环边界与呈现节拍因此产生可见抖动。修复方式：槽位只决定丢弃/保留，保留帧的到期时间改为 `max(targetMs, nowMs)`。新增回归测试后先得到 2 个失败断言，再修复到 291 项全通过。修复后的同一循环日志为 `avgStartLate=0.4–1.2ms`，不再提前。

### 根因二：单帧在途管线放大偶发解码长尾

去掉调度提前量后，进一步长时间采样仍观察到：单帧回调偶发耗时约 50 ms，而旧管线必须等这一帧呈现后才请求下一帧，于是直接造成约 27 ms 的迟到与 60 ms 的实际间隔：

```text
（增加预取之前的一次 60 FPS 上限采样）
cycle[loop] maxInterval=59.9ms maxStartLate=27.1ms late>25ms=1 maxDecode=55.0ms
```

修复：`VideoPlayer` 增加有界 3 帧 FIFO 预取队列。每次 `ReadSample` 回调入队后立即请求下一帧，仍只允许一个异步请求在途；收到到期定时器时从队首按源时间戳呈现，并立刻补充解码。暂停、重附着、切换适配/上限会清空队列；EOS 等队列排空后才回绕，不丢尾帧。解码峰值现在落在 3 帧（约 125 ms）的缓冲范围内，不再拖慢呈现。

### 终版实测（用户原始火箭片段）

配置：1280×720@24、60 FPS 上限、居中、2560×1600、2560×1600 桌面上无遮盖运行 50 秒，连续 5 个完整循环、每个循环 241 帧：

| 指标 | 修复前（初版内存优化） | 终版（时间戳锚定 + 3 帧预取） |
| --- | --- | --- |
| 平均帧间隔 | 41.6–41.7 ms | **41.7 ms**（源间隔 41.67） |
| 帧起点平均迟到 | **−28.4 ms（提前）** | **+0.5～+1.2 ms** |
| 单循环最大起点迟到 | 可达约 29 ms（预取前，含解码长尾） | **3.9–12.7 ms** |
| 单循环最大实际间隔 | 59.9–70.5 ms（预取前冷/长尾） | **44.8–53.9 ms**（含 24→60 Hz 的正常取整抖动） |
| 迟到 >25 ms 的帧 | 有 | **0** |
| 节奏错失 `pacingMisses` | — | **0**（5 个循环共 1205 帧） |
| 上限丢弃 `dropped` | 0 | **0** |
| 解码回调最大往返 | 偶发 49–55 ms | **7.5–14.9 ms**（被预取隐藏） |
| CPU（单逻辑核心，50 秒） | 约 5.5%–8.6% | **2.91%** |
| 进程内存 WS / Private WS / Commit / GPU | 76.8 / 37.17 / 99.62 / 53.26 MB | **76.6 / 37.0 / 99.3 / 53.3 MB** |

另一次遮挡→唤醒复测（同一视频、60 FPS 上限、居中）：唤醒后首个完整循环 `frames=241 avgInterval=41.7ms maxInterval=45.9ms pacingMisses=0 maxStartLate=4.8ms avgStartLate=0.5ms late>25ms=0 maxDecode=7.7ms`；休眠期间仍保持此前约 3 MB 工作集。去除 `MF_LOW_LATENCY` 的对照实验未消除偶发长尾（仍出现 59.9 ms 间隔、55 ms 解码往返），反而增加活动内存并将 CPU 采样提高到约 4.74%，因此保留低延迟模式并采用预取吸收抖动。

### 附带修复：设置面板打开时的 300 ms 同步卡顿

复测中打开设置面板时，旧实现会在 UI 线程同步调用 Shell 缩略图提取，日志出现 `maxInterval=301.5ms maxStartLate=356.5ms maxDecode=170.6ms`。现改为工作线程提取，经 `WM_APP+15` 回传 `HBITMAP`，请求代次过期或面板隐藏则丢弃，UI 线程只做最终 GDI+ 转换。复测：首次打开仍有约 30 ms 的一次性窗口创建/绘制开销（对应一个 71.1 ms 间隔、29.7 ms 迟到），之后连续循环为 `maxInterval=42.6–47.5ms pacingMisses=0` 并稳定在约 43 ms；暂停/继续/适配按钮点击往返实测 19–46 ms，暂停前循环为 `frames=104 avgInterval=41.7ms pacingMisses=0 maxStartLate=1.2ms`，缩略图正常显示。

60 FPS→24 上限与 30 FPS→24 上限回归：分别约 3 秒呈现 72 帧/丢弃约 108 帧、4 秒呈现 96 帧/丢弃 24 帧，迟到 >25 ms 为 0；核心节奏测试 291 项全部通过。

## 电池供电下打开不播放的修复（2026-12-19）

用户现场日志与当时配置：

```text
video_path=%USERPROFILE%\Videos\rocket_ai_demo.mp4
pause_on_battery=1   pause_when_occluded=1   auto_start=1
fps_cap=60   fit_mode=center

Engine: decision 0 -> 0 (使用电池 · 已暂停)
VideoPlayer: primed ts=0.083s -> state=3
Engine: userPaused=1
Engine: userPaused=0
Engine: decision 0 -> 0 (使用电池 · 已暂停)
Engine: hibernate at 0.083s (releasing decoder, swapchain and D3D device)
```

同时用 WMI `root\wmi:BatteryStatus` 确认 `PowerOnline=False, Discharging=True`，剩余电量约 52%。因此画面停在首帧的直接原因是“使用电池时自动暂停”策略正常工作，而这次打开没有给它覆盖入口。进一步检查发现按钮语义有缺陷：界面与托盘文案只依据 `UserPaused`，电池策略暂停时 `UserPaused=false`，按钮却显示“暂停播放”；实际点击第一次把 `userPaused` 设为 true（变成手动暂停），第二次设回 false 后又回到电池暂停。用户想“继续播放”时，这个按钮仍停留在暂停状态。

修复内容：

1. `WallpaperEngine` 增加会话级 `batteryOverride_`。开启后调度输入按插电、忽略电池/节电自动暂停；仍遵守遮挡、锁屏、息屏、挂起、手动暂停。电源在线状态变化或用户重新打开“使用电池时自动暂停”开关时自动清零；配置中的开关值保持原样。
2. 可见手动启动（无 `--autostart`）、成功选择/拖入视频、点击“继续播放”会开启覆盖。静默自动启动继续遵守配置。
3. 设置窗口按钮及托盘菜单的图标、文案改为依据真实 `Status.shouldPlay`；继续动作先解除手动暂停，若仍因电池/节电暂停，则开启覆盖后再恢复。重新开启电池暂停开关会清除覆盖并按配置暂停。

最终构建在当前电池放电状态、保持用户原始配置（`pause_on_battery=1`、`auto_start=1`、60 FPS 上限、居中）下实测：

| 路径 | 实测日志与结果 |
| --- | --- |
| 手动可见启动 | `Engine: battery override=1`；测试窗口最初遮挡时 `decision 0 -> 1 (正在播放)` 后因遮挡休眠，移开遮挡后 `wake from hibernate` → `opened` → `decision 0 -> 1 (正在播放)`；完整循环 `frames=241 avgInterval=41.7ms maxInterval=43.4ms pacingMisses=0 maxStartLate=2.4ms late>25ms=0`，期间配置仍为 `pause_on_battery=1` |
| 静默 `--autostart` 后打开设置 | 初始仍按配置 `decision 0 -> 0 (使用电池 · 已暂停)`、`primed ... state=3`；截图确认状态胶囊“使用电池 · 已暂停”、电池暂停开关为开、按钮显示带播放三角的“继续播放” |
| 在上一行状态点击“继续播放” | `Engine: battery override=1`、`VideoPlayer: resume`、`decision 0 -> 1 (正在播放)`；随后循环 `frames=240 avgInterval=41.7ms maxInterval=44.8ms pacingMisses=0 maxStartLate=3.6ms late>25ms=0`，配置文件中的 `pause_on_battery` 保持 1 |
| 连续点击“使用电池时自动暂停”开关 | 第一次 `pause_on_battery=0`，继续播放；第二次 `pause_on_battery=1`，日志 `Engine: battery override=0` → `VideoPlayer: pause` → `decision 1 -> 0 (使用电池 · 已暂停)`，恢复原始设置 |

说明：真正插拔电源适配器触发的在线状态变化在本次自动验证中未物理执行；清零逻辑接线于 `RefreshPowerStatus`。重新选片/拖入与手动启动共用 `SetBatteryOverride(true)`，本次端到端实测覆盖了手动启动和“继续播放”两条入口。

### 再次双击已有实例时的可见激活（同一现场追加）

用户复测时已把“使用电池时自动暂停”和“桌面被遮挡时自动暂停”都关掉；现场日志显示新进程 `startHidden=0`、`battery override=1`，并且已经连续输出 `loop presented=482/723/964/1206`，09:35:55/56 两次按钮点击也正常产生手动暂停/恢复。引擎实际在播放，但另一个最大化应用占住前台时，已有实例的设置窗口可能停在其后；再次双击 `LiteWall.exe` 时，第二实例只调用 `PostMessage(WM_APP_SHOW_SETTINGS,0,0)`，既有实例的 `SetForegroundWindow` 受前台锁影响，用户看到的是“没有任何反应”。

修复：第二次可见启动在 `main.cpp` 中先 `AllowSetForegroundWindow(existingPid)`，再发送 `WM_APP_SHOW_SETTINGS(wParam=1)`；既有实例收到后开启 `batteryOverride`，`ShowSettings` 将面板短暂置顶再恢复普通层级，并调用 `BringWindowToTop/SetForegroundWindow`。只有原进程持有解码器与桌面表面，第二进程记录 `manual activation forwarded to existing instance` 后退出。

终版在电池放电、测试配置 `pause_on_battery=1`（其余路径不变）下验证：

```text
（--autostart 首实例）
Engine: decision 0 -> 0 (使用电池 · 已暂停)
VideoPlayer: primed ts=0.083s -> state=3
（第二次可见启动）
LiteWall: manual activation forwarded to existing instance pid=11232
Engine: battery override=1
VideoPlayer: resume
Engine: decision 0 -> 1 (正在播放)
```

激活后 `GetForegroundWindow()` 的类名为 `LiteWall.Settings`，桌面只保留一个 `LiteWall` 进程（WS 约 105 MB，正在解码）。从暂停图标切回播放的首个交界出现一次 78.1 ms 间隔（其中解码/恢复调度约多 36 ms），随后进入正常循环；激活窗口的首次绘制与恢复首帧共用 UI 线程，属于一次性启动开销。测试结束后已恢复用户当前配置（`pause_on_battery=0`、`pause_when_occluded=0`、`auto_start=1`、`fps_cap=60`、`fit_mode=center`）。

## 节能否决复查与系统停顿后的时间线重同步（2026-12-19）

用户再次反馈“没有反应，怀疑节能代码”。现场 `pause_on_battery=0`、`pause_when_occluded=0`、`auto_start=1`；`GetSystemPowerStatus` 与 WMI 显示电池放电、电量约 18%、`SystemStatusFlag=0`（节电模式关闭），活动电源方案为 Performance。09:40:28 的会话日志显示手动启动后 `battery override=1`、`opened`、`decision 0 -> 1 (正在播放)`，随后出现 `loop presented=241/482/723/964/1206/1446/1687/1928`，**全程没有 battery/BatterySaver/occluded/pause/hibernate 判定**，直到 09:41:55 正常退出。也就是说，该配置下节能状态机没有把播放拦住，视频线程已经解出了全部帧。

但该日志暴露了另一个现场问题：Windows 短暂把进程挂起或调度饥饿后，日志出现 `interval=1062.4ms startLate=1021.2ms`，并且整轮 `avgStartLate=79.6ms、late>25ms=43`。旧时间线以挂起前的墙钟为锚，恢复后把队列里的旧帧逐个立即呈现以追赶，结果一次系统停顿演变成一整段快速补帧和持续迟到——用户感知就是仍然卡顿或像没有正常播放。模拟同一现象（`NtSuspendProcess` 暂停进程 1.2 秒）可稳定复现：

| 指标 | 修复前 | 加入重同步后 |
| --- | --- | --- |
| 恢复时的真实停顿 | `interval=1224.0ms`，`startLate=1182.9ms` | `interval=1215.5ms`，`startLate=1174.4ms` |
| 日志 | 无重锚，之后连续补帧 | `timeline resync after stall=1133.4ms ts=5.542s` |
| 该循环 `avgStartLate` | **73.7 ms** | **5.4 ms** |
| 该循环 `late>25ms` | **29 帧** | **1 帧**（仅被挂起跨过的帧） |
| 紧接的下一循环 | — | `frames=241 avgInterval=41.7ms maxInterval=42.9ms pacingMisses=0 late>25ms=0` |

实现：`ShouldResyncAfterStall(lateness, 1000/fpsCap)` 在迟到量超过 `max(80 ms, 2×上限间隔)` 时，把当前排队样本设为新 `baseMedia_`、把当前时刻设为 `baseWallMs_` 并重置节流槽位。这样只承受一次真实停顿，后续恢复源帧间隔，不再按旧墙钟连续快进追赶。核心单测增加 4 个断言，总计 295 项通过。

### 节能状态机逐项实测（终版）

| 条件 | 结果 |
| --- | --- |
| 用户当前配置（电池暂停关、遮挡暂停关） | 手动启动 `battery override=1`，连续循环；静置播放周期 `maxInterval=42.3–43.6ms、pacingMisses=0、late>25ms=0`；模拟系统挂起后的连续两个循环均 `pacingMisses=0`、`maxInterval=42.9/42.7ms` |
| 电池自动暂停开 + `--autostart`（先前实测，激活逻辑未变） | 首实例按策略显示“使用电池 · 已暂停”；第二次可见启动转发激活，`battery override=1 → resume → 正在播放`，前台为 `LiteWall.Settings`，仅一个进程 |
| 桌面遮挡自动暂停开（终版复测，`pause_on_battery=0`） | 隐藏其他窗口后 `wake from hibernate → decision 0 -> 1 (正在播放)`；最大化 DSH 完全覆盖后 `hibernate at 4.375s`、`idle working set trimmed`、`decision 1 -> 0 (桌面被遮挡 · 已暂停)`；移除遮挡后 `wake from hibernate at 4.375s → resume seek to 4.375s → primed`，随后完整循环 `frames=241 avgInterval=41.7ms maxInterval=43.0ms pacingMisses=0 maxStartLate=2.3ms late>25ms=0 avgDecode=2.0ms maxDecode=4.6ms` |
| 真实电池供电、手动打开 / 继续按钮 | 现场与复测均 `battery override=1` 并播放；保持 `pause_on_battery` 原值 |

结论：当前配置下播放被节能策略暂停的情况与现场日志不符；真正需要修复的是进程被系统暂停/调度饥饿后的追赶逻辑。终版只让真实停顿影响一帧，随后立刻回到正常 24 fps 节奏；遮挡节能模式的休眠与唤醒也保持了此前约 3 MB 休眠占用和唤醒零错误节奏。用户当前配置保持 `pause_on_battery=0`、`pause_when_occluded=0`、`auto_start=1`、`fps_cap=60`、`fit_mode=center`。

## raised 桌面表面不可见与分层合成修复（2026-12-19 最终根因）

用户报告“打开后还是看不到播放，是不是有冲突”。现场进程为 `build\LiteWall.exe`（与 dist 哈希同为修复前 `496640` 版），13:11:26 手动启动，日志明确 `battery override=1 → opened → decision 0 -> 1 (正在播放)`，到 13:13 已累计 `presented=2410`，没有电池、手动、遮挡或休眠暂停。配置为 `pause_on_battery=0`、`pause_when_occluded=0`、`fps_cap=60`、`fit_mode=center`，电源已插电（AC=1、充电中）。

### 不是节能暂停，也不是第二套动态壁纸在运行

- **屏幕像素证据**：间隔 1.2 秒抓取两张 2560×1600 全屏图，视频候选区域 `(640,440)–(1400,1160)` 的差异为 `meanAbs=0.0、changed>8=0/547200、max=0`；整屏同样没有任何变化。日志在呈现、桌面却是静止的。
- **静止图归属**：把屏幕中心 `(860,465,839,670)` 与系统注册表静态壁纸 `%USERPROFILE%\Pictures\Wallpapers\rocket.png` 逐像素比较，**99.97% 像素完全相同**，平均绝对差仅 0.00376。屏幕上看到的“火箭”是静态壁纸，尺寸 839×670，并非 LiteWall 的 1280×720 视频画面。
- **排除静态图覆盖测试**：临时通过 `SystemParametersInfo(SPI_SETDESKWALLPAPER)` 把系统壁纸设为纯黑 2560×1600；间隔 1.2 秒两张截图仍完全无变化，视频区域纯黑。随后立即恢复原静态壁纸，注册表值恢复为 `%USERPROFILE%\Pictures\Wallpapers\rocket.png`。
- **桌面层级**：`Progman`（0x10340）样式 `ex=0x200080`，即带 `WS_EX_NOREDIRECTIONBITMAP`；`SHELLDLL_DefView`、`SysListView32` 是其可见子窗口；LiteWall 表面窗口 `LiteWall.Surface`（0x605b0）也在 Progman 下且 `vis=True`，但样式 `style=0x54000000 ex=0x0`。普通重定向子窗口挂在这种 Progman 下不会进入桌面合成，日志里的 `Present` 成功只代表提交到自己的交换链。
- **冲突软件检查**：系统确有 ASUS `Aura Wallpaper Service`（PID 6164，服务运行中）、`0dcloudService`（PID 6012）在运行；但没有任何 Aura 用户会话渲染器、WebView 壁纸子进程或 Aura 桌面窗口，只有空闲服务本身；进程表中只有 1 个 LiteWall，未见 Wallpaper Engine、Lively 等第二套动态壁纸。当前不可见由 LiteWall 自身窗口缺少 raised 桌面要求的分层属性造成，静态壁纸只是被显示出来的系统背景。

### 修复

`desktop_host.cpp::CreateWallpaperWindow` 在 `placement.topology == L"raised"` 时以 `WS_EX_LAYERED` 创建 `LiteWall.Surface`，创建后调用 `SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA)`，再按原逻辑放到 `SHELLDLL_DefView` 下方并绑定 DirectComposition 目标。经典 WorkerW 拓扑保持原样。修复后实际窗口样式 `style=0x54000000 ex=0x80000`（含 `WS_EX_LAYERED`）。

### 终版实测：真正可见且运动

| 模式 | 两张相隔 1.2 秒截图的像素变化（阈值 >8） |
| --- | --- |
| 居中 1280×720，用户当前配置 | 视频左半区 `(640,440)–(1400,1160)`：**105,559 / 547,200 像素变化**，平均绝对差 4.24，最大通道差 217；中央候选区共 **196,885 / 960,000** 像素变化；视频外左侧桌面 0 变化 |
| 铺满裁切（临时切换验证） | 左上区域 `(80,300)–(500,1100)` **149,948 / 336,000** 像素变化（均差 9.43）；右上 `(2100,300)–(2500,1100)` **153,799 / 320,000**（均差 9.60）；顶部中央 **23,353 / 119,000**（均差 5.55）。整屏都在变化，确认不是居中小窗口或静态壁纸 |
| 同次日志 | `cycle[loop] frames=241 avgInterval=41.7ms maxInterval=42.7ms pacingMisses=0 maxStartLate=1.4ms late>25ms=0 avgDecode=0.8ms maxDecode=4.7ms` |

桌面截图现在能看到明显大于静态图的 1280×720 视频画面，且在静置播放时像素持续变化。测试结束后已恢复用户配置 `pause_on_battery=0`、`pause_when_occluded=0`、`auto_start=1`、`fps_cap=60`、`fit_mode=center`；静态壁纸文件与注册表路径均保持原值。

**更正说明**：此前若干轮只凭日志 `presented`、交换链创建成功或未区分静态背景的截图判断“已播放”，那些结论不成立；窗口可见与交换链提交成功并不代表桌面合成层真正显示。判断播放以“视频专属区域在时间上的像素变化”为准，本节结果取代旧截图运动结论。逻辑测试仍为 295 项全部通过。

## 重启后自动启动仍不可见：必须挂入 shell 子 WorkerW（2026-12-19 最终修复）

重启后的现场：13:21:15 `dist\LiteWall.exe --autostart` 由系统启动（PID 27932），配置不暂停、已插电；日志 `topology=raised parent=0x10222`、`VideoSurface: created hwnd=0x706c8`、`decision 0 -> 1 (正在播放)`，累计 `presented=2651`，无任何节能暂停。桌面表面窗口 `LiteWall.Surface` 确实为 `ex=0x80000`（`WS_EX_LAYERED`），但重新抓取暴露桌面后的两帧，视频区域仍 `changed>8=0/547200`；手动重启同一新版进程（PID 27280）同样静止。说明“给 Progman 直接加 layered 子窗口”只在上一次会话中暂时可见，**重启后系统重绘桌面时仍被 DWM 壁纸层盖住**。

### 根因与验证实验

- 重启后注册表静态壁纸被清空（`WallPaper=""`、`WallpaperStyle=10`；Aura 服务仅空闲进程 PID 6184，无壁纸渲染器），桌面为黑色。临时用 `SystemParametersInfo` 设置纯绿静态壁纸，像素 `(300,300)` 显示 `(0,180,0)`；把 `LiteWall.Surface` 通过 `SetWindowPos(HWND_TOP)` 提到 `SHELLDLL_DefView` 之上，绿色仍覆盖整个屏幕。可见宿主层级本身不对，继续增加 layered 属性仍不会越过系统壁纸层。
- 发送旧的 `0x052C(0xD,1)` 在本机不会产生可见宿主；发送 **`0x052C(wParam=0, lParam=1)`** 后，Progman 下立即出现 `WorkerW`：`0xA06C8`、`vis=True`、覆盖全屏（客户端 2048×1280，125%DPI）、样式 `0x58000000`，位于 DefView 与 LiteWall.Surface 之间。它正是 shell 用来绘制桌面背景的 raised 子宿主。
- 将现有 `LiteWall.Surface` 用 `SetParent(surface, 0xA06C8)` 移入该 WorkerW（`SetParent` 返回原父 Progman，成功），保持渲染代码原样，紧接着两帧视频区域变为 **100,302 / 547,200** 像素变化、平均绝对差 4.196、最大通道差 223；视频外桌面区域 0 变化。由此确认正确的父窗口是 **Progman 下的可见全尺寸 WorkerW**，并非 Progman 本身。

### 代码修复

`ProbeDesktop` 的 raised 分支先发送 `SendMessageTimeoutW(progman, 0x052C, 0, 1, ...)`，随后在 Progman 的直接子窗口中查找类名 `WorkerW`、可见且尺寸至少为虚拟屏幕 90% 的窗口（找不到时以 40 ms 间隔最多重试 6 次）。找到即设为 `parent`、`belowDefView=false`、`topology=raised-workerw`；未能创建时保留 Progman + layered 回退。`CreateWallpaperWindow` 对 `raised` 与 `raised-workerw` 都创建 `WS_EX_LAYERED` 表面并设置 alpha=255；`OnTimer` 原有的拓扑/父窗口探测会在 Explorer 重建 WorkerW 后自动重挂。

### 终版实测

| 启动方式 | 日志/父窗口 | 相邻 1.2 秒视频区域（640,440）–（1400,1160） |
| --- | --- | --- |
| 手动启动 build | `topology=raised-workerw parent=0xa06c8`，`decision 正在播放`，`primed` | **92,026 / 547,200** 像素变化 >8，平均绝对差 3.607，最大 181；左侧非视频桌面 0 变化 |
| `--autostart` 静默启动（复现开机路径） | `startHidden=1`，同一 `raised-workerw` 父窗口、`primed` | **251,951 / 547,200** 像素变化 >8，平均绝对差 12.425，最大 246；左侧非视频桌面 0 变化 |
| 流畅度日志 | `cycle[loop] frames=241 avgInterval=41.7ms maxInterval=42.5ms pacingMisses=0 maxStartLate=1.0ms avgStartLate=0.4ms late>25ms=0` | 完整循环正常 |

测试期间验证了旧宿主失效、新宿主在静默自动启动下真实可见；最终便携包与 build 哈希一致。逻辑测试仍为 **295 项全部通过**。此前“直接挂 Progman + layered 即最终修复”的结论被本轮重启场景取代，以本节与终版构建为准。

## 尚未覆盖的项目

- 真实拔掉电源、电池节电模式、息屏、锁屏、休眠/唤醒的整机联动：节能判定逻辑由单元测试覆盖，电源/会话通知回调与不可见休眠路径已接线；本次自动验证在插电且未锁屏的会话中，以最大化窗口遮挡触发休眠/唤醒。
- 低端核显、Intel/AMD 集显上的功耗与内存数字。
- 经典 WorkerW 拓扑（Windows 10、Windows 11 23H2 及更早）的实机挂载。
- 真实结束并重启 `explorer.exe`；用 `TaskbarCreated` 消息与重附着代码路径替代验证。
- HEVC/AV1/MPEG-2/WMV/MOV 等其余编码组合的矩阵测试。
- 长时间（数小时）稳定性与多显示器不同 DPI 的组合。

以上项目在 README 的能力边界中同步标明，未当作已验证能力对外声明。
