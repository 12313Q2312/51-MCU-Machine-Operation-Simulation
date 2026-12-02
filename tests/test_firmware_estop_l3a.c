/* MCU-08A-L3A: host-only HAL fault/order exploration; no target timing model. */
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
            SCAN_AFTER_STOP, STOP_AFTER_BLANK, STOP_AFTER_COL };
enum Output { ROW, COL, UART, RUN_ON, RUN_OFF, ERR_ON };
struct Event { enum Output kind; unsigned value; unsigned after_latch; };
static struct Event events[64];
static unsigned event_count, rx_count, tx_calls, polls, forbidden;
static uint8_t pin_pressed, latched, stop_entered, in_scan, ti, sbuf;
static enum Mode mode;
void INT0_ISR(void);
void T0_ISR(void);
void mcu08a_uart_macro_write(uint8_t byte);

static void event(enum Output kind, unsigned value) {
    if (event_count == sizeof(events) / sizeof(events[0])) {
        fprintf(stderr, "HARNESS_ERROR: output log overflow\n");
        longjmp(escape, 3);
    }
    events[event_count].kind = kind;
    events[event_count].value = value;
    events[event_count].after_latch = latched;
    ++event_count;
    if (latched && ((kind == ROW && value != 0) || kind == UART || kind == RUN_ON))
        ++forbidden;
}
static void inject_stop(void) {
    pin_pressed = 1;
    INT0_ISR();
    latched = 1; /* record after the real ISR sets system_running to 0 */
}
void hal_host_write_row(uint8_t value) {
    event(ROW, value);
    if (in_scan && mode == STOP_AFTER_BLANK && !latched && value == 0) inject_stop();
}
void hal_host_write_col(uint8_t value) {
    event(COL, value);
    if (in_scan && mode == STOP_AFTER_COL && !latched) inject_stop();
}
static void scan(void) {
    if (!EA || !ET0 || !TR0) {
        fprintf(stderr, "HARNESS_ERROR: scan dispatched while disabled\n");
        longjmp(escape, 3);
    }
    in_scan = 1;
    T0_ISR();
    in_scan = 0;
}
static int rx_available(void) {
    if (mode >= SCAN_BEFORE_STOP && !latched) {
        if (mode == SCAN_AFTER_STOP) { inject_stop(); scan(); }
        else { scan(); if (!latched) inject_stop(); }
    }
    return mode < SCAN_BEFORE_STOP && rx_count < 10;
}
static uint8_t uart_read(void) {
    static const uint8_t frame[10] = {0xAA,0,0,0,0,0,0,0,0,0xAA};
    return frame[rx_count++];
}
uint8_t *mcu08a_test_ti(void) {
    if ((mode == TX_BLOCK_FIRST && tx_calls == 1) ||
        (mode == TX_BLOCK_SECOND && tx_calls == 2)) {
        if (polls == 1 && !latched) inject_stop(); /* already observed TI=0 */
        if (polls == 4) longjmp(escape, 2); /* bounded watchdog */
        ++polls;
        ti = 0;
    }
    return &ti;
}
uint8_t *mcu08a_test_sbuf(void) { return &sbuf; }
static void uart_write(uint8_t byte) {
    ++tx_calls;
    ti = 1; /* ready unless a case injects a permanently low TI at this call */
    mcu08a_uart_macro_write(byte);
    if (sbuf != byte || ti != 0) {
        fprintf(stderr, "HARNESS_ERROR: unexpected SFR values after UART macro\n");
        longjmp(escape, 3);
    }
    event(UART, sbuf); /* the macro has completed its test-SFR assignment */
}
static void run_on(void) { event(RUN_ON, 1); }
static void run_off(void) { event(RUN_OFF, 0); stop_entered = 1; }
static void err_on(void) { event(ERR_ON, 1); if (stop_entered) longjmp(escape, 1); }
#define HAL_UART_INIT() ((void)0)
#define HAL_UART_RX_AVAIL() rx_available()
#define HAL_UART_READ() uart_read()
#define HAL_UART_WRITE(b) uart_write((uint8_t)(b))
#define HAL_ESTOP_READ() (pin_pressed)
#define HAL_LED_RUN_ON() run_on()
#define HAL_LED_RUN_OFF() run_off()
#define HAL_LED_ERR_ON() err_on()
#define main firmware_main_under_test
#include "../firmware/main.c"
#undef main

