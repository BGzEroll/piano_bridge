# 第二轮复现入口

[工程报告](REPORT.md) · [全部任务](derived/runs.csv) · [资源时间序列](derived/resources.csv) · [逐项统计](derived/metrics.csv) · [负载分段](derived/loads.csv) · [频谱](derived/spectra.csv) · [固定时序回放](derived/replay.csv) · [全量校验清单](data/SHA256SUMS)

实验分支从 1e07f3d 继续。旧版基线及第一轮候选由 baseline.sh 从固定提交重建。完整第二轮控制器在 src/phase.hpp。正式构建未包含信号源、回环入口和测试参数。lab2/build.sh 从 32d0827 导出实测夹具和同一控制核心，重建相同测量二进制。试验读数以各目录的 run.json 为准。旧轮脚本应使用第一轮对应的 Git 版本。

## Linux

```sh
git fetch origin --tags
git switch experiment/audio_latency
python3 -m venv build-env
build-env/bin/pip install -r lab/requirements.txt
bash lab2/baseline.sh
bash lab2/strict.sh
bash lab2/build.sh endurance trial
(cd lab2/data && sha256sum -c SHA256SUMS)
bash lab2/reproduce.sh
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux
build-linux/sim 3600
g++ -std=c++20 -O3 -Isrc lab2/sim.cpp -o build-cycle/sim
python3 lab2/matrix.py
```

使用第一轮的 Debian、MinGW-w64 POSIX 与 CMake 环境，制图需要 Fontconfig 和中文字体。reproduce.sh 会在 build-cycle/raw 还原已归档的各项记录。每个二进制表为小端 float64 定长行，字段顺序见 read.py 和各 index.json。archive.py 以列为单位做相邻行位异或和字节重排，分块压缩，验证无损还原后的原始 SHA-256；没有保存 PCM。各批 CSV 与运行配置在 metadata.tar.xz。snapshot.ps1 为测量中只读快照，正式统计用关闭后的文件。close.py 用 shortened.txt 的独立停止 QPC 重算主区间，report.py 覆盖全部退出记录。资源统计包含启动与结束采样。

## Windows

在独立测试目录放入 Linux 构建出的 EXE 和对应 .rev 文件、lab/run.ps1、lab/stress.ps1 及 lab2/ 下的 PowerShell 脚本。每次先用 strict.exe --probe 确认端点编号。此轮默认输出 SHINE，X41Q 编号 4，仅限此设备顺序，必须用 48 kHz 双声道输出和同采样率的回环源。试验会在指定播放源发出很弱的测试码，把该源的整个回环信号送到默认输出。使用空闲源。关闭时不要手动结束写盘进程。

```powershell
.\run.ps1 example trial '4 60 2 125 0.86'
.\endurance.ps1 -Run marathon -Seconds 15200
# 另一个 PowerShell 窗口中，使用相同工作目录
.\pressure.ps1 -Run marathon
```

trial 参数依次为端点、秒数、控制模式、校正速度、固定提前比例。0 固定窗口，1 贪心，2 滚动，3 动态余量但关闭相位收益。模式 0 的比例同时设置截止位置。h1～h3、b1～b3 使用早期源码；ha 和 ba 两次初版单声道夹具因严格格式检查未通过，修复仅在夹具。mono 与 s0a 系列使用静音提交。s4a 系列使用 X41Q。marathon 由独立窗口做实时记录，执行期间请求保持显示和系统唤醒，退出即释放。提前停止时，finish.cpp 只对指定 PID、路径和专属窗口类发送 WM_QUIT。源线程会在 GUI 退出流程中先行结束，必须保留该时间点和后续事件。

实机数据存储在 data/<任务>/。控制模式和参数可在 [索引](derived/runs.csv) 查询。压力时段按 QPC 对齐。产物的版本和二进制哈希在各自元数据中。模拟模式 −3、−1、−2 是 v0.3.0 窗口近似、第一轮 PI 近似、直接叠加频差的对照。快速模型不实现驱动，真实 FIR 由 tests/sim.cpp 另行验证。输入真值、估计和相位的演化见 derived/traces。试验矩阵在 grid.py 和 matrix.py 中，早期 trial、horizon 表应在相应历史提交重建。

有效桌面压力测试结束后将任务目录经 SCP 传回开发机 build-cycle/raw/，执行 `build-env/bin/python lab2/archive.py pack 任务名`。分位数按实际样本计算，P99 少于 100 个、P99.9 少于 1,000 个样本时留空。空表和无效标记不填充为 0。
