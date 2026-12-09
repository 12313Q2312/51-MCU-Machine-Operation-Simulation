# 51-MCU-Machine-Operation-Simulation：最终交付与项目收官

2026-12-09（北京时间）。负责人决定“全部完成交付，这个项目结束”。以已经授权的范围收尾，不再提出新增工单，不主动继续维护。项目作为 **软件验证过、实物未验证的 LED-only 工程原型** 留存；不是安全认证或生产部署交付。所有未获合并许可的分支保留为 Draft，未删除、未归档仓库；以后只有负责人明确重启项目才继续。

## 1. 可交付的冻结版本

- 生产默认分支 `main`：[`ac488e8ac297b983bc6d884b4201a720870a9e97`](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/tree/ac488e8ac297b983bc6d884b4201a720870a9e97)；固定提交可复现。V1 收尾 [#8](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/8) 和冻结文档 [#9](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/9) 已合并。
- 已实现的 MotionControl 新入口：受限动作计划、本地校验、确定性采样、离线 JSON/AI 响应 fixture、CSV/SVG 预览、固件解码模拟、Windows 显式确认串口接口。示例 121 点、6 s、1210 字节、模拟 ACK 121；仅模拟，不声称真实 AI 或硬件互联。
- 固件支持 10 B 二进制帧、XOR、8 帧队列、ACK 和 8×8 LED 点阵映射；SDCC 8051 编译、Intel HEX 格式验证已有 CI。Keil/STM32 未完成原生编译和上板验收。
- 核实冻结 main SHA 的 push CI 成功：[CMake 45346707139](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/actions/runs/45346707139)、[SDCC 45346707126](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/actions/runs/45346707126)。这不是硬件验收。
- [README](../README.md)、[架构](../PROJECT.md)、[使用说明](user-guide.md)、[方案](natural-language-control-v0.1.md)、[硬件验收清单](HARDWARE_ACCEPTANCE.md)、[冻结交接](FREEZE_HANDOFF_20261118.md)、[固件验证](firmware-sdcc-verification.md)。

## 2. 已完成授权工作与可恢复资产

以下 GitHub 链接都是已经存在的工作成果。注意这些相互独立的分支并非 main 已集成的内容。

| PR | 工程成果 | 最后核实 head | 状态 |
|---|---|---|---|
| [#8](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/8) | V1 固件/协议/SDCC/HEX、交付文档 | 1563dc5 | 已合并 |
| [#9](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/9) | V1 冻结和实物验收条件 | caf054f | 已合并 |
| [#10](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/10) MCU-07B | SDCC .map/.mem RAM 边界判定脚本及 13 个回归 | d4a1ad9 | Draft |
| [#11](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/11) MCU-07C | 编译汇编 RAM 来源分析、10 个回归，真实构建产物 | eb63947 | Draft；叠在 #10 |
| [#12](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/12) MCU-07D | SDCC 未使用 tick counter 优化；DSEG 127→123 B、相邻余量 1→5 B、flash 2622→2588 B；SSEG 静态 92 B 不变 | 366cd3d | Draft；叠在 #11 |
| [#13](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/13) MCU-08A-L1/L3A | 主机故障注入、真实宏 TI 故障、模拟扫描交错 | c2e45b0 | Draft |
| [#14](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/14) MCU-08A-L2 | 急停不变量 I0–I6、时序和设计 | c023384 | Draft；引用 L1 |
| [#15](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/pull/15) MCU-08A-L3B | 生产修复预审、最小补丁候选、验收设计，未改生产固件 | f6ecc88 | Draft；基于 L3A |
| 本文所属新 Draft：MCU-08A-L3C-0 | 测试框架验证与最终交接（详见第 3 节） | 以 PR 最终 head 为准 | Draft；基于 L3A |

依赖关系：#10→#11→#12 为内存诊断/优化链；#13 是独立急停测试链，#14/#15 和本 Draft 是其不同阶段的设计/测试分支。不自动重载、合并或扁平化这些分支。#12 的真实编译证据见 [SDCC 46246753377](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/actions/runs/46246753377) 和 [CMake 46246753398](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/actions/runs/46246753398)。不得把未合并的 5 B 余量看成冻结 main 已有资源。

L2 [固定设计](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/blob/c023384fa51b00d8a80011d15299a98f10ce8cb3/docs/mcu-08a-l2-estop-safety-design.md) 和 L3B [固定预审](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/blob/f6ecc88be0eda63e8d3a1e8f66f305ae51906686/docs/mcu-08a-l3b-production-pre-review.md) 保留原样。

## 3. 最后一项获批工作 MCU-08A-L3C-0

仅改进故障注入测试框架，不修改生产固件、不合并。精确基线 #13 head `c2e45b0bbd6183bfa2b9f0ef26ac2ddca075746d`；旧 17 项测试注册和源文件完整保留（9 项普通通过、8 项已知故障 XFAIL）。其历史 [CMake 46837896446](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/actions/runs/46837896446) 与 [SDCC 46837896443](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/actions/runs/46837896443) 均成功，但不证明急停修复。

新增文件仅位于 tests/ 与本文：

- `tests/instrument_mcu08a_l3c0.py`：在构建目录生成生产 main.c、SDCC HAL 的观察副本，精确匹配三个清零赋值、唯一终止循环、唯一 SDCC SBUF 写入语句；锚点缺失/重复即失败，不写入 firmware/。探针紧接实际赋值和 SBUF 存储，终止探针在永久循环第一次迭代内。探针只是主机观察，不提交给目标编译；未来生产变更时必须重新审查锚点。
- `tests/test_firmware_estop_l3c0.c`、`tests/mcu08a_l3c0_uart.c`：真实生产 main/HAL 的生成观察副本，链接未改的协议、队列、LED 实现；在 mock HAL 记录物理请求、ISR enter/exit、实际锁存、TX begin/commit/end、ROW/COL/RUN/ERR、扫描 enter/exit、终止循环的 TR0/ET0 状态及 watchdog；各事件另外读取实际 running 值，不能仅凭 ISR 返回认定锁存。ERR_ON/RUN_OFF 不退出；真实终止循环 probe 才 longjmp，watchdog 仅判定未达到边界。
- `tests/mcu08a_trace_oracle.py`：独立严格判定器，完整解析、有界事件日志、验证实际值和状态、事件配对/合法性、终止处输出及计时器安全状态；将禁止的 post-latch TX/非零行/RUN_ON 与结构故障分开。不接受崩溃、缺失边界、错误返回码、意外诊断消失。只检查主机观察到的顺序，非目标周期模型。
- `tests/test_mcu08a_trace_oracle.py`：13 个正反对照/变异自检，以真实轨迹为输入，插入 ISR 内违规输出、修改锁存与提交的先后、模拟提前退出、删除锁存/提交/终止事件、异常状态、垃圾输入、锚点漂移等，保证可识别错误而不是简单机械绿灯。首字节已在锁存前实际提交、但在锁存后返回的真实场景是重要对照。
- `tests/CMakeLists.txt`：追加 8 个 replay 和 1 个自检 suite，共 26 个 CTest 注册项。

### 实际本地验证

GCC/G++ 14.2.0，Python 3.12.16，Linux，直接按 CMake 对应编译定义、源码与测试命令构建（本地无 CMake/Clang/SDCC），旧 17 个注册项的等价命令均按预期返回：9 普通通过、8 XFAIL；MotionControl 1011 checks、协议/LED 52 checks、队列 118 checks；离线 CLI 验收通过。HEX validator 7 个 Python 测试通过，但本地未新做目标编译/HEX 产物验证。新框架 8 条轨迹和 13 项自检全部按预期。

| 新 replay | 实际判定 |
|---|---|
| scan_before_stop | 正向，扫描完成后锁存，无观测到的禁止提交 |
| normal_ack_then_stop | 正向，CC 01 两个实际 store 在锁存前 |
| tx_block_first / tx_block_second | 2 个已知诊断：4 次 TI 读 watchdog，未到终止循环；第二例先提交 CC |
| scan_after_stop | 诊断：锁存后有效行选 |
| stop_after_blank / stop_after_col | 2 个条件性的嵌套顺序诊断：锁存后有效行选 |
| stop_at_tx_commit | 新诊断：CC 实际写入→急停→CC 写函数返回，CC 并非违规；随后 01 实际写入与 RUN_ON 均违规 |
| 判定器自检 | 13/13，包含正向与错误轨迹，确保拒绝提前退出/缺失寄存器写入/非法状态 |

因此 26 个注册项如全部绿，包含旧 8 个及新 6 个预期诊断 replay（部分为同一缺陷重放），**不是 26 个安全合格项，更不是 14 个独立缺陷**。后续生产方案若重新启动，必须独立更新锚点/目标模型和真正安全断言，不直接将 XFAIL 改为 PASS。

### 可复现方式（在本 Draft checkout 下）

```sh
cmake -S . -B build-final -DCMAKE_BUILD_TYPE=Release
cmake --build build-final --config Release
ctest --test-dir build-final -C Release --output-on-failure
ctest --test-dir build-final -C Release -R '^mcu08a_l3c0_' -V
python3 -m unittest discover -s tests -p test_intel_hex_validator.py -v
```

纯主机最小复现（不需 CMake/目标工具链）：

```sh
mkdir -p build-final/gen
python3 tests/instrument_mcu08a_l3c0.py firmware build-final/gen
gcc -std=c99 -O2 -DMCU_HOST_TEST -Ifirmware -Itests/mcu08a_8052 \
    -Ibuild-final/gen tests/test_firmware_estop_l3c0.c tests/mcu08a_l3c0_uart.c \
    firmware/protocol.c firmware/queue.c firmware/led_matrix.c -o build-final/l3c0
python3 tests/mcu08a_trace_oracle.py build-final/l3c0 stop_at_tx_commit
python3 tests/test_mcu08a_trace_oracle.py build-final/l3c0
```

本文件记录本地实测与既有 CI；此 Draft 的新 CI 以实际 head 的 GitHub Actions/PR 验证信息为准，而非提前宣称通过。

## 4. 未解决的限制（明确留存，不自动继续）

- 急停缺陷依然存在。生产 L3C 修复未经单独授权、未实施；软件锁存不能保证立即物理安静。条件嵌套模拟不证明真实优先级；watchdog 四次读不是时间上界；生成探针并非真实指令级、ISR 或电路时序。终止循环首次进入并非长期实物静态状态验证。
- 冻结 SDCC 基线 DSEG 127 B、相邻余量 1 B，SSEG 静态 92 B，不代表动态栈峰值。独立 #12 未集成；真实堆栈/寄存器保存与时界未验证。
- 真正 AI API、真实板型号与时钟、供电/引脚、UART、烧录、LED、急停响应、硬件栈高水位未获得实物通过证据。L4 不执行。禁止接任何电机/执行器；不得称为实际机械安全系统。若未来重启，需先独立审批生产修复及 LED-only 实物验收，而非绕过安全条件。
- 保持 main 不变，不合并 Draft，仓库保留。最终交付是已获授权工作和可复现的工程档案，不把未获授权/未执行事项假称为完成。日常维护从该项目退出；其他项目不受影响。

## 5. 交付与回滚

冻结主分支为可运行的软件演示版本；本 Draft 的测试工具与本报告可作为可复用资产，不需合并也可按各自 SHA checkout。关闭本新增 Draft 或撤销其独立测试/文档提交即可回滚本轮；不改其他 PR，不清理历史、不删除仓库。

**项目状态：正式收官（冻结，软件验证 / 硬件未验证）。没有后续主动工单或隐含合并许可。**
