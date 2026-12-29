# 音频延迟实验复现

仅在 `experiment/audio_latency` 使用。基线为 `v0.3.0`（2b5fb36）。[工程报告](REPORT.md) · [原始数据索引](derived/runs.csv) · [逐指标汇总](derived/metrics.csv) · [实验环境](platform.json)

## 复现顺序

Linux 使用 Debian 13、MinGW-w64 GCC 14 POSIX、CMake 和 Ninja。分析使用 Python 3.13、NumPy、Matplotlib 与 Noto Sans CJK。项目脚本从仓库根目录运行。构建脚本会把用户自备工具链目录加入 PATH，系统安装的工具链也可用。

```sh
git fetch origin --tags
git switch experiment/audio_latency
sudo apt install g++ g++-mingw-w64-x86-64-posix cmake ninja-build python3-venv fonts-noto-cjk fontconfig
python3 -m venv build-env
build-env/bin/pip install -r lab/requirements.txt
bash lab/variants.sh
bash lab/build.sh probe bridge auto capture ks split os load visual
(cd lab/data && sha256sum -c SHA256SUMS)
build-env/bin/python lab/analyze.py
build-env/bin/python lab/legacy.py
bash lab/simulate.sh 150
g++ -std=c++20 -O3 -I src lab/phase_sim.cpp -o build-lab/phase_sim
build-lab/phase_sim > lab/derived/phase.csv
build-env/bin/python lab/plots.py
bash lab/quality.sh
```

`variants.sh` 分别从 v0.3.0 和当前提交导出程序源代码，在独立目录交叉构建 `build-lab/stable.exe` 与 `build-lab/candidate.exe`，均可单独重命名为 PianoBridge.exe。正式候选不编译 lab 目录的插桩。两个版本分目录放置，各自使用同目录 config.ini，GUI 受单实例限制，比较时先从托盘退出另一版，CLI 互不影响。

已归档 141 个实机任务，逐次测量不含波形。每个实机任务有一份 `data/<run>.tgz`。解压后查看 run.json 获取启动时间、Windows build、参数、运行条件、提交和构建文件 SHA-256。索引中提交为短哈希，完整值在归档中。阶段性源码以运行时提交为准，重新构建旧轮次时在另一 Linux 工作树检出该提交，并使用该提交的构建脚本。历史部署名 study、phased 为 bridge，fin、guard、recover 为 auto。stable 始终用标签源码。先校验二进制，编译器与链接器版本差异会影响哈希。部分旧测试目标的控制台格式标签沿用 Shared，ex 和 u 系列以命令行、exclusive_hr、缓冲大小及实际格式判定。早期只保留原程序可输出的汇总；从 mx 起仪器版保留事件。

## 部署与边界

只需将 [deploy.ps1](deploy.ps1) 复制到 Windows。已登录桌面中使用 PowerShell 7。脚本通过 SSH 在指定项目构建，向本地独立目录复制应用及启动脚本，启动、记录、回传并压缩。不修改系统音量、默认端点、驱动和电源策略。每轮使用不同的 RunId。以下为本机当时的编号，**其他环境须先重新枚举**。

```powershell
.\deploy.ps1 -Remote user@host -RunId probe01 -Target candidate -Params '--probe devices.txt'
.\deploy.ps1 -Remote user@host -RunId coded01 -Target auto -Params '4 120 0 0 0 0 0 0'
.\deploy.ps1 -Remote user@host -RunId kslist -Target ks -Params list
```

- 本机录音 0 为 SHINE，1 为 Steam Streaming Microphone。输出 2 为默认 SHINE，4 为 X41Q，3 为 Steam Streaming Speakers。桥接播放只用默认多媒体输出。对照工具可向所选源端点播放微弱的测试信号。请保证该端点无其他敏感声音。录音端实验静音提交，禁止存储 PCM。诊断参数与测量代码不进入日用 UI。
- `stable` 和 `candidate` 使用产品 CLI。 `probe 输入播放编号 监听播放编号 秒数` 用于同端点旁路，例 `2 2 22`。双端编码实验限定两端 48 kHz。
- `bridge 编号 秒数 advance_ms deadline比例 reserve_ms adapt 禁用MMCSS 暂停ms [policy [独占周期µs [每N块停顿]]]`。负 advance 表示旧版自动值。暂停取负不发信号，0 连续，正数表示在约 40% 处暂停源。policy 0 事件参考，1 播放时钟参考，2 预测与动态余量，3 仅播放唤醒再排空输入，6 和 7 按启动相位选一次提前量、耗尽后回到指定窗口。独占试验固定 48 kHz 单声道 S16，初始化失败回到共享。停顿参数非零时故意 Sleep(12)，仅用于诊断破坏性时序。
- `auto` 与 `split` 使用相同位置参数。第 3～7 和 9～10 位被候选自动策略替代，通常填零。第 8 位仍控制信号，第 11 位用于故障注入。split 独立采集线程经 32 槽 SPSC 交接。使用相同的输入设备、输出、采样率和条件比较，避免同时启动两个编码发生器。
- `capture 录音编号 每档秒数`。0 秒只查询。mode 0 是共享事件，1 独占事件，2 独占定时唤醒。此工具只检查包元数据。若驱动已被占用则保留原始错误。
- `ks list` 枚举，按当前 filter/pin 确认采集方向、空闲实例和 PCM 范围。不要凭历史编号打开设备。 `ks filter pin 0` 试开接口矩阵。 `ks filter pin 秒数 looped 块长ms 深度 通道数 余量ms 提前ms` 测试 48 kHz S16，例 `12 0 20 1 1 4 2 1 8.5`。looped=1 用 WaveRT 通知双半缓冲，0 用重叠读。测试驱动格式不适配时先扩展连接格式。ks 工具遇到部分驱动拒绝仍会继续枚举，必须检查 console.txt 和实际包数，不能只看退出码。
- `os 秒数` 只试开自己命名的最小内核会话，成功后立即停用，不写全局 ETL。随后用 PDH 采样处理器、DPC、中断和上下文切换。 `load 秒数 低优先级线程数 每批离屏复制次数` 生成可控压力。 `visual test` 需有 X41Q 和独立默认输出，自动执行 10 秒动画、10 秒托盘、10 秒恢复。窗口与正式程序隔离，不打开物理 MIDI。 `stress.ps1` 和 `combined.ps1` 在同一目录调用 run.ps1，先部署对应二进制和同名 .rev。 `baseline.ps1` 为当时设备顺序的批量基线。
- 若 SSH 中断，Windows 任务目录可直接重传到 Linux `build-lab/raw/`，然后执行 `bash lab/archive.sh 任务名`。新数据入库前核查内容和 SHA256SUMS，脚本不自动推送。

