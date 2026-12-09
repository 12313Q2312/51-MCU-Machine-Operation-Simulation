"""Generate host-only observed copies of the exact source statements under test.

No production files are written. Exact-match guards fail closed if the source
structure changes; a future repair must explicitly re-review the probes.
"""
import argparse
from pathlib import Path


def replace_exact(text, old, new, count):
    actual = text.count(old)
    if actual != count:
        raise ValueError(f"probe anchor {old!r}: expected {count}, got {actual}")
    return text.replace(old, new)


def generate(firmware, output):
    main = (firmware / "main.c").read_text(encoding="utf-8")
    hal = (firmware / "hal_map.h").read_text(encoding="utf-8")
    # INT0, STM32 EXTI, and main polling: probe AFTER the assignment.
    main = replace_exact(main, "system_running = 0;",
                         "system_running = 0; l3c0_latch(system_running);", 3)
    # The first iteration of the permanent main-context terminal loop, NOT
    # an earlier RUN_OFF/ERR_ON write. Host escape happens only here.
    main = replace_exact(main, "while (1) {\n        /* T0 已关闭, 空循环 */",
                         "while (1) {\n        l3c0_terminal();\n        /* T0 已关闭, 空循环 */", 1)
    # Only the SDCC branch. The registered host SBUF lvalue is checked by the
    # hook after the actual store and before returning from the real macro.
    prefix, separator, sdcc = hal.partition("#elif defined(MCU_8051)")
    if not separator or "#elif defined(MCU_8051)" in sdcc:
        raise ValueError("expected exactly one SDCC HAL branch")
    sdcc = replace_exact(sdcc, "TI = 0; SBUF = (b);",
                         "TI = 0; SBUF = (b); l3c0_tx_commit((uint8_t)(b));", 1)
    output.mkdir(parents=True, exist_ok=True)
    (output / "l3c0_main.inc").write_text(main, encoding="utf-8")
    (output / "l3c0_hal.h").write_text(prefix + separator + sdcc, encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    generate(args.firmware, args.output)
