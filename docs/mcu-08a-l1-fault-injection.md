# MCU-08A-L1：急停故障注入诊断测试

## 授权与范围

本变更仅新增主机侧故障注入测试、CTest 注册和说明文档。严格不改 firmware/ 生产代码、不碰硬件、不修改 main、不自动合并。
基线 main `ac488e8ac297b983bc6d884b4201a720870a9e97`，`firmware/main.c` Blob `fcb2ccdde27a977de3e21b074eef53bd5e7565bf`。
冻结文档 `docs/FREEZE_HANDOFF_20261118.md` 已指出急停与帧处理竞争条件是执行器连接前的安全阻塞项。

## 测试技术

`tests/test_firmware_estop.c` 直接包含并执行真实 `firmware/main.c`，且链接真实 `protocol.c`、`queue.c` 和 `led_matrix.c`。测试专用 HAL 提供 UART、GPIO、寄存器和 INT0 调用边界；`setjmp/longjmp` 仅用于离开生产代码的无限停机循环，不进入固件构建。
无法模拟真实中断延迟、指令时序、电气行为、中断优先级和运行时栈深度，因此**不代表硬件安全验收**。

## 场景与状态

| CTest | 注入场景 | 基线预期 |
|---|---|---|
| mcu08a_estop_idle | 无帧时触发 INT0 | PASS：无 ACK、定时器停止 |
| mcu08a_estop_sticky | 停机后松开急停（无复位） | PASS：运行标志维持 0 |
| mcu08a_xfail_before_uart | 可读取合法帧时，进入 RX 检查后触发 INT0 | XFAIL：仍发 ACK 并重新点亮运行灯 |
| mcu08a_xfail_before_ack | 第一个 ACK 字节发送前触发 INT0 | XFAIL：仍发 ACK 并重新点亮运行灯 |
| mcu08a_xfail_continuous_uart | 持续 UART 数据，首次 RX 检查触发 INT0 | XFAIL：20 字节看门狗中止，安全停机未进入 |

XFAIL 是明确的**已知安全违规复现**，不是系统安全。`tests/check_mcu08a_xfail.py` 只有在目标程序返回精确诊断码 42 且输出 `MCU08A_KNOWN_RACE:` 时才认定为可复现；其他错误、崩溃或者修复后不再复现都会使 CTest 失败，提醒评审将 XFAIL 转为安全断言。

## 复现命令

```sh
cmake -S . -B build-mcu08a -DCMAKE_BUILD_TYPE=Debug
cmake --build build-mcu08a --target test_firmware_estop
ctest --test-dir build-mcu08a -R '^mcu08a_' -V --output-on-failure
./build-mcu08a/tests/test_firmware_estop before_uart  # 预期返回 42
```

在 Windows/MSVC 上从相应配置目录运行 `test_firmware_estop.exe`。既有 CMake CI 自动包含这五个 CTest 项。
生产行为修复、急停响应时间指标、板上运行、栈高水位和任何执行器连接均不在本次授权范围。回滚方式：关闭独立 Draft PR 或撤销单独测试提交。
