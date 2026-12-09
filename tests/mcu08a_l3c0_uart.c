/* Host observer of the real SDCC TX macro; generated copy adds one post-store probe. */
#include <stdint.h>
void l3c0_tx_commit(uint8_t byte);
#undef MCU_HOST_TEST
#define MCU_8051 1
#include "l3c0_hal.h"

void l3c0_uart_macro_write(uint8_t byte) {
    (void)hal_uart_read;
    HAL_UART_WRITE(byte);
}
