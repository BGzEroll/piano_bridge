# PianoBridge

Windows x64 电钢琴音频监听工具。通过 ASIO4ALL 读取 Roland FP-40 的 USB 立体声原声，使用 Windows 默认多媒体设备共享播放。程序常驻托盘，首次使用只需选择一次输入。

![PianoBridge 在 Windows 125% 缩放下监听 Roland Digital Piano](screenshots/light.png)

## 使用

1. 将 `PianoBridge.exe` 放在可写目录。升级前从托盘退出旧版。监听需要带 x64 接口的 [ASIO4ALL](https://asio4all.org/2-22/)，实机验证版本为 2.22。程序不会安装或升级驱动。
2. 启动后单击托盘图标，或再运行一次 EXE。接入钢琴，在「音频输入」选择 Roland Digital Piano。状态变为「监听中」即已连接。音量、耳机或音箱在 Windows 中选择，其他应用仍可共享播放。
3. 点击 ×、最小化或按 Alt+F4 隐藏窗口，监听继续。悬停托盘图标可查看当前状态。右键选择「打开」或「退出」。程序不会修改开机启动项。

每次启动直接进入托盘。没有配置时默认关闭，无需占用设备。选择记录在 EXE 旁的 UTF-8 `config.ini` 中，升级时保留原有 `capture` 端点 ID。钢琴关机或断开后程序释放宿主并等待该端点重新上线。手动选「关闭」后，即使重连或重启也不会开启。PianoBridge 不打开 MIDI 端口，其他应用可直接使用钢琴。

## 设备与排查

- **等待设备连接**　检查 USB 连接、Windows 录音端点是否已启用，名称应包含 Roland Digital Piano。若更换 USB 接口后 Windows 分配了新端点 ID，请重新选择。
- **未装 ASIO4ALL / 音频输入不可用 / ASIO 超时**　检查 x64 驱动注册及设备占用。仅支持目标设备的原生 44.1 kHz、24 位双声道采集。端点比驱动先就绪时会有限重试，仍失败可重新选择输入。
- **无输出 / 输出不可用**　检查默认多媒体输出是否支持 IAudioClient3 共享播放且至少有两个声道。更换默认输出仅重建播放端。耳机或音箱请避免选用会回送到输入的设备。
- **为何有两个进程**　监听时同一 EXE 启动独立 ASIO 宿主，驱动配置隔离在当前用户的 `Software\PianoBridge\ASIO` 下。ASIO4ALL 保留原生托盘图标和控制面板入口，无需手动配置。关闭音频后异步释放宿主。

采集固定 32 帧，开启低功耗，关闭强制重采样和替代缓冲同步。每次打开核对配置和实际流格式，无其他采集后端或高延迟回退。播放保持单位增益和独立双声道，使用 128 抽头线性相位 FIR 进行时钟同步与重采样。详见[性能报告](BENCHMARKS.md)。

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
```

编号以 `--probe` 列出的音频 in 为准。探测检查注册和端点，实际能力要通过打开设备确认。音频诊断会使用 ASIO 输入并向共享输出提交静音，先在 GUI 中释放该音频输入。最后一个参数为报告路径。
