# PianoBridge

Windows x64 电钢琴监听工具。音频通过 **ASIO4ALL** 读取 Roland Digital Piano 的 USB 立体声 PCM，用 Windows 默认多媒体设备共享播放。WinMM MIDI 监听可独立使用。

![PianoBridge 实机界面](screenshots/light.png)

## 使用

1. 将 `PianoBridge.exe` 放在可写目录。升级前从托盘退出旧版。需要音频监听时，先安装带 x64 接口的 [ASIO4ALL](https://asio4all.org/2-22/)，本机验证版本为 2.22。程序不包含安装包，不会安装或升级驱动。
2. 接入钢琴，在「音频输入」选中 Roland Digital Piano 线路。程序自动配置该设备的两个 ASIO 输入，不需要打开控制面板。固定 32 帧，启用低功耗模式，关闭强制重采样和替代缓冲同步。每次打开都会回读配置，并核对实际通道、采样率、数据格式和初始帧步进。适配 FP-40 的原生 44.1 kHz、24 位双声道。找不到设备时检查 Windows 录音端点是否启用并保留 Roland Digital Piano 名称。
3. 在 Windows 选择默认耳机或音箱并管理音量。更换默认输出时只重建播放端。其他应用可继续使用共享输出。建议使用立体声设备，避免把声音回送给乐器。
4. 在「MIDI 输入」选择同一钢琴。88 键显示当前按键，力度为仍按下琴键的最大值，全部松开后回零。延音踏板显示最近的 CC64 原值 0～127。Windows MIDI Services 支持多客户端时，音源软件可自行打开同一物理端口。程序不发送 MIDI 消息，不创建虚拟端口。

任一输入选「关闭」即释放该功能。选择保存到 EXE 旁的 UTF-8 `config.ini`，下次启动自动恢复。退出后移走该文件可重置。点击 ×、最小化或按 Alt+F4 隐藏至托盘，监听继续。单击托盘图标或再次打开 EXE 唤回同一窗口。完全退出请右键托盘图标选择「退出」。

## 常见问题

- **未装 ASIO4ALL / ASIO 启动失败**　检查 x64 驱动注册及版本。仅使用 MIDI 时无需驱动。
- **ASIO 超时**　配置、启动或释放驱动超时。程序会清理本次启动的驱动进程，可以重新选择音频输入。
- **输入不可用 / 驱动已重置**　检查 USB 连接、是否有其他程序占用钢琴音频、驱动能否接受 32 帧及原生格式。重新连接或关闭再选择输入。无其他采集后端，也不会自动切换到高延迟模式。
- **无输出 / 输出不可用**　检查默认多媒体输出是否支持 IAudioClient3 共享播放以及至少两个声道。输出暂时不可用时采集可以继续。
- **为何有两个 PianoBridge 进程**　音频开启时，同一个 EXE 会启动隔离的 ASIO 宿主。驱动配置在当前用户的 `Software\PianoBridge\ASIO` 注册表子树内独立管理，避免修改其他应用的 ASIO 设置。应用选择仍由便携配置管理。关闭音频后异步释放驱动，快速重选会等待上一实例清理完毕。
- **通知区域**　正常情况下只显示 PianoBridge 图标。配置进程与采集宿主在专用的非交互 Windows 桌面中启动，不改变 Windows 托盘设置。若系统限制创建该桌面，驱动可能显示自身图标。驱动文件和其他应用的 ASIO4ALL 配置不变。

应用内部单位增益，左右独立，使用 128 抽头线性相位 FIR 及必要的时钟同步，不加音色处理。Windows 混音、端点效果和耳机仍会影响实际声音。详见[性能报告](BENCHMARKS.md)。

## 构建与诊断

Linux 需要 CMake ≥ 3.20、Ninja、支持 C++20 的 GCC 和 x86-64 MinGW-w64 POSIX 工具链（含 windres）。构建不需要 ASIO SDK 或实验目录。

```sh
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

仅部署 `build/PianoBridge.exe`。也可使用 `tools/deploy.ps1 -Remote user@host -Project projects/piano_bridge` 更新已配置的远端构建并取回程序。

```text
PianoBridge.exe --probe devices.txt
PianoBridge.exe --monitor 2 10 audio.txt
PianoBridge.exe --midi 0 10 midi.txt
```

编号以 `--probe` 列出的音频 in 或 MIDI in 为准。探测检查注册和端点，实际能力要通过打开设备确认。音频诊断会使用 ASIO 输入并向共享输出提交静音，先在 GUI 中释放该音频输入。最后一个参数为报告路径。
