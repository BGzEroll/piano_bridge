# PianoBridge · 第二轮连续相位实验

**本分支的候选版仅支持 WASAPI 独占立体声录音和默认共享播放。** 不提供回环输入、单声道或共享采集回退。设备不符或持续失约时停止监听。CLI 使用 `--probe 文件`、`--monitor 录音编号 秒数 文件` 或 `--midi 输入编号 秒数 文件`。测试器的回环和分包扫描仅用于实验。

[第二轮工程报告](lab2/REPORT.md) · [第二轮构建与复现](lab2/README.md) · [第一轮存档](lab/REPORT.md)

以下保留历史说明，其中回环、自动回退、原始部署命令与 Release 链接仅适用于旧版本。当前实验没有发布。

---

# PianoBridge · 音频延迟实验分支

本分支基于 v0.3.0，尚未合入主线，不提供正式 Release。请先看 [中文技术报告](lab/REPORT.md)、[构建、部署与原始数据](lab/README.md)。实验引擎会对选择的录音端点尝试独占采集，可能暂时占用该端点。播放始终共享。下文的发行版下载和旧报告均指稳定版。

便携式 Windows x64 音频监听与 MIDI 输入监视器。直接播放乐器 USB 录音端点的 PCM，始终共享 Windows 默认多媒体输出。无需软音源、安装程序或附加 DLL。

[下载稳定版 PianoBridge.exe](https://github.com/BGzEroll/piano_bridge/releases/latest/download/PianoBridge.exe) · [v0.3.0 实测结果与计时口径](BENCHMARKS.md)

![Windows 实机界面，X41Q 回环和 MIDI 输入已打开](screenshots/running.png)

## 使用

1. 把 EXE 放入可写目录。选择钢琴的 USB **录音输入**即可监听。标有「回环」的是其他播放端点。默认输出从回环列表排除，如 Windows 后续切换到所选回环源，程序会暂停此路径。注意避免麦克风与扬声器间的声学反馈。
2. 独立选择 MIDI 输入。键盘显示按下的音符，力度取所有通道中仍按下的音符的最大力度。全部松开时显示 0，踩延音踏板也一样。短促击键会短暂点亮。踏板显示最近一次 CC64 的原始值（0～127），不会随时间衰减。任意一项选「关闭」即可释放相应端口。两项互不依赖。
3. 点击减号、× 或按 Alt+F4 都会隐藏到托盘，音频和 MIDI 继续运行。单击托盘图标或再次打开 EXE 恢复窗口。完全退出请右键托盘图标选择「退出」。键盘操作支持 Tab、方向键、回车和 Esc。
4. 音量使用 Windows 音量混合器调整。应用内部为单位增益。配置仅在选择设备时保存到 EXE 旁的 UTF-8 `config.ini`。退出后移走文件可重置。升级自 v0.1.0 时沿用已启用的输入，旧输出、增益、缓冲和路由设置不再生效。

从旧版升级时，请先退出旧的托盘实例，再运行新版。同一 Windows 登录会话内，多次打开 v0.3.0 只唤回一个 GUI。CLI 可以独立运行。

### 渲染

优先用 Direct3D 11 硬件设备、Direct2D 和 DXGI 翻转交换链。动画按当前窗口所在输出的呈现节奏更新，插值与衰减按实际经过时间计算。静止时按需重绘，托盘隐藏时不提交帧。硬件初始化失败时自动使用软件渲染。

### MIDI 共享

在 Windows MIDI Services 提供多客户端访问时，PianoBridge、Pianoteq 等分别打开同一物理输入。已在用户机器上验证与 Vienna Synchron Pianos 同时接收同一物理输入。程序通过 WinMM 监听 MIDI 1.0 短消息，不发送消息、不创建虚拟端口。旧驱动如不能共享，先关闭 PianoBridge 的 MIDI 输入。VRChat 可通过 [启动参数](https://docs.vrchat.com/docs/launch-options) `--midi=Piano` 匹配唯一端口名片段。端口名称重复时需核对选择。

### 界面预览

下图为 Windows 测试构建实拍。主题、音符和电平通过测试程序注入，便于复查显示效果。发布版跟随系统主题。

![浅色](screenshots/light.png)
![深色](screenshots/dark.png)
![松开全部琴键后，力度为零，踏板仍为 82](screenshots/pedal.png)

## Linux 构建

Debian 13，C++20，MinGW-w64 POSIX。Windows 只需要 `build/PianoBridge.exe`。

```sh
sudo apt install git cmake ninja-build g++ g++-mingw-w64-x86-64-posix
git clone https://github.com/BGzEroll/piano_bridge.git
cd piano_bridge
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build
x86_64-w64-mingw32-objdump -p build/PianoBridge.exe | grep 'DLL Name'
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux
build-linux/sim 3600
build-linux/response
cmake --build build --target midi_state midi_shared loopback
```

最后三个目标仅用于验证。使用用户目录解包的工具链时，把其 `usr/bin` 加入 PATH，并确保 windres 能找到 `x86_64-w64-mingw32-gcc`。

## 部署与测量

在 Linux 配置好构建目录，单独复制 [部署脚本](tools/deploy.ps1) 到 Windows，在登录桌面的 PowerShell 中执行。脚本通过 SSH 发起增量构建，下载单 EXE 并把测量报告回传至开发机项目的 `results/`。不提供源名称时仅枚举设备。

```powershell
.\deploy.ps1 -Remote user@host -Project projects/piano_bridge
.\deploy.ps1 -Remote user@host -SourceName 'Steam Streaming Speakers' -Seconds 60
```

也可在 Windows 命令提示符中直接运行。先探测，编号仅为示例，插拔后可能变化。GUI 不生成日志，CLI 覆盖指定的报告文件。

```bat
start /wait PianoBridge.exe --probe devices.txt
start /wait PianoBridge.exe --bench 3 60 bench.txt
start /wait PianoBridge.exe --monitor 0 60 monitor.txt
start /wait PianoBridge.exe --midi 0 30 midi.txt
midi_state.exe
midi_shared.exe 0 30
loopback.exe 4 30
```

- `--bench` 只接受非默认播放端点。向该端点生成微弱 997 Hz 信号，并把整个端点的回环混音送往默认输出。选择空闲测试设备。返回成功后仍需检查异常计数。
- `--monitor` 可用真实录音输入，静音提交，不保存音频。`--midi` 仅读取指定 MIDI 输入，记录数量和最后一条短消息。
- `midi_state` 在进程内验证和弦、多通道、短击、复位及连续踏板，不打开真实设备。
- `midi_shared` 用两个独立输入句柄比较同一时段接收的数量和顺序摘要。测试时需弹奏或操作踏板。无输入显示 unobserved。
- `loopback` 要求两端均为 48 kHz。先在 GUI 选中测试播放源的回环，保持其运行，再执行测试器。测试器向同一源发出低电平短扫频，分别在源与默认输出的数字回环匹配时间戳。其他播放内容可能干扰识别。

## 范围

支持共享混音格式 F32、S16、S24、S32。单声道复制到左右声道，多声道使用前两路，额外输出置零。设备通知触发重新枚举。音频线程通过 MMCSS、WASAPI 事件和高精度截止计时器工作。

FP-40 到货后需核实 USB 模式、录音端点、回送声和采样率，做持续弹奏、热插拔、睡眠恢复及默认输出切换测试。核验多客户端同收、连续踏板、Pianoteq 和 VRChat，最后用同步外部录音或示波器测量琴线出与耳机输出、击键与耳机输出的延迟。
