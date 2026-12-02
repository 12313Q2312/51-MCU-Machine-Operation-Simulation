# MCU-08A-L3A：急停故障注入扩展（主机诊断）

本次仅扩展测试和本文；生产 `firmware/` 不变，不访问硬件。新测试包含实际 `main.c` 并链接实际协议、队列和 LED 驱动；原 L1 用例保持原样。L2 不变量与定义见 [L2 设计](https://github.com/12313Q2312/51-MCU-Machine-Operation-Simulation/blob/c023384fa51b00d8a80011d15299a98f10ce8cb3/docs/mcu-08a-l2-estop-safety-design.md)（该文件位于独立 Draft #14）。

新测试记录其 mock HAL 中每次 ROW、COL、UART、RUN 和 ERR 输出提交，包括安全的零行与熄灯命令；日志溢出立即报错。记录的是目标寄存器写入的主机替身，并非物理波形；并没有记录所有内部 timer 寄存器写入。锁存时刻为主机调用真实 `INT0_ISR` 返回（其中唯一操作是将 `system_running` 置零）；锁存后 UART 提交、非零行选和 RUN_ON 计为禁止提交。扫描前还检查模拟的 EA、ET0、TR0 已开启。所有场景都检查完整日志，不能仅凭末态判断；诊断 XFAIL 使用 L1 wrapper，必须有精确返回码 42 与标记，崩溃和日志错误不算通过。

| 场景 | 主机观察 | CTest |
|---|---|---|
| scan_before_stop | 一次扫描完整结束后锁存，再停机；未见锁存后禁止提交 | PASS |
| scan_after_stop | 锁存后、主循环停用 T0 前调度一次扫描；锁存后非零行选 | XFAIL |
| stop_after_blank / stop_after_col | 在扫描关行后 / 写列后插入 INT0；随后非零行选 | XFAIL，**假设存在 ISR 嵌套的条件性顺序探索** |
| tx_block_first / tx_block_second | 首个 / 第二个 ACK 写入进入真实 8051 TX 宏，TI 替身持续为 0，第一次读取后插入急停；共读取 4 次后由 watchdog 中断，未抵达停机边界。第二例记录首字节 CC 在锁存前提交 | XFAIL，**真实 8051 宏的主机替身执行** |

4 次 TI 读取只是确定性退出条件，不是时间上界，也不证明真实外设在该次数后会发生任何动作。单独编译单元展开未修改的 `hal_map.h` 8051 `HAL_UART_WRITE`，测试头文件以函数访问器替代 TI/SBUF：TI 读取保持低电平，在已等待后调用真实 INT0，再由 watchdog 中止；SBUF 赋值返回后才记录提交。它不是目标编译、真实 SFR 或电气行为，未执行 STM32 的 TXE 宏。固件初始化将 51 的 TI 设置为 1；首字节未就绪属于注入故障，不是正常启动的断言。已提交的首字节可能仍在硬件中发送，此模型不提供物理线状态。

`stop_after_blank` 和 `stop_after_col` 直接在 T0 扫描回调中调用 INT0，以探索中途交错；当前主机模型没有中断控制器、优先级和 pending 行为，不能声称该嵌套在目标上一定可能。源代码未显式设置 51 的中断优先级，应依具体配置及实物验证。`scan_after_stop` 只探索两个 ISR 顺序执行、T0 尚未被主循环停用的情况，也不是周期精确的目标模拟。GPIO 极性、真实指令/中断延迟、引脚和硬件急停没有被验证。错误灯点亮和 ROW=0 等安全输出被允许，但不代表物理机械安全。

```sh
cmake -S . -B build-mcu08a -DCMAKE_BUILD_TYPE=Debug
cmake --build build-mcu08a --target test_firmware_estop test_firmware_estop_l3a
ctest --test-dir build-mcu08a -R '^mcu08a_' -V --output-on-failure
```

多配置生成器运行 CTest 时加 `-C Debug`。绿色的 XFAIL 是已知或模型条件下的违规复现，不能视为安全通过；未来修复必须把对应 XFAIL 转换成直接的安全断言。回滚只需撤销本次测试提交或关闭其 Draft PR；无需改变 main、其他 PR 或硬件。
