# 采集优先的正式化验证

[正式结论](../BENCHMARKS.md) · [起音逐项](onsets.csv) · [纯采集比较](summary.csv) · [回调统计](callbacks.csv) · [各次运行](runs.csv) · [原始文件](data) · [SHA256](SHA256SUMS)

旧实验保留在 [asio](../asio/README.md)，其构建脚本现在显式读取 dfee907 的旧引擎。上次没有观察到 ASIO 的完整数字监听链路优势。本轮按输入先到、保真度和稳定性选择方案，数据集不混用。

## 独立测量

在 Linux 完整克隆 experiment/asio。与正式版相同的工具链，加 Python 3 和 NumPy。以下命令在仓库根目录执行。

```sh
(cd finalize/data && sha256sum -c --quiet ../SHA256SUMS)
bash finalize/run.sh
cmake -S . -B build/product -G Ninja -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/product --target PianoBridge midi_state midi_shared
```

run.sh 从固定提交 3fe9d39 构建输入夹具，从 dfee907 和当前源码构建两版滤波器，在 Linux 重算表格，并交叉构建 Windows 诊断工具。可通过 PYTHON 指定解释器。历史数据的最后几位可能随 NumPy 或 CPU 特性变化。工具不属于正式 EXE。

Windows 准备独立空目录和 data 子目录。安装与上轮相同的 ASIO4ALL 2.22，释放 Roland Digital Piano 音频输入。复制 build 中的 input、fir96、fir128、reopen 和 gui 的 EXE、build/product 的程序，以及 finalize 下的 PS1。notes.exe 与 render.exe 使用上轮的 build/ref/build 版本（由 bash asio/setup.sh 生成）。在 PowerShell 7 中执行。脚本会在工作目录生成报告，请使用新的测试目录。

- sample.ps1 交替启动 32、44、64 和原独占 441 帧纯采集，不创建播放流。seed 决定 561～739 ms 的随机间隔，8 个低力度 C4 在第 122 ms 左右释放。请勿同时演奏。发现外部输入后停止并拒绝导出 PCM。新路径首次出现一次 reset_request，记录为 cold32，常规比较使用 t511 至 t518，额外冷启动不并入同一组。原始 cb.bin 每行 15 个小端 double，首两列为回调入口或返回和处理结束 QPC 毫秒，第四列是包起始帧，第七、八列为标志和设备位置，ASIO 的第 11 列为原始样本按位或。notes.bin 每行四个 double 为发送调用前后、松开 QPC 和力度。input.f32 为交错立体声单精度，刻度 2⁻²³ 可精确表示采集的有效位。
- measure.py 在每个触发后 100 ms 内逐样本扫描 22 帧双声道 RMS，门限为 0.00022 和局部尾声中位值五倍中的较大值。第一个命中窗内首个达到阈值的样点用于归属起音包，窗末用于归属完整判定包。两者都使用真实包交付时刻，不按样点偏移虚构提前的送达。32 帧组 16 次中有 6 次两个索引跨包，旧 441 帧组为 2 次。未要求渲染或回环匹配。驱动报告的 177、189、209 帧是独立指标。回调计时来自包含记录工作的纯输入夹具，不能用来代表全进程 CPU。
- Windows 运行 `fir128.exe data\t511-32\input.f32 out128.raw` 及同样的 fir96 对照，测试重复 20 次。quality.py 用同一段钢琴 PCM 的首音、尾声和全段分别比较同核双精度与 320 抽头双精度参考。two_accumulators.hpp、two.csv、two.log、speed128.txt 为双累加原型。四累加最终结果见 quality.csv、filter.log、speed4.txt。speed96.txt 为旧版。数字单音只用于数值分析。
- replay.cpp 用 t511 的 32 帧输入和上轮 steady 的播放唤醒去除约 −24 ppm 共同漂移后拼接循环。按 6 个起始相位、5 个等待提前量、3 个突发延迟测试，另有 9 个 1,200 秒漂移模型。每 2,200 包开头 5 包注入 0/1.5/3 ms 额外等待。4 ms 提前量均通过，6 ms 有 2 组触及欠载。该模型仅重放时序，独立的 CTest sim 才运行真实 FIR。模拟未重现所有系统失约或驱动重置。
- product.ps1 启动正式 CLI 静音提交，约 9.5 秒后加入另一共享流，约 16 秒时触发两个低力度单音。数据见 product.txt、shared.txt、render.bin、resources.csv。render.bin 为另一共享流的逐块时序，列定义同上一轮 fp40。无系统混音音频落盘。reopen.exe 在采集期间四次调用播放重建流程，同一默认端点复开，并未主动切换全局设置。warm1～3 为温启动控制开发中的早期 5 ms 等待候选。
- 在 GUI 测试目录放置带当前设备选择的 config.ini 和上述 out128.raw。先退出已有窗口，运行 `./gui.exe | Tee-Object data/gui.txt`，接着执行 `./tray.ps1`。测试用同进程窗口消息验证最小化、托盘和单实例，退出操作仅针对该次创建且路径核对过的菜单。会临时移至菜单并恢复鼠标。隐藏期间自动发一个低力度单音，用收到的数字混音与离线参考比对左右波形，系统声音只在内存中短暂存在。原始 BMP 用 System.Drawing 保存为 PNG。midi_state.exe 检查合成消息，另将 --midi 0 4 与 midi_shared.exe 0 3 同时运行。无物理弹奏的三客户端记录只支持并发打开结论。

瞄准的是原始有效 PCM 尽早到达。最终 GUI 与 CLI 没有原始数据文件输出、切换采集后端、自动发音或手动水位控制。

部署核验使用从 GitHub 单分支克隆的 main 65c0f4d。Release 产物为 380,416 字节，SHA256 为 `f84e5692abdcaf737518bd25c24812de35f0daf862c6fe8ffb69267e99dc2047`，与 73 秒产品验证逐字节一致。在正式部署路径首次打开时，ASIO4ALL 请求重置，宿主重建一次后正常开始，见 [已部署程序短复测](data/deployed-check.txt)。这是新路径的冷启动，独立于先前的 73 秒记录。旧 EXE 已备份，便携配置哈希保持不变。
