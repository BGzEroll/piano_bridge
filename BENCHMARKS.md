# PianoBridge 性能与验证

**FP-40 与 SHINE 的配对调度在本机将数字链路延迟缩短约 9 ms。** 实琴测试使用 Windows 11、Ryzen 7 7800X3D、Roland Digital Piano 独占立体声输入（44.1 kHz、24 位打包 PCM、441 帧）和 Feaulle SHINE 共享输出（48 kHz、浮点、480 帧）。两端周期均为 10 ms。

## 实琴对照

|测量方式|原调度|配对调度|减少|
|---|---:|---:|---:|
|逐块流时钟差均值|23.969 ms|14.978 ms|8.991 ms|
|逐块流时钟差 P99|25.021 ms|15.672 ms|9.349 ms|
|输入时间戳至数字标记回环均值|25.574 ms|16.476 ms|9.098 ms|
|MIDI 发送至真实琴音数字回环均值|42.904 ms|33.549 ms|9.354 ms|

基线为 `089e26a`。数字标记分别匹配 69/69、68/68 次。真实琴音对照使用相同的实验滤波器，每组由电脑触发四次低力度单音，通过 SHINE 混音回环匹配起音。差值用未舍入数据计算。样本量不足以推断实体琴键到耳机出声的延迟分布。

