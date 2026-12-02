/* Test-only replacement for SDCC SFR declarations; never built for a board. */
#include <stdint.h>
uint8_t *mcu08a_test_ti(void);
uint8_t *mcu08a_test_sbuf(void);
#define TI (*mcu08a_test_ti())
#define RI (*mcu08a_test_ti()) /* unused receive macro; only TX is exercised */
#define SBUF (*mcu08a_test_sbuf())
