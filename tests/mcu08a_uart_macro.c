/* Expand the unchanged 8051 HAL macro against test-only SFR accessors. */
#undef MCU_HOST_TEST
#define MCU_8051 1
#include "../firmware/hal_map.h"

void mcu08a_uart_macro_write(uint8_t byte) {
    (void)hal_uart_read; /* production header also defines this unused helper */
    HAL_UART_WRITE(byte);
}
