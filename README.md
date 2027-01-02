# PianoBridge

> 当前为 `experiment/fp40` 实验分支。针对 Roland Digital Piano 与默认 SHINE 耳机实测，保留原界面和便携配置。参阅[实琴优化报告](fp40/REPORT.md)和[复现指南](fp40/README.md)。下方常规性能报告为 main 基线。

Windows x64 便携式电钢琴监听工具。把钢琴的 USB 立体声音频送到 Windows 默认多媒体输出，同时显示左右电平、88 键、力度和延音踏板。音频和 MIDI 可独立使用。

![PianoBridge 在 Windows 11 上的初始界面](screenshots/light.png)

## 使用

1. 将 `PianoBridge.exe` 放在可写目录。切换版本前，先从托盘退出旧实例。
2. 选中钢琴的 USB **录音端点**。程序独占该输入，其他应用仍可在系统默认输出播放。调整音量或切换耳机请使用 Windows。选错麦克风可能引起声学反馈。
3. 选择 MIDI 输入。力度显示各通道当前按下琴键的最大值，松开全部琴键后归零。延音踏板单独显示最近的 CC64 原值（0～127）。
4. 任一输入选择「关闭」即释放对应设备。选择会保存到 EXE 同目录的 UTF-8 `config.ini`，下次启动自动恢复。退出后移走配置文件即可重置。

点击 ×、最小化或按 Alt+F4 都会隐藏到托盘，监听继续，界面停止绘制。单击托盘图标或再次打开 EXE 可恢复同一窗口。完全退出请右键托盘图标选择「退出」。窗口跟随系统主题，优先使用硬件渲染，动画跟随显示器刷新节奏。

## 设备要求与常见问题

- **无独占双声道**。输入必须支持 WASAPI 独占、事件驱动的双声道整数 PCM，支持 16、24、24 位装入 32 位容器及 32 位。共享混音格式显示双声道也可能不支持独占双声道。播放端点、单声道输入和共享采集均不可用。
- **设备占用或禁止独占**。关闭其他正在采集该音频端点的程序，检查 Windows 录音设备的独占权限，重新选择输入。
- **无输出或时序不稳定**。默认多媒体设备须支持至少两个声道及 IAudioClient3 共享播放。程序会跟随默认输出和设备连接变化。试采失败或持续失约时停止音频，检查 USB 连接和驱动后重新选择输入。
- **其他程序要使用 MIDI**。在支持 Windows MIDI Services 多客户端共享的系统中，让各程序直接选择同一物理输入。PianoBridge 仅通过 WinMM 监听，不发送或改写消息，也不创建虚拟端口。若驱动不允许共享，关闭这里的 MIDI 即可。

应用内部单位增益，保持左右声道独立，不加音色处理。设备时钟同步使用线性相位 FIR 异步重采样。系统混音、音量和端点效果仍可能改变最终声音。已在 FP-40 上验证独占双声道连接和连续采集，测量条件见 [性能报告](BENCHMARKS.md)。

## 构建与诊断

Linux 需要 CMake ≥ 3.20、Ninja、支持 C++20 的 GCC 和 x86-64 MinGW-w64 POSIX 工具链（含 windres）。

```sh
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

只需复制 `build/PianoBridge.exe`。也可在 Windows 使用 `tools/deploy.ps1 -Remote user@host -Project projects/piano_bridge` 对已配置的远端工作树增量构建、部署并探测设备。

```text
PianoBridge.exe --probe devices.txt
PianoBridge.exe --monitor 0 10 audio.txt
PianoBridge.exe --midi 0 10 midi.txt
```

后两条使用探测结果中的音频 `in` 或 `MIDI in` 编号和秒数。探测只列出驱动声明的格式。音频诊断会实际独占输入并向默认输出提交静音，运行前请释放该输入。CLI 可与 GUI 独立运行，报告写入最后指定的文件。
