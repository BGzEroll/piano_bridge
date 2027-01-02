# ASIO4ALL 实验复现

[结论与失败记录](REPORT.md) · [原始数据](data) · [校验表](SHA256SUMS)

默认应用仍是单文件 PianoBridge.exe，使用 main 的 WASAPI 路径，不需要安装 ASIO4ALL。ASIO 原型是单独的 x64 命令行宿主 hybrid.exe，适合有时限的试验。仅测试 Roland Digital Piano 和系统默认 SHINE，不改动 UI 或 MIDI 路由。

## 构建与离线分析

在 Linux 仓库根目录使用 CMake、Ninja、GCC 14、MinGW-w64 x86_64 POSIX、Python 3、NumPy 和 SciPy。setup.sh 复用 experiment/fp40 的固定提交，若本地没有该对象会从 origin 获取。没有引入驱动或 SDK 源码。测试机的编译器可能位于 ~/.local/pb-tools/usr/bin。

```sh
git switch experiment/asio
bash asio/setup.sh
(cd asio/data && sha256sum -c --quiet ../SHA256SUMS)
PYTHON=python3 bash asio/process.sh
git diff --stat -- asio
```

只要正式应用时，按仓库首页的 CMake 命令构建即可。复现实验需要另将 build 中的 probe、reader、hybrid、sessions 及 build/ref/build 中的 observed、probe_pair、real_pair、notes、render 各 EXE 放在 Windows 独立可写测试目录。同时复制 asio/*.ps1 和 build/ref/fp40/take.ps1。不要在已归档的数据目录直接跑新测试。

## Windows x64

安装 [ASIO4ALL 2.22](https://asio4all.org/2-22/)，校验签名和 [SHA256](data/environment.txt)。宿主在专用子树 HKCU\Software\PianoBridgeLab\A4A 下隔离 ASIO4ALL 设置，不需修改离线控制面板。启动前释放琴的独占输入，保持 SHINE 为默认多媒体输出。使用 PowerShell 7。

```powershell
New-Item -ItemType Directory -Force data
.\sessions.exe
.\probe.exe
.\reader.exe 441 0
.\reader.exe 441 3000 16
. .\run.ps1
Measure-Asio smoke 441 5000 3.85 8.65 10 4
```

最后一行运行静音验证。直接使用 hybrid.exe 时，先执行配置进程，再在同一路径执行测试。下面最后的 3 会将 Roland 声音以单位增益送到 SHINE，30 秒自动停止，运行目录会生成统计和时序文件。

```powershell
.\hybrid.exe 441 0
.\hybrid.exe 441 0 30000 3.85 8.65 10 4 3
```

八个参数依次为帧数、选项、时长 ms、相位偏移 ms、提交预算 ms、额外输入余量帧数、算法和信号模式。选项位 1 为替代同步、位 2 关闭低功耗。算法 0/1 为唤醒时取水位，2/3 为截止前可用量校准，0/2 固定速率，1/3 保留漂移补偿，4 额外在启动时短自旋。信号 0 静音，1 低电平琴音回环，2 低电平数字标记，3 单位增益监听，4 静音保存测试 PCM。主线夹具的 args.txt 与此不同，参阅 [fp40 字典](https://github.com/BGzEroll/piano_bridge/blob/3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5/fp40/README.md)。

- scan.ps1、options.ps1、phase.ps1 分别执行纯输入扫描、设置对照和相位扫描。reader 的第三个参数在采集时由脚本加 16，配置进程无需该位。
- compare.ps1 包含多轮有声实验和并发测试，并调用 fine.ps1。独立 notes.exe 会向 Roland 发送短暂低力度单音，结束释放音符及踏板。运行时保持琴空闲。仅在需要触琴时运行。实验包含保留琴音输入与提交前参考 PCM 的组，主线测试也须人工核查无其他演奏。系统混音只用于进程内相关检测，不落盘。
- 旧版失效的错误解码和同进程重枚举没有作为可运行选项保留。首次扫描和 trial 使用调整 STA 消息泵前的版本，初期 CPU 统计参考价值有限。所有当前工具均已修正。pins.sh 在 setup.sh 后构建可选全局引脚计数探测程序。曾使用的 sessions 快照是在本轮测试过程中取得，无法还原安装前活动流数。

## 文件说明

- c帧数-选项为初扫；p帧数-偏移为相位扫描。trial、wake64、fixed64、safe132、power64 为控制对照。a/b 为两轮琴音；d/e 为 4 ms 重启，fine1～6 为精调冷启，f/g/h/i 为精调有声组。best 和 final441 为两轮长测，steady 为主线长测。main2～8 为主线有声组。marker、markW、mMark、fMark 为独立数字标记。mixed 表示第二个共享流存在，other 是该流的记录。
- 二进制表按行保存小端 float64，时间以本机 QPC 的 ms 表示，设备位置以帧表示。cb.bin 每行 15 项，依次是回调入口、位置查询后、双缓冲索引、累计输入帧起点、timeInfo 位置和时间与标志、getSamplePosition 位置和时间与返回值、原始样本按位或、块指纹、峰值、CPU 编号、线程编号。早期静音扫描使用旧格式解码，只用时序和位置列。回调中的 systemTime 从 ns 换算，和 QPC 不共用经验证的采样原点。
- 混合 out.bin 每行 25 项，依次为唤醒、最近输入、请求渲染缓冲前、释放后、预计播放、前后队列帧数、下一块修正 ppm、已提交帧数、已入队输入总数、输出长度、填充、成功、起播、累计耗尽、参考、截止、占位、输入相位、前馈、实际相位、扣除显式等待的工作 ms、输入及输出 ppm、逻辑核编号。前 40 块用于校准。主线 out.bin 与此共享前 14 列，in.bin 沿用前轮格式。
- input.f32、output.f32 为 Roland 输入和提交前单位增益数据，双声道交错小端 float32，分别为 44.1 和 48 kHz。hits.csv 仅保存命中位置与分数。notes.txt 记录 MIDI 调用与释放的 QPC。对照以首次有效起音附近的命中块计算，非有效行保留于 notes.csv，比较池定义见 compare.py。
- cadence.csv、clock.csv 对应回调与时钟。timing.csv 对应各启动的渲染统计。replay.csv 中 offset 为假想起始相位，fails 为相应余量下不足的块数，predicted_delay 只用作分包排序代理。pcm.csv 检查真实输入，signal.csv 利用记录的读位置和步长重建双精度输出，response.csv 与 tone.csv 为同一 FIR 的合成测试，modulation.csv 是速率命令模型。
