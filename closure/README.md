# ASIO4ALL 2.22 宿主收束实验

本轮仅改宿主、配置、窗口退出和设备切换生命周期。正式参数与结果见[性能报告](../BENCHMARKS.md)。原始记录见 [data](data)，[SHA256SUMS](SHA256SUMS) 覆盖本轮归档。历史目录未改动。

## 低功耗对照

Windows 11 x64，Ryzen 7 7800X3D，Roland FP-40，ASIO4ALL 2.22。沿用 [纯采集夹具](../finalize/input.cpp) 和隔离的 HKCU，未初始化渲染。44.1 kHz、32 帧、双声道 Int32LSB，实际为高 24 位。仅 Roland 输入引脚启用，普通同步，不强制 SRC。每次另起配置进程和采集进程，ASIO 的两个占位输出保持 inactive。

- **正式样本只取 lp1 至 lp8**。低功耗状态依次为开、关、开、关、关、开、关、开。相邻两轮共用一个触发种子，反转后两对顺序。每轮约 9.1～9.4 s，每次十个力度 19/29 的短 C4，释放音符及 CC64。lp3、4、7、8 另启限时 11 秒的四线程低优先级负载。平均系统负载约 34%，其余约 9%。只有测试工具发送，实际系统负载有自然波动。
- [官方说明](https://asio4all.org/about/developer-resources/user-registry-settings/)明确，2026 年起 0x40000 是应用级低功耗禁用位。每次配置前置进程都写相同设备参数并读回。独立测试程序的应用值分别设为 00000000 或 00040000，设备 Flags 始终 80000000。在启动采集前、运行时、正常退出后三次核验，见每组 params.txt。启动了没有 ASIO 播放端的标准流。验证的是配置及运行表现，不能直接证明驱动内部的节能策略或功耗瓦数。
- **cold 与 p1～p8 排除**。cold 是首次启动的重置通知。p 组只改动设备层同名位，应用层没有切换，记录作为错误对照保留。p5 一对非零重复包中，64 个采样值有 62 个 0、2 个 −1 LSB，位于极低电平段，未据此推断丢包。不要将 power.csv 纳入正式结果。
- 起音按 22 帧双路 RMS 逐采样滑动判定，门限为 0.00022 和前置局部尾音 5 倍的较大值。统计从 midiOutShortMsg 调用前 QPC 到窗内首个过阈值样点所在包的回调入口，另计完整窗就绪。只按采集计数，未使用输出匹配。实际回调按 QPC 差值统计，批次用相邻回调间隔大于 0.3 ms 分隔。位置增量应为 32。检查相邻非零整包相等及有声包围的连续 32 帧双路静零，不能排除驱动内部一切可能的差错。
- 进程 CPU 由 GetProcessTimes 粗粒度记账，另记录 QueryProcessCycleTime 归一到每秒的周期数。每档只有 4 次独立启动，不能从短测推断小幅差异具有统计显著性。关闭低功耗后音频没有可重复收益，故继续开启。驱动声明 177 帧、回调间隔、交付批次、MIDI 至起音包可用时间是不同量。

见 [verified.csv](verified.csv) 和 [verified_onsets.csv](verified_onsets.csv)。all 为合并，quiet、loaded 分别为空闲、加负载。各轮 input.f32 为仅自动触琴的双路交错 float，cb.bin 和 notes.bin 列格式同 [finalize](../finalize/README.md)。

## 生命周期和后台

- [fault.cpp](fault.cpp) 用同一代进程管理代码和假的子进程测试。normal、rapid 包括父侧主动停止。config_hang、start_hang 分别测试初始化不返回和收不到首包。stop_hang 接收停止事件后仍不返回。cancel 在配置挂起期间关闭。exit 等测试非零异常退出。reset 连续请求重置只重启一次。stalled 仅发一包，随后无数据。align 和 step 注入错误的低字节和样本步进。abrupt_parent 两项只终止夹具自己创建的测试父进程，外层用复制的进程句柄验证回收，不根据进程名查杀。见[最后一轮](data/fault.txt)。
- [hung-ui2](data/hung-ui2.txt) 为 UI 夹具，模拟驱动停止后无限等待。input_closed=0 表示 100 ms 时仍在正常宽限期，关闭选择已返回，窗口可响应。快速重选等候旧代回收后才启动，input_restored=1，tray_exit=True。另有早期运行供对照。
- [readback](data/readback.txt) 四段依次为测试 EXE 原始、测试程序隔离设置被人为扰动、实际运行以及退出后。调为 256 帧、强制 SRC、替代同步、低功耗关闭，重启后恢复目标。没有改动任何其他应用的 ASIO 设置。
- [desktop.log](data/desktop.log) 验证本机非交互桌面没有系统托盘，试验图标的 NIM_ADD 失败。[旧版](data/old-gui.txt) 在用户桌面枚举到两个所属窗口，[新版](data/gui.txt) 为零，私有桌面枚举到两个不可见窗口。piano_icon=00000000 是查询 PianoBridge 自身图标矩形返回 S_OK。驱动图标 ID 未公开，icon.cpp 的 icons_found=0 只覆盖其扫描的 ID 范围，不能单独作为图标隐藏的证据。未安装全局钩子、未修改 Explorer。
- [混音前](data/premix.txt) 的两行左右声道配对使用同一预分配测试缓冲，重开时再次输出，不能当两次独立试验。相对低力度参考相关 0.999879/0.999924，幅度比约 1.00003/1.00007。系统混音后本轮匹配偏低，新版一次约 0.44/0.53，旧版在同一环境约 0.34/0.40。存在其他共享流，无法定位原因，不以回环相关性宣称全链路通过。仅保存统计，不保存系统混音录音。

## 复现

从完整 experiment/asio 历史在根目录执行。工具链与主线一致，分析需要 Python 3、NumPy。不要对旧测量目录原地重新采集。

```sh
(cd closure/data && sha256sum -c --quiet ../SHA256SUMS)
python3 closure/verified.py
python3 closure/analyze.py
cmake -S . -B build/finish -G Ninja -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/finish --target PianoBridge midi_state midi_shared
bash closure/prepare.sh
bash closure/fixture.sh
bash closure/tap.sh
```

PowerShell 7 的独立工作目录下准备 data。复制 build/closure 的 power.exe、load.exe 和 closure/compare.ps1。用 power.exe 0 0 预配置，首次启动用一轮独立短测观察是否有冷启动重置。compare.ps1 只操作 PianoBridgePowerLab 下的唯一测试配置，自动触琴，请勿同时演奏。power.ps1 是设备层错误对照。fault.exe 在同一目录运行，将标准输出存为 fault.txt。desktop.cpp、icon.cpp 用同样的 MinGW 编译参数链接 shell32，分别生成 desk.exe、icon.exe。

真实 GUI、模拟挂起 GUI 和混音前探针分别使用独立目录，放入自己的 PianoBridge.exe、gui.exe、data、含设备选择的 config.ini、[tray.ps1](../finalize/tray.ps1) 和离线生成的 out128.raw。用上一轮 fir128.exe 处理 lp1 的输入，首次对照沿用旧 t511 的参考。运行 gui.exe 后执行 tray.ps1，仅针对本次测试窗菜单。模拟挂起时设置 PB_TEST_FAKE=1 跳过发音。使用 [product.ps1](../finalize/product.ps1) 运行正式测试，并提供上轮 notes.exe、render.exe。readback 夹具只用于专用测试路径，先用该路径完成一次启动。此前用户已运行的安装版本没有用作破坏性故障夹具。

## 部署核验

GitHub 单分支重新克隆 main 064a89d，在 Linux 构建出的 396,288 字节 EXE 与 73 秒实测版本逐字节相同。SHA256 为 `5bf13b897cf6efa56ac78056daa8e78c9d3b0272bf2fe51ec0e61e96c0f0942a`。实际安装目录的 [8 秒复测](data/deployed.txt) 为 10,858 包，正常退出且无残留。用户桌面未枚举到驱动窗口，非交互桌面有两个不可见窗口。安装目录的便携配置未更改。
