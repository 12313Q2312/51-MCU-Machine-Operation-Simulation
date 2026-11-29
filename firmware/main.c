/**
 * firmware/main.c — MCU 固件主程序
 *
 * 平台: 51 MCU (STC89C52, 11.0592MHz) / STM32F103 (通过 HAL 宏切换)
 * 编译器: SDCC (51) / Keil C51 / arm-none-eabi-gcc (STM32)
 *
 * 主循环:
 *   1. 从 UART 接收 PC 发来的帧数据
 *   2. 解码后放入环形队列
 *   3. 逐帧取出, 映射到 8x8 LED 点阵
 *   4. 2ms 定时中断刷新一行 (逐行动态扫描)
 *
 * 移植到新平台: 只需修改 hal_map.h 和中断初始化。
 */
#include "hal_map.h"
#include "protocol.h"
#include "led_matrix.h"
#include "queue.h"

/* ---- 中断关键字适配 ---- */
/* SDCC 用 __interrupt(N), Keil C51 用 interrupt N */
#ifdef MCU_KEIL
  #define ISR_INT0  interrupt 0
  #define ISR_T0    interrupt 1
#else
  #define ISR_INT0  __interrupt(0)
  #define ISR_T0    __interrupt(1)
#endif

/* ---- 全局状态 ---- */
/*
 * SDCC on STC89C52 (8052 core): put the bounded receive queue in
 * indirectly addressable internal RAM, freeing scarce direct DSEG bytes.
 * Do not enable this on 128-byte-only 8051 devices.
 */
#if defined(MCU_8051)
static __idata FrameQueue frame_queue;
#else
static FrameQueue frame_queue;
#endif
static volatile uint8_t system_running = 1;  /* 急停标志 */
#if defined(MCU_KEIL) || defined(MCU_STM32)
static volatile uint32_t tick_counter = 0;   /* 2ms tick 计数 */
#endif

/* ---- 帧就绪回调: 主循环里 protocol_feed 凑满合法帧后调用，不在 ISR 中 ---- */
static void on_frame_received(const FrameData* data) {
    if (!queue_push(&frame_queue, data)) {
        HAL_LED_ERR_ON();  /* 队列满 → 错误指示 */
    }
}

/* ---- 急停中断 (51: INT0; STM32: EXTI) ---- */
#if defined(MCU_8051) || defined(MCU_KEIL)
void INT0_ISR(void) ISR_INT0 {
    system_running = 0;
}
#elif defined(MCU_STM32)
void EXTI0_IRQHandler(void) {
    if (__HAL_GPIO_EXTI_GET_IT(ESTOP_PIN)) {
        __HAL_GPIO_EXTI_CLEAR_IT(ESTOP_PIN);
        system_running = 0;
    }
}
#endif

/* ---- 定时器中断: 2ms 间隔, 刷新 LED 行扫描 ---- */
#if defined(MCU_8051) || defined(MCU_KEIL)
/*
 * T0 中断, 模式 1 (16 位自动重载)
 *
 * 11.0592MHz, 12T 模式:
 *   机器周期 = 12/11059200 ≈ 1.085us
 *   2ms = 2000us → 2000/1.085 ≈ 1843 个计数
 *   重载值 = 65536 - 1843 = 63693 = 0xF8CD
 */
void T0_ISR(void) ISR_T0 {
    TH0 = 0xF8;
    TL0 = 0xCD;
    led_scan_row();
#ifdef MCU_KEIL
    tick_counter++;
#endif
}

/*
 * 软件延时 (11.0592MHz, 12T)
 * 内层循环约 8 机器周期/次 → 约 8.68us/次
 * 115 次 ≈ 1ms
 */
void _delay_ms(uint16_t ms) {
    while (ms--) {
        volatile uint16_t i;
        for (i = 0; i < 115; i++) { /* ~1ms */ }
    }
}

#elif defined(MCU_STM32)
void SysTick_Handler(void) {
    tick_counter++;
    if ((tick_counter % 2) == 0) {
        led_scan_row();
    }
    HAL_IncTick();
}
#endif

/* ---- 初始化 ---- */
static void system_init(void) {
    queue_init(&frame_queue);
    led_clear();
    protocol_reset();

#if defined(MCU_8051) || defined(MCU_KEIL)
    HAL_UART_INIT();

    /* T0: 模式 1, 16 位定时器, 2ms 周期 */
    TMOD = (TMOD & 0xF0) | 0x01;
    TH0 = 0xF8;   /* 2ms @ 11.0592MHz */
    TL0 = 0xCD;
    ET0 = 1;      /* 使能 T0 中断 */
    TR0 = 1;      /* 启动 T0 */

    /* INT0: 下降沿触发 */
    IT0 = 1;
    EX0 = 1;

    EA = 1;       /* 全局中断 */

    HAL_LED_RUN_ON();
#endif
}

/* ---- 安全停机: 关闭定时器, 熄灭所有 LED ---- */
static void emergency_stop(void) {
#if defined(MCU_8051) || defined(MCU_KEIL)
    TR0 = 0;  /* 停止 T0 定时器 — 防止 ISR 与主循环竞态 */
    ET0 = 0;
#elif defined(MCU_STM32)
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;
#endif

    led_clear();
    HAL_WRITE_ROW(0x00);  /* 关闭所有行驱动 */
    HAL_LED_RUN_OFF();
    HAL_LED_ERR_ON();

    /* 死循环: 不再扫描, 仅保持 LED 全灭状态 */
    while (1) {
        /* T0 已关闭, 空循环 */
    }
}

/* ---- 主循环 ---- */
#if defined(MCU_8051) || defined(MCU_KEIL)
void main(void) {
#else
int main(void) {
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USART1_UART_Init();
#endif

    system_init();

    /* 坐标范围: 与 PC 端 protocol.cpp 同步 (统一使用 0-65535) */
    const uint16_t x_min = 0, x_max = 65535;
    const uint16_t y_min = 0, y_max = 65535;
    uint32_t frame_seq = 0;

    while (system_running) {
        /* 1. 检查 UART 接收 */
        while (HAL_UART_RX_AVAIL()) {
            uint8_t byte = HAL_UART_READ();
            /* 短帧、校验失败、未知运动类型不会回调，因此无 ACK、光点不变。 */
            protocol_feed(byte, on_frame_received);
        }

        /* 2. 处理队列中的帧 */
        FrameData data;
        if (queue_pop(&frame_queue, &data)) {
            frame_seq++;
            /* 清屏后绘制新点 (单点模式) */
            led_clear();
            led_plot_point(data.x, data.y, x_min, x_max, y_min, y_max);

            /* 发送 ACK 回 PC */
            HAL_UART_WRITE(0xCC);  /* ACK */
            HAL_UART_WRITE((uint8_t)(frame_seq & 0xFF));

            HAL_LED_RUN_ON();
        }

        /* 3. 急停检测 */
        if (HAL_ESTOP_READ()) {
            system_running = 0;
        }
    }

    /* 停机: 安全关闭所有外设 */
    emergency_stop();

#ifdef MCU_STM32
    return 0;
#endif
}
