"""Mutate real positive traces to ensure the L3C-0 observer fails closed."""
import sys
import unittest

from instrument_mcu08a_l3c0 import replace_exact
from mcu08a_trace_oracle import judge, replay, TraceError


class OracleMutationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scan, _, _ = replay(EXECUTABLE, "scan_before_stop")
        cls.ack, _, _ = replay(EXECUTABLE, "normal_ack_then_stop")
        cls.block, _, _ = replay(EXECUTABLE, "tx_block_first")
        cls.tx_boundary, _, _ = replay(EXECUTABLE, "stop_at_tx_commit")

    def test_positive_controls(self):
        for trace in (self.scan, self.ack):
            result = judge(trace, 0)
            self.assertTrue(result.terminal)
            self.assertEqual(result.violations, ())

    def test_row_inside_int0_after_actual_latch(self):
        mutated = self.scan.replace("EV ISR_EXIT 0 0", "EV ROW 1 0\nEV ISR_EXIT 0 0", 1)
        self.assertNotEqual(mutated, self.scan)
        self.assertEqual(judge(mutated, 0).violations, ("POST_LATCH_ROW",))

    def test_run_inside_int0_after_actual_latch(self):
        mutated = self.scan.replace("EV ISR_EXIT 0 0", "EV RUN 1 0\nEV ISR_EXIT 0 0", 1)
        self.assertNotEqual(mutated, self.scan)
        self.assertEqual(judge(mutated, 0).violations, ("POST_LATCH_RUN",))

    def test_actual_tx_not_macro_return(self):
        # Real first SBUF write is before latch but its return is after latch;
        # second SBUF write is after latch. Returning alone is not a commit.
        result = judge(self.tx_boundary, 0)
        self.assertEqual(result.commits, ((204, False), (1, True)))
        self.assertEqual(result.violations, ("POST_LATCH_TX", "POST_LATCH_RUN"))

    def test_store_inside_tx_before_return_after_latch(self):
        lines = self.ack.splitlines()
        a = lines.index("EV REQUEST 1 1")
        b = lines.index("EV ISR_EXIT 0 0") + 1
        latch = lines[a:b]
        del lines[a:b]
        pos = lines.index("EV TX_COMMIT 204 1")
        lines[pos:pos] = latch
        # All events after the actual latch must report the real stopped state.
        after = lines.index("EV ISR_EXIT 0 0") + 1
        for i in range(after, len(lines)):
            if lines[i].startswith("EV "):
                lines[i] = lines[i].rsplit(" ", 1)[0] + " 0"
        result = judge("\n".join(lines), 0)
        self.assertEqual(result.commits, ((204, True), (1, True)))
        self.assertEqual(result.violations, ("POST_LATCH_TX", "POST_LATCH_TX", "POST_LATCH_RUN"))

    def test_early_safe_outputs_are_not_terminal(self):
        # The previous ERR_ON longjmp could report this incomplete trace as pass.
        marker = "EV ISR_EXIT 0 0"
        prefix = self.scan.split(marker)[0]
        fake = prefix + "EV ROW 0 0\nEV RUN 0 0\nEV ERR 1 0\nEV TERMINAL 0 0\nEND terminal\n"
        with self.assertRaisesRegex(TraceError, "premature terminal"):
            judge(fake, 0)

    def test_missing_terminal_even_with_safe_outputs(self):
        with self.assertRaisesRegex(TraceError, "incomplete trace"):
            judge(self.scan.replace("EV TERMINAL 0 0\n", ""), 0)

    def test_unsafe_timer_rejected(self):
        with self.assertRaisesRegex(TraceError, "not safe"):
            judge(self.scan.replace("EV TERMINAL 0 0", "EV TERMINAL 1 0"), 0)

    def test_missing_latch_cannot_hide_running_state(self):
        with self.assertRaisesRegex(TraceError, "disagrees"):
            judge(self.scan.replace("EV LATCH 0 0\n", "", 1), 0)

    def test_missing_tx_store_cannot_be_inferred_from_return(self):
        with self.assertRaisesRegex(TraceError, "without matching store"):
            judge(self.ack.replace("EV TX_COMMIT 204 1\n", ""), 0)

    def test_watchdog_is_failure_not_pass(self):
        self.assertEqual(judge(self.block, 42).violations, ("STOP_NOT_REACHED",))
        with self.assertRaisesRegex(TraceError, "invalid process outcome"):
            judge(self.block, 0)

    def test_crash_or_garbage_not_known_race(self):
        for trace, code in ((self.scan, 3), ("MCU08A_KNOWN_RACE: bogus", 42),
                            (self.scan.replace("EV ISR_EXIT", "EV UNKNOWN", 1), 0)):
            with self.assertRaises(TraceError):
                judge(trace, code)

    def test_anchor_drift_fails_closed(self):
        with self.assertRaises(ValueError):
            replace_exact("different statement", "system_running = 0;", "probe", 1)
        with self.assertRaises(ValueError):
            replace_exact("xx", "x", "probe", 1)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_mcu08a_trace_oracle.py EXECUTABLE")
    EXECUTABLE = sys.argv.pop()
    unittest.main(verbosity=2)
