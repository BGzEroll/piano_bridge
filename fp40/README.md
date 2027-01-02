# FP-40 实验复现

[报告及适用边界](REPORT.md) · [数据清单](SHA256SUMS) · [候选汇总](takes.csv) · [逐项计时](timing.csv)

## 构建和离线验证

使用包含祖先提交 089e26a 的完整分支历史。以下命令在仓库根目录执行。测试机使用 GCC 14.2、x86_64-w64-mingw32-g++-posix 14、MinGW windres、CMake、Ninja、Python 3 和 NumPy 2.6.0。应用只需要第一组构建命令。

```sh
cmake -S . -B build-app -G Ninja -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-app
sha256sum build-app/PianoBridge.exe

(cd fp40/data && sha256sum -c --quiet ../SHA256SUMS)
cmake -S . -B build-native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-native
ctest --test-dir build-native --output-on-failure
bash fp40/analyze.sh
bash fp40/all.sh
```

analyze.sh 仅在 Linux 重放，会重写 fp40 下的派生 CSV，可通过 PYTHON 指向已有 NumPy 环境。all.sh 额外交叉构建测试程序至 build，使用 build/base/src 的历史版本和当前源码。trace.py 与 current.py 仅在构建目录生成有仪器记录的头文件。Windows 使用独立空目录，复制 build/*.exe 和 fp40/*.ps1，先创建 data 子目录。保留原始结果时不要在同一目录重复运行同名任务。

## Windows 复测

测试设备应为 Roland Digital Piano 线路输入和默认多媒体输出 SHINE。先释放钢琴独占端点。应用的 --monitor 只向默认输出提交静音。端点编号可能变化，以 --probe 结果为准。

```powershell
New-Item -ItemType Directory -Force data
.\render.exe > data\render.txt
.\ks.exe
.\sweep.ps1
.\render.ps1
.\ks.ps1 -filter 20
. .\take.ps1
Test-Take baselineQuiet 20000 0 -1 0 0
Test-Take finalQuiet 76000 0 -1 0 0 0 observed
Test-Take split 15500 0 -1 0 0 0 two
.\base.exe data\baseline\input.f32 base.raw
.\fast.exe data\baseline\input.f32 fast.raw
```

KS 检查 USB VID/PID，20 是本机本轮枚举的 filter，复测要对应 ks.exe 显示的 Roland 设备和采集 pin 1。base/fast 的输入可从本分支复制。测试工具只测试指定模式，不写系统设置。

**会发声的测试**。notes.exe 只针对完全匹配的 Roland Digital Piano MIDI 输出，最多六个低力度同音诊断脉冲，结束释放音符与 CC64。phase.ps1 和 final.ps1 包含自动触琴，piano.ps1 还会将测试音以 1/8 幅度送到耳机，loop.ps1 会输出低电平标记。测试目录内执行，避免同时演奏或录制不希望保留的内容。有非零 notes 参数的运行会保存 Roland 输入与提交前的 PCM，系统混音只在进程内相关匹配。产品 EXE 不含发送、标记或录制入口。

Test-Take 参数顺序为目录、毫秒、输入帧数（0 表示正常协商）、延迟、模式、目标、触琴次数、程序。默认 bench。bench 中 delay<0 保持原顺序，其他值表示首个播放事件后等待的毫秒数。模式 0 用原控制，非零使用固定相位目标，4 另绑逻辑核 6，5 另请求 MMCSS Critical。observed 中 delay 是稳定节拍后的偏移，负值为产品值。各目录 args.txt 记录实际命令参数，log.txt 记录控制台统计。首轮单音 onset 可用 Test-Take onset 3600 0 -1 0 0 1 重现。

|试验|对应源码版本与入口|
|---|---|
|常规 WASAPI、KS、共享模式、早期相位及单音|138dd95 的内核及基线 089e26a，当前 all.sh 的 bench、phase.ps1、advance.ps1|
|首版同步、64 帧余量|3598dfb 的 current.sh 和 lock.ps1，lock5 在 132 帧启动失败|
|59 帧、AVX2、并发和双线程|19ee0bd 的 current.sh、avx.ps1、split.py，two 使用与 observed 相同的链接库|
|稳定节拍、双端验证|37289c5 的 edge.ps1、final.ps1、loop.ps1、piano.ps1，当前版本增加正频差上限|
|最终候选|data/current.txt，测试为 --monitor 2 16；data/app.txt 保留限幅前的 63 秒命令结果|

中间版本可用 git worktree add --detach 指向对应提交。早期 build/observed.cpp 由 python3 fp40/current.py src 生成，和当前 current.sh 一样编译。原始基线调度的回环夹具与实验版共用当前重采样器，便于单独考察调度。

## 数据字典

所有 .bin 为按行连续的小端 float64，单位 ms，帧位置及标志以精确整数值写入。QPC 起点只对同一运行有意义。.f32 为双声道交错 float32，输入 44.1 kHz，输出 48 kHz，输出只保存成功渲染块。log.txt 的 cpu、thread、reader_ms 以 ms 计，CLI 的 cpu_one_core 以单核百分比计。

- c帧数-模式/packets.bin 每行 11 项。取包前、返回时刻、位置、包 QPC、帧数、标志、padding、IAudioClock 位置换算 ms、时钟 QPC、累计轮询次数、峰值。0 为事件，1 为轮询，2 为非事件定时读取，3 为预测计时加短自旋，4 为事件绑核。c0 的请求时长为 3 ms。根下 packets.bin 是 147 帧试探。
- k帧数-队列深度/ks.csv 为完成时间、帧数、PlayOffset、WriteOffset、选项标志、峰值。根下 ks.csv、ks48.txt 为先导。r模式-推迟毫秒/render.bin 为唤醒、提交前、提交后、播放时钟 QPC、播放位置毫秒、预计播放、累计写帧、唤醒/提交前/提交后三个 padding。
- 桥接 in.bin 为返回时间、包 QPC、设备帧位置、流内起始帧、包帧数、标志、输入滤波相位、输入 ppm。final、played、mark1、real1 和最终 observed 将第 7 项换为调用 GetBuffer 前的 QPC。
- out.bin 依次为播放唤醒、最近输入、取播放缓冲前、释放后、预计播放、读前后 FIFO 帧数、下一块 ppm、已写帧数、累计输入帧数、输出帧数、padding、成功、起播、重同步计数、输出参考、截止、保护、输入相位、前馈、通用目标、工作量 ms、输入和输出 ppm、逻辑核号。配对路径的通用目标在计算相位时相消。takes 里的 minus_feed 只是命令与潜在前馈之差，不代表主动调节。统计时排除未起播块，最后一块没有下一次唤醒。
- mark*/hits.csv 为输出块编号、提交、匹配 QPC、相关系数。real*/hits.csv 为首帧索引、预计播放、匹配 QPC、相关系数、RMS；原始输出使用字面反斜线 n 分隔，digital.py 兼容读取。notes.txt 为 MIDI 设备名、发送前后、释放时间、力度、踏板。数字检测的块偏移允许正负。
- replay.csv 模式 0 为最终控制，1 为固定目标 PI，2 为纯前馈，3 为固定比例，4 为未限制剩余前瞻。重放使用同一实测时间序列叠加时钟偏差或孤立迟到，假定每期一包。first_failure_s=-1 表示未触发。频响与残差的定义见 quality.py、signal_check.py。
