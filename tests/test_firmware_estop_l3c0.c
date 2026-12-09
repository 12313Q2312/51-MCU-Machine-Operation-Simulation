/* Host-only order/liveness observations. Not a target interrupt/timing model. */
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hal_map.h"
#include "protocol.h"
#include "queue.h"
#include "led_matrix.h"

#define MCU_8051 1
#define __idata
#define __interrupt(n)
static uint8_t TH0, TL0, TMOD, ET0, TR0, IT0, EX0, EA;
static jmp_buf escape;
enum Mode { TX_BLOCK_FIRST, TX_BLOCK_SECOND, SCAN_BEFORE_STOP,
            SCAN_AFTER_STOP, STOP_AFTER_BLANK, STOP_AFTER_COL,
            NORMAL_ACK_THEN_STOP, STOP_AT_TX_COMMIT };
static enum Mode mode;
static unsigned event_count, rx_count, tx_calls, polls;
static uint8_t pin_pressed, in_scan, ti, sbuf;
void INT0_ISR(void);
void T0_ISR(void);
void l3c0_uart_macro_write(uint8_t byte);
static unsigned actual_running(void);

static void fail(const char *reason) {
    fprintf(stderr, "HARNESS_ERROR: %s\n", reason);
    longjmp(escape, 3);
}
static void event(const char *kind, unsigned value) {
    if (++event_count > 128) fail("trace overflow");
    printf("EV %s %u %u\n", kind, value, actual_running());
}
static void l3c0_latch(uint8_t running) {
    if (running != 0) fail("invalid latch state");
    event("LATCH", running);
}
static void l3c0_terminal(void) {
    event("TERMINAL", (unsigned)(2 * TR0 + ET0));
    longjmp(escape, 1);
}
static void inject_stop(void) {
    if (pin_pressed) fail("duplicate injection");
    pin_pressed = 1;
    event("REQUEST", 1);
    if (!EA || !EX0) fail("INT0 injection while disabled");
    event("ISR_ENTER", 0);
    INT0_ISR();
    event("ISR_EXIT", 0);
}
void hal_host_write_row(uint8_t value) {
    event("ROW", value);
    if (in_scan && mode == STOP_AFTER_BLANK && !pin_pressed && value == 0) inject_stop();
}
void hal_host_write_col(uint8_t value) {
    event("COL", value);
    if (in_scan && mode == STOP_AFTER_COL && !pin_pressed) inject_stop();
}
static void scan(void) {
    if (!EA || !ET0 || !TR0) fail("scan dispatched while disabled");
    in_scan = 1;
    event("SCAN_ENTER", 0);
    T0_ISR();
    event("SCAN_EXIT", 0);
    in_scan = 0;
}
static int rx_available(void) {
    if (mode >= SCAN_BEFORE_STOP && mode <= STOP_AFTER_COL && !pin_pressed) {
        if (mode == SCAN_AFTER_STOP) { inject_stop(); scan(); }
        else { scan(); if (!pin_pressed) inject_stop(); }
    }
    if (mode == NORMAL_ACK_THEN_STOP && tx_calls == 2 && !pin_pressed) inject_stop();
    return (mode < SCAN_BEFORE_STOP || mode >= NORMAL_ACK_THEN_STOP) && rx_count < 10;
}
static uint8_t uart_read(void) {
    static const uint8_t frame[10] = {0xAA,0,0,0,0,0,0,0,0,0xAA};
    if (rx_count >= sizeof(frame)) fail("unexpected RX read");
    return frame[rx_count++];
}
uint8_t *mcu08a_test_ti(void) {
    if ((mode == TX_BLOCK_FIRST && tx_calls == 1) ||
        (mode == TX_BLOCK_SECOND && tx_calls == 2)) {
        if (polls == 1 && !pin_pressed) inject_stop();
        if (polls == 4) {
            event("WATCHDOG", polls);
            longjmp(escape, 2);
        }
        ++polls;
        ti = 0;
    }
    return &ti;
}
uint8_t *mcu08a_test_sbuf(void) { return &sbuf; }
void l3c0_tx_commit(uint8_t byte) {
    if (sbuf != byte || ti != 0) fail("SFR mismatch at actual TX commit");
    event("TX_COMMIT", sbuf);
    /* Controlled host order exploration: request after the store, before
       the macro returns. This does not simulate physical UART timing. */
    if (mode == STOP_AT_TX_COMMIT && tx_calls == 1 && !pin_pressed) inject_stop();
}
static void uart_write(uint8_t byte) {
    ++tx_calls;
    ti = 1;
    event("TX_BEGIN", byte);
    l3c0_uart_macro_write(byte);
    event("TX_END", byte);
}
static void run_on(void) { event("RUN", 1); }
static void run_off(void) { event("RUN", 0); }
static void err_on(void) { event("ERR", 1); }
#define HAL_UART_INIT() ((void)0)
#define HAL_UART_RX_AVAIL() rx_available()
#define HAL_UART_READ() uart_read()
#define HAL_UART_WRITE(b) uart_write((uint8_t)(b))
#define HAL_ESTOP_READ() (pin_pressed)
#define HAL_LED_RUN_ON() run_on()
#define HAL_LED_RUN_OFF() run_off()
#define HAL_LED_ERR_ON() err_on()
#define main firmware_main_under_test
#include "l3c0_main.inc"
#undef main

static unsigned actual_running(void) { return system_running; }

int main(int argc, char **argv) {
    static const char *cases[] = {"tx_block_first", "tx_block_second",
        "scan_before_stop", "scan_after_stop", "stop_after_blank",
        "stop_after_col", "normal_ack_then_stop", "stop_at_tx_commit"};
    unsigned i;
    int escaped;
    if (argc != 2) return 2;
    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i)
        if (!strcmp(argv[1], cases[i])) break;
    if (i == sizeof(cases)/sizeof(cases[0])) return 2;
    mode = (enum Mode)i;
    escaped = setjmp(escape);
    if (escaped == 0) { firmware_main_under_test(); return 2; }
    if (escaped == 1 || escaped == 2) {
        printf("END %s\n", escaped == 1 ? "terminal" : "watchdog");
        return escaped == 1 ? 0 : 42;
    }
    return 2;
}
