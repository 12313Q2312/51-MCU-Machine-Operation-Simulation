/* MCU-08A-L1: test-only HAL injection into the REAL production main.c.
 * Real parser, queue and LED implementations are linked separately.
 * Does not model actual timing, silicon electrical effects or ISR priority.
 */
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "hal_map.h" /* MCU_HOST_TEST first, before MCU_8051 */
#include "protocol.h"
#include "queue.h"
#include "led_matrix.h"

#define MCU_8051 1
#define __idata
#define __interrupt(n)
static uint8_t TH0, TL0, TMOD, ET0, TR0, IT0, EX0, EA;
static jmp_buf stop_escape;
static unsigned uart_read_count, uart_write_count, writes_after_stop;
static unsigned run_on_after_stop, run_off_count, err_on_count;
static uint8_t uart_out[16], pin_pressed, stop_in_progress, interrupt_injected, last_row;
enum Injection { IDLE_STOP, BEFORE_UART, BEFORE_ACK, CONTINUOUS_UART, STICKY_STOP };
static enum Injection injection;
void INT0_ISR(void); /* Defined in the included production source */
static void inject_stop(void) { pin_pressed = interrupt_injected = 1; INT0_ISR(); }
void hal_host_write_row(uint8_t v) { last_row = v; }
void hal_host_write_col(uint8_t v) { (void)v; }
static int mock_rx_available(void) {
    if (!interrupt_injected && injection != BEFORE_ACK) inject_stop();
    if (injection == CONTINUOUS_UART) return 1;
    if (injection == IDLE_STOP || injection == STICKY_STOP) return 0;
    return uart_read_count < 10;
}
static uint8_t mock_uart_read(void) {
    /* Valid 10-byte line frame at (0,0), XOR checksum AA. */
    static const uint8_t frame[10] = {0xAA, 0, 0, 0, 0, 0, 0, 0, 0, 0xAA};
    if (injection == CONTINUOUS_UART && uart_read_count >= 20)
        longjmp(stop_escape, 2); /* watchdog on otherwise unbounded RX loop */
    return frame[(uart_read_count++) % 10];
}
static void mock_uart_write(uint8_t byte) {
    if (injection == BEFORE_ACK && !interrupt_injected) inject_stop();
    if (uart_write_count < sizeof(uart_out)) uart_out[uart_write_count] = byte;
    ++uart_write_count;
    if (interrupt_injected) ++writes_after_stop;
}
static void mock_run_on(void) { if (interrupt_injected) ++run_on_after_stop; }
static void mock_run_off(void) { ++run_off_count; stop_in_progress = 1; }
static void mock_error_on(void) {
    ++err_on_count;
    if (stop_in_progress) longjmp(stop_escape, 1); /* escape infinite stop */
}
#define HAL_UART_INIT()       ((void)0)
#define HAL_UART_RX_AVAIL()   mock_rx_available()
#define HAL_UART_READ()      mock_uart_read()
#define HAL_UART_WRITE(b)    mock_uart_write((uint8_t)(b))
#define HAL_ESTOP_READ()      (pin_pressed)
#define HAL_LED_RUN_ON()      mock_run_on()
#define HAL_LED_RUN_OFF()     mock_run_off()
#define HAL_LED_ERR_ON()      mock_error_on()
#define main firmware_main_under_test
#include "../firmware/main.c"
#undef main

static int run_case(enum Injection chosen, const char *name) {
    int escaped;
    injection = chosen;
    TH0 = TL0 = TMOD = ET0 = TR0 = IT0 = EX0 = EA = 0;
    uart_read_count = uart_write_count = writes_after_stop = 0;
    run_on_after_stop = run_off_count = err_on_count = 0;
    pin_pressed = stop_in_progress = interrupt_injected = last_row = 0;
    system_running = 1; /* one-shot simulated reset, NOT a hardware reset test */

    escaped = setjmp(stop_escape);
    if (escaped == 0) {
        firmware_main_under_test();
        fprintf(stderr, "HARNESS_ERROR: firmware returned unexpectedly\n");
        return 2;
    }
    if (!interrupt_injected || system_running != 0) {
        fprintf(stderr, "HARNESS_ERROR: INT0 did not latch stop\n");
        return 2;
    }
    if (chosen == CONTINUOUS_UART) {
        if (escaped != 2 || uart_read_count != 20 || run_off_count != 0) {
            fprintf(stderr, "HARNESS_ERROR: continuous-UART watchdog mismatch\n");
            return 2;
        }
        printf("MCU08A_KNOWN_RACE: %s: RX loop consumed %u bytes after INT0 without stopping\n",
               name, uart_read_count);
        return 42;
    }
    if (escaped != 1 || !run_off_count || !err_on_count || TR0 || ET0 || last_row != 0) {
        fprintf(stderr, "HARNESS_ERROR: emergency_stop did not reach HAL stop boundary\n");
        return 2;
    }
    if (chosen == IDLE_STOP || chosen == STICKY_STOP) {
        if (uart_write_count || run_on_after_stop) {
            fprintf(stderr, "SAFETY_FAILURE: idle stop produced output\n");
            return 42;
        }
        if (chosen == STICKY_STOP) {
            pin_pressed = 0; /* releasing pin without resetting does not rearm */
            if (system_running) return 42;
        }
        printf("MCU08A_PASS: %s: stop latched, timers off, no ACK\n", name);
        return 0;
    }
    if (uart_write_count == 2 && uart_out[0] == 0xCC && uart_out[1] == 1 &&
        writes_after_stop == 2 && run_on_after_stop == 1) {
        printf("MCU08A_KNOWN_RACE: %s: ACK CC 01 and RUN_ON occurred after INT0\n", name);
        return 42;
    }
    if (!uart_write_count && !writes_after_stop && !run_on_after_stop) {
        printf("MCU08A_PASS: %s: no ACK or RUN_ON after INT0\n", name);
        return 0;
    }
    fprintf(stderr, "HARNESS_ERROR: unexpected output writes=%u after=%u LED=%u\n",
            uart_write_count, writes_after_stop, run_on_after_stop);
    return 2;
}
int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s {idle|before_uart|before_ack|continuous_uart|sticky}\n", argv[0]);
        return 2;
    }
    if (!strcmp(argv[1], "idle")) return run_case(IDLE_STOP, argv[1]);
    if (!strcmp(argv[1], "before_uart")) return run_case(BEFORE_UART, argv[1]);
    if (!strcmp(argv[1], "before_ack")) return run_case(BEFORE_ACK, argv[1]);
    if (!strcmp(argv[1], "continuous_uart")) return run_case(CONTINUOUS_UART, argv[1]);
    if (!strcmp(argv[1], "sticky")) return run_case(STICKY_STOP, argv[1]);
    fprintf(stderr, "HARNESS_ERROR: unknown case\n");
    return 2;
}