static int run(enum Mode chosen, const char *name) {
    static const char *names[] = {"ROW", "COL", "UART", "RUN_ON", "RUN_OFF", "ERR_ON"};
    unsigned i, uart_before = 0, rows_after = 0, first_uart = 0;
    int escaped;
    mode = chosen;
    escaped = setjmp(escape);
    if (escaped == 0) { firmware_main_under_test(); return 2; }
    printf("TRACE %s (latch marks ISR completion; commits only):\n", name);
    for (i = 0; i < event_count; ++i) {
        printf("  %u %s 0x%02X %s\n", i, names[events[i].kind], events[i].value,
               events[i].after_latch ? "after_latch" : "before_latch");
        if (events[i].kind == UART && !events[i].after_latch) {
            if (!uart_before) first_uart = events[i].value;
            ++uart_before;
        }
        if (events[i].kind == ROW && events[i].value && events[i].after_latch) ++rows_after;
    }
    if (escaped == 3 || !latched || system_running != 0) {
        fprintf(stderr, "HARNESS_ERROR: missing latch or invalid trace\n"); return 2;
    }
    if (mode == TX_BLOCK_FIRST || mode == TX_BLOCK_SECOND) {
        unsigned expected = mode == TX_BLOCK_FIRST ? 0 : 1;
        if (escaped != 2 || polls != 4 || stop_entered || uart_before != expected || forbidden ||
            tx_calls != expected + 1 || (expected && first_uart != 0xCC) || !TR0 || !ET0 ||
            event_count != expected + 1 || events[0].kind != RUN_ON || events[0].after_latch ||
            (expected && (events[1].kind != UART || events[1].after_latch))) {
            fprintf(stderr, "HARNESS_ERROR: blocked TX trace mismatch\n"); return 2;
        }
        printf("MCU08A_KNOWN_RACE: %s: 8051 macro still polling test TI after latch; watchdog 4 reads; no stop boundary\n", name);
        return 42;
    }
    if (escaped != 1 || !stop_entered || TR0 || ET0 || uart_before || event_count != 7 ||
        events[0].kind != RUN_ON || events[0].after_latch ||
        events[1].kind != ROW || events[1].value != 0 ||
        events[2].kind != COL || events[2].value != 0 ||
        events[3].kind != ROW || events[3].value != 1 ||
        events[4].kind != ROW || events[4].value != 0 || !events[4].after_latch ||
        events[5].kind != RUN_OFF || events[6].kind != ERR_ON ||
        events[1].after_latch != (mode == SCAN_AFTER_STOP) ||
        events[2].after_latch != (mode == SCAN_AFTER_STOP || mode == STOP_AFTER_BLANK) ||
        events[3].after_latch != (mode != SCAN_BEFORE_STOP)) {
        fprintf(stderr, "HARNESS_ERROR: scan/stop trace mismatch\n"); return 2;
    }
    if (mode == SCAN_BEFORE_STOP) {
        if (forbidden || rows_after) { fprintf(stderr, "SAFETY_FAILURE: unexpected post-latch output\n"); return 42; }
        printf("MCU08A_PASS: %s: scan completed before latch\n", name); return 0;
    }
    if (forbidden != 1 || rows_after != 1) {
        fprintf(stderr, "HARNESS_ERROR: expected exactly one post-latch row enable\n"); return 2;
    }
    printf("MCU08A_KNOWN_RACE: %s: row enabled after latch\n", name);
    return 42;
}
int main(int argc, char **argv) {
    static const char *cases[] = {"tx_block_first", "tx_block_second", "scan_before_stop",
                                  "scan_after_stop", "stop_after_blank", "stop_after_col"};
    unsigned i;
    if (argc != 2) { fprintf(stderr, "HARNESS_ERROR: expected case\n"); return 2; }
    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i)
        if (!strcmp(argv[1], cases[i])) return run((enum Mode)i, argv[1]);
    fprintf(stderr, "HARNESS_ERROR: unknown case\n"); return 2;
}
