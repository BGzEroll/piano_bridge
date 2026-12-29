# PianoBridge

Windows x64 原生 USB 音频监听和 MIDI 路由工具。把乐器的录音端点送入耳机或音箱，播放走 WASAPI 共享模式，可与其他应用共用输出。程序不合成琴声。

[下载便携版](https://github.com/BGzEroll/piano_bridge/releases/latest/download/PianoBridge.exe) · [性能与验证范围](BENCHMARKS.md)

## 使用

1. 把 `PianoBridge.exe` 放在可写目录，双击打开。首次启动时音频和 MIDI 都关闭。
2. 选择琴的 USB **录音输入**，输出选系统默认或指定耳机，按「启动音频」。先调低桥接音量。带「回环」标记的端点用于转接另一个播放设备，禁止回送同一端点。避免麦克风和扬声器形成声学反馈。
3. 先试自动档。2 ms 是额外抗抖余量，总延迟还取决于设备周期、包到达时间、滤波器和播放队列。出现欠载可试 5 ms 或系统默认档。1.2 ms 属于实验设置。
4. 独立选择 MIDI 输入和一个或多个输出，再启动 MIDI。输出留空可只监测。保留通道、力度、零力度 Note On、连续 CC64 和其他原始短消息。停止时释放路由中仍按下的键和延音。避免用同一虚拟线缆构成 MIDI 回路。
5. 关闭窗口后继续在托盘运行，双击图标返回，右键可退出。设备和启停状态保存在 EXE 同目录的 UTF-8 `config.ini`。退出程序后移走该文件即可重置。已启动的设备掉线时会尝试重连，手动更换端口前先停止相应功能。

Windows MIDI 服务允许多客户端的端口可供其他软件直接打开。需要转发时，选系统已提供的虚拟 MIDI 输出，在接收端选对应输入。例如 [VRChat 启动参数](https://docs.vrchat.com/docs/launch-options) `--midi=Piano` 会按名称片段匹配，应使用唯一名称。程序不安装驱动、不创建虚拟端口，不要求额外 MIDI 组件才能使用音频功能。

## 实现与边界

- 一个 MMCSS 事件线程等候采集和播放信号，两个环形缓冲游标由同一线程持有。数据路径预分配，无互斥锁、文件写入或界面调用。输入以设备混音格式采集，输出优先尝试 [IAudioClient3](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient3-initializesharedaudiostream) 最小共享周期，无法启用时使用普通共享模式。独占格式只探测，不占用输出。
- 以最后一包到达时间补偿周期性水位波动，低通后用 PI 估计速率修正。512 相 Blackman 窗 sinc 插值，基准 96 抽头，降采样时按比例加长。设备时钟相对 QPC 的观测和 PI 实际修正值分开显示。
- 支持浮点 32 位和有符号 16/24/32 位 PCM。监听单声道或前两路，多声道输出只写前两路，其余静音。没有多通道矩阵。MIDI 采用 WinMM，回调写入预分配队列，每个目标独立按序发送。支持 SysEx 缓冲转发，未验证实体设备的长报文。MIDI 按端口名恢复，同名端口需人工核对。

## Linux 构建

在 Debian 13 上使用 CMake、Ninja 和 MinGW-w64 POSIX 工具链。Windows 主机无需编译工具。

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
```

正式产物仅需复制 `build/PianoBridge.exe`。开发机若采用用户目录解包的交叉工具链，先将其 `usr/bin` 加到 PATH，确保 windres 能调用 `x86_64-w64-mingw32-gcc`。

## Windows 实测

可只复制 `tools/deploy.ps1` 到已登录桌面的 Windows 主机。先在 Linux 上完成上述 CMake 配置。PowerShell 脚本从 Windows 经 SSH 发起增量构建、下载、测试并回传报告到开发机项目的 `results/`。不指定设备名时只枚举。

```powershell
.\deploy.ps1 -Remote user@host -Project projects/piano_bridge
.\deploy.ps1 -Remote user@host -SourceName 'Steam Streaming Speakers' -OutputName 'SHINE' -Seconds 60
```

也可在命令提示符执行以下命令。编号仅为示例，每次先看探测结果，设备插拔后重新确认。最后一个参数为报告路径。测试模式覆盖指定报告，正常 GUI 不写日志。

```bat
start /wait PianoBridge.exe --probe devices.txt
start /wait PianoBridge.exe --bench 3 2 60 2 1 bench.txt
start /wait PianoBridge.exe --monitor 0 2 60 2 1 monitor.txt
start /wait PianoBridge.exe --midi 0 30 midi.txt
```

- `--bench` 参数依次为虚拟播放源编号、输出编号、秒数、额外余量毫秒、快速模式（1 或 0）。向源发送 997 Hz 测试信号，桥接增益 0.001。**源必须选专用虚拟设备**，不要把测试信号直接送往扬声器。退出码 0 代表测到了信号，仍需查看异常计数。
- `--monitor` 参数相同，可选真正录音输入，静音输出，不生成测试音，不保存音频。只在 `--bench` 模式统计信号 RMS。
- `--midi` 参数为输入编号、秒数和可选的多个输出编号。只监测时省略所有输出编号。
- 在 Linux 运行 `cmake --build build --target midi_loop` 可另建测试器。Windows 准备三条各有同名输入输出的独立虚拟线缆，执行 `midi_loop.exe "测试源" "目标A" "目标B"`。仅传虚拟线缆名，测试器发送 24,000 条消息并对两个回环输入逐条核验。

## FP-40 到货后

先确认实际 USB 模式、驱动、音频端点及通道布局。检查直采是否混入电脑回送声，核对音量、左右声道、音色和削波。记录默认周期与最小共享周期，长时间并发播放并测试热插拔、休眠恢复和默认输出切换。分别验证不同力度、快速同音、连续踏板、真实多客户端、软音源和 VRChat 收发。用同步外部录音或示波器测量按键或琴线出与耳机输出的时间差，分别报告整机延迟和桥接增量。