## 数据口径

- in.csv 保存程序取包时刻、QPC 时间戳、设备位置、累计索引、帧数、驱动标记与逻辑处理器。wake.csv 的 1/2/3 表示输出、输入、信号源，11/12/13 表示等输入期间的截止计时器、输入和信号源。out.csv 包含每块的唤醒、最后到包、取播放缓冲前、提交后、设备时钟、播放帧索引、实际水位、速率修正和累计错误。prediction.csv 保存参考时刻、截止时间、压力估计和下一次预测。meta.txt 为起始 QPC 毫秒、输入和输出速率、两端周期、工作线程 CPU 毫秒、工作集及峰值 KiB。
- emit.csv、source.csv、sink.csv 与对应 packets 文件只记录编码编号、事件时间、位置、归一化相关分数和标记。匹配先按 ID 分组，任一侧缺失、重复或时间戳错误时不计算该对延迟。每次发码结束时最后一枚可能跨越停止边界，照常保留在缺失计数里。split.csv 为采集交接时刻。worker.csv 为本进程目标线程的上下文切换累计计数、状态、等待原因和动态优先级抽样；线程未完成初始化时可能无样本。分析脚本不会把空记录当成零。
- [runs.csv](derived/runs.csv) 汇总命令和计数。CPU 是桥接工作线程 CPU 时间在一个逻辑核中的占比，不含独立检测线程和 split 的采集线程。内存为整个仪器进程，含预留的事件数据。Hz 是外层与内部等待返回次数之和。 [metrics.csv](derived/metrics.csv) 含样本数、均值、标准差、最小、最大和分位数。P99 少于 100 个样本、P99.9 少于 1,000 个样本时留空，单个尾部样本仍只有描述意义。
- [errors.csv](derived/errors.csv) 保留异常块与相邻输入间隔，[matches.csv](derived/matches.csv) 保留配对及缺失，[trend.csv](derived/trend.csv) 每 500 个播放块分窗，[stress.csv](derived/stress.csv) 以同一 QPC 对齐压力、线程与系统计数。未剔除异常峰。软件计时的负相位值表示采用唤醒后的新包，不能解释为负物理延迟。
- [simulation.csv](derived/simulation.csv) 模式 0、1、2、3、4 分别为基线参考、统一大窗口、激进窗口、短周期保护、小步退让。用实际 FIR 和 PI，合成场景以理想设备相位近似预测器。回放使用实测到包及唤醒时刻，重新计算水位，不声称能重演驱动、OS 或已发生的线程调度。回放中没有漂移真值，ppm_rmse=0 为占位；recovery_ms=-1 表示无已观察到的恢复。 [quality.csv](derived/quality.csv) 是 Linux 数字单频测试，ns 为每输出帧用时。

## 各轮实验索引

|任务前缀|用途|
|---|---|
|b0～2、v03x、bestx、prod、final|无逐事件插桩的命令行基线和回归。bestx 是最后一次停流修复前的候选，final 使用最终二进制。|
|ref、mx、m1～4、a|旁路校准、早期定时、余量和压力扫描。初版结束先停发生器，保留尾部异常。|
|p、q、stall、pause、edge、phase|消融和极限测试，见命令行参数。q0 为同仪器基线。|
|caps、ex、u、lim|独占和共享录音能力、分包、调度与故障对照。旧版插桩标签不区分独占，核对参数和 HRESULT。|
|pins、ks、kr、rt、usb、virt|KS 枚举、连接错误、位置和实际读取，失败轮次同样保留。|
|cam、guard、f、sp|自动试用、保守回退、重同步与独立采集线程。|
|cx、cs、steady、repeat、resume、lastx|不同提交下的自动策略验证、暂停和恢复。steady 和 repeat 使用相同历史引擎，最终长暂停修复见 resume 和 lastx。|
|os、pressure、cpuonly、gpuonly、both、combined、display|额外计数、低优先级负载以及隔离的窗口绘制和隐藏。|

实验工具生成的代码只位于 build-lab。instrument.py 固定读取 v0.3.0 标签到生成目录，auto.py 使用当前源代码，split.py 和 window.py 另外派生独立实验。阶段间不能用新脚本猜测旧的注入位置。文件 CRC 及 SHA 清单在 `data` 中复核，工作站生成时间使用带时区的 Windows 时间，跨进程关联只使用同主机 QPC。