[完整实验报告](https://github.com/BGzEroll/piano_bridge/blob/3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5/fp40/REPORT.md) · [复现步骤](https://github.com/BGzEroll/piano_bridge/blob/3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5/fp40/README.md) · [逐块统计](https://github.com/BGzEroll/piano_bridge/blob/3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5/fp40/timing.csv) · [琴音匹配](https://github.com/BGzEroll/piano_bridge/blob/3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5/fp40/digital.csv) · [最终修订诊断](https://github.com/BGzEroll/piano_bridge/blob/3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5/fp40/data/current.txt)

## 工作原理和限制

- **启动配对**。Roland 在 44.1 kHz 下申请 3 ms 会出现成批交包，SHINE 的共享最小周期为 480 帧。对名称匹配、常规周期 10 ms 的 Roland 输入直接申请 441 帧并试采。配对调度先观察六次播放唤醒，取后四次估计节拍，再按本机实测的 9.2 ms 偏移启动采集。该偏移只用于启动。
- **运行余量**。播放唤醒后平均约 6.34 ms 收到新包，使用这批数据可节省约 8 ms。提交后保留 59 帧，其中 48 帧用于 FIR 前瞻，比原调度少排队约 1 ms。记录中的最小内部截止余量为 1.493 ms，提交至下次唤醒最短 2.914 ms。两项均为软件测量。
- **同步**。按 100 块聚合相位，前三窗建立参考。偏差小于 0.20 ms 时不主动追踪抖动，超出时结合频差前馈和相位反馈，并限制消耗剩余前瞻的速度。75.54 秒内观测到的相对频差约 +0.038 ppm，7,552 个有效块的速率修正均为零。该结果仅适用于这段记录。
- **稳定性**。75.54 秒插桩和 62.53 秒独立程序测试未见欠载、溢出、断点、迟到或重同步。增加正频差限幅后另测 15.52 秒，平均流时钟差 14.977 ms，同样未见上述异常。固定每期一包的[离线回放](https://github.com/BGzEroll/piano_bridge/blob/3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5/fp40/replay.csv)在注入 −25 ppm 时约 64 秒触及内部截止。持续频差、系统高负载或更换 USB 拓扑仍可能改变结果。
- **计算开销**。在支持 AVX2 和 FMA 的 CPU 上，44.1→48 kHz 的整比路径每 160 帧输出消耗 147 帧输入。实琴片段入队和滤波基准由每块 13.52 µs 降至 3.73 µs。播放唤醒内计入了采集读取，扣除显式等待后工作均值从 22.87 µs 升至 88.64 µs。独立 CLI 占单逻辑核约 1.31%，未计 GUI。

## 延迟口径

- **内部相位**按输入包到达、读指针及输出填充量估算，允许等待播放唤醒后才到的包，可能为负。
- **流时钟差**用采集包首帧 QPC 加帧偏移得到采样时间，用 IAudioClock、已提交位置和播放频率推算播放时间。依赖驱动位置与时间戳的准确性。
- **数字回环**匹配两个 Windows 数字端点的信号标记，包含混音路径和端点时间基准差异。
- **物理端到端**需要外部同步采录琴的参考输出和监听输出。前三项均不能直接给出该数值，处理耗时也不能代表整条链路。

## 通用调度与历史时序回放（X41Q）

复用 [第二轮记录](https://github.com/BGzEroll/piano_bridge/tree/experiment/audio_latency/lab2/data/marathon) 中 X41Q 数字回环到 SHINE 的 10 ms 周期时序。Windows 11 x64，Ryzen 7 7800X3D，RTX 5060 Ti。取停止指令前约 2,942.59 秒的 294,254 块，沿用[回放模型](https://github.com/BGzEroll/piano_bridge/blob/experiment/audio_latency/lab2/replay.cpp)，排除首秒后有效 294,153 块。均无模拟欠载和错过截止。固定目标为 3.8 ms 内部相位。各组共享到包、唤醒与设备时间，无法复现策略变化对系统调度的反作用。

|策略|平均流时钟差 ms|总修正 RMS ppm|逐块变化 RMS ppm|总修正绝对峰值 ppm|
|---|---:|---:|---:|---:|
|v0.3.0 模型|15.875|6.80|1.439|33.06|
|固定目标|12.847|5.26|0.122|49.85|
|主动 125 ppm|9.944|16.19|0.134|91.54|
|主动 100 ppm|10.098|14.12|0.131|73.28|
|**通用 75 ppm**|**10.315**|**11.92**|**0.128**|**56.11**|

以下数据来自配对优化前的通用控制器回放，范围 6.284～13.697 ms，最小模拟截止余量 1.848 ms。相比固定目标节省 2.533 ms。相比 125 ppm 多用 0.371 ms，修正峰值降低约 39%。

单个 MMCSS 音频线程独立观测两端速率，以 250 ms 聚合、约 3 s 和 16 s 双窗拟合。两端频差前馈叠加水位 PI 残差反馈（±125 ppm）。75 ppm 只用于主动移动目标的规划，设备漂移补偿独立。安全余量跟踪工作耗时和到包误差，连续预测未来 32 个播放周期。稳定播放时只平滑改变重采样步长。

当 32 个播放相位在一个输入周期内的最大间隙不超过 1 ms 时，跳过主动移动，仍更新安全余量。以 ±5 ppm、三种起始相位、每组 2,100 秒的加速模型为例，1→10 和 3→10 ms 两组主动移动仅分别节省 0.288 和 0.289 ms，速率误差 RMS 却从 0.75 和 1.02 升至 7.61 和 7.56 ppm。10→10 ms 则节省约 3.21 ms。

## 音质与回归

- 在上述 X41Q 回放中，从总修正中减去估算前馈，余量仍含同步残差。全时段余量 RMS 在固定、75、100、125 ppm 下分别为 2.25、11.30、13.61、15.74 ppm。以 10 ms 为步长，对去均值余量积分，调制 1 kHz 单位复载波并加 Hann 窗。距载频超过 2 Hz 的最大分量相对单位载波分别约 −96.5、−102.2、−101.5、−101.0 dB。超过 0.5 Hz 时分别为 −80.6、−77.2、−78.9、−78.0 dB。较低限幅没有压低所有近端旁带，以上仅为调制模型。
- 使用 Blackman 窗、640 分相和至少 96 抽头的线性相位 FIR。44.1→48 kHz 整比路径的 20 kHz 增益约 −0.0255 dB，实琴片段相对同核双精度参考的数值误差约 −142.27 dB，详见[信号对照](https://github.com/BGzEroll/piano_bridge/blob/3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5/fp40/signal.csv)。96→44.1 kHz 的 24 kHz 输入残留 −101.99 dB。双路直流增益误差小于 10⁻⁶，单侧激励时另一侧保持零。
- 通用调度的 12 组每组 180 秒的真实滤波路径加速仿真，覆盖 44.1、48、96 kHz，六种分包组合，±250 ppm 叠加 40 ppm 正弦漂移及独立调度抖动。零欠载、零溢出，997 Hz 相邻样点最大变化 0.142，连续块消耗误差不超过 1.71×10⁻¹³ 帧。首 5 秒后总修正对真实频差的 RMS 误差 3.74～17.51 ppm，包含主动调节。
- 配对回归覆盖 441→480 帧连续运行、相位死区、前瞻余量限幅和状态重置。断点测试覆盖前跳、回退 450 ms、归零、长暂停、不连续标志、量化及异常时间戳、旧 FIR 历史清除和升采样边界。Windows 模拟客户端验证对齐后重建、周期重试、占用和独占禁用错误，以及四种 PCM 容器的左右声道往返。
- Windows 11 实机探测中，SHINE 录音端无独占双声道（0x88890008），Steam 虚拟录音端可初始化 44.1 kHz 双声道 S32、132 帧，但未通过时序检查（0x88890018）。X41Q 播放端不能作为输入。125% 缩放下用隔离窗口测试构建检查实际报错、托盘隐藏恢复和单实例唤回。MIDI 状态回归通过 22,497 条消息。

## 历史实测边界

[第一轮报告](https://github.com/BGzEroll/piano_bridge/blob/experiment/audio_latency/lab/REPORT.md)和[第二轮报告](https://github.com/BGzEroll/piano_bridge/blob/experiment/audio_latency/lab2/REPORT.md)保留完整夹具、原始数据和故障记录。第二轮 125 ppm 实验在停止命令前的平均内部相位为 1.070 ms，流时钟差 9.945 ms，播放工作量 21.8 µs。双端数字匹配均值 25.753 ms，匹配覆盖率只有 52.7%。停止信号源后有一次耗尽和重同步。该回环夹具不在主线中。沿用的 [v0.3.0 渲染路径](https://github.com/BGzEroll/piano_bridge/blob/v0.3.0/BENCHMARKS.md) 曾在 180 Hz 环境测得约 180 次/秒桌面帧号更新。

后续需要在演奏中核实声道映射、半踏板与尾音、拔插和默认输出切换，再同步录音测物理延迟并观察跨相位稳定性。

## 运行回归

```sh
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux
ctest --test-dir build-linux --output-on-failure
cmake --build build --target capture_test midi_state midi_shared
```

最后一行使用 [README](README.md) 中的 Windows 交叉构建目录。在 Windows 运行 `capture_test.exe` 和 `midi_state.exe`。可选的 `midi_shared.exe 0 10` 在端口 0 同时打开两个接收器，需在 10 秒内实际输入消息才可验证共享。
