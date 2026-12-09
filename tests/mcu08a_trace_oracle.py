"""Independent, fail-closed host trace oracle (MCU-08A-L3C-0).

Structural/observation failures are never accepted as reproduced safety faults.
This is a source-order model; it cannot certify target timing or hardware.
"""
from dataclasses import dataclass
import subprocess
import sys


class TraceError(ValueError):
    """Invalid, incomplete, or inconsistent observation."""


def require(condition, message):
    if not condition:
        raise TraceError(message)


@dataclass(frozen=True)
class Result:
    violations: tuple
    terminal: bool
    commits: tuple  # (value, latched) at actual SBUF stores
    events: tuple


def judge(trace, returncode):
    lines = trace.splitlines()
    require(1 < len(lines) <= 129, "empty/oversize trace")
    require(lines[-1] in ("END terminal", "END watchdog"), "missing end marker")
    terminal = lines[-1] == "END terminal"
    require(returncode == (0 if terminal else 42), "invalid process outcome")
    running = 1
    requested = isr = scan = False
    tx = None
    tx_committed = False
    row = run = err = None
    finished = False
    violations, commits, events = [], [], []
    for i, line in enumerate(lines[:-1]):
        parts = line.split()
        require(len(parts) == 4 and parts[0] == "EV", "malformed event")
        kind = parts[1]
        require(all(p.isascii() and p.isdecimal() for p in parts[2:]), "invalid event value")
        v, observed = map(int, parts[2:])
        require(0 <= v <= 255 and observed in (0, 1), "event value out of range")
        require(not finished, "event after exit boundary")
        if kind == "LATCH":
            require(requested and v == 0 and observed == 0, "invalid latch")
            require(not running or isr, "first latch not observed inside INT0")
            running = 0
        require(observed == running, "actual running state disagrees with latch events")
        if kind == "REQUEST":
            require(not requested and running == 1 and v == 1, "invalid physical request")
            requested = True
        elif kind == "ISR_ENTER":
            require(requested and not isr and v == 0, "invalid ISR enter")
            isr = True
        elif kind == "ISR_EXIT":
            require(isr and not running and v == 0, "ISR exit without recorded latch")
            isr = False
        elif kind == "SCAN_ENTER":
            require(not scan and v == 0, "invalid scan enter")
            scan = True
        elif kind == "SCAN_EXIT":
            require(scan and not isr and v == 0, "invalid scan exit")
            scan = False
        elif kind == "TX_BEGIN":
            require(tx is None and not isr, "invalid TX entry")
            tx, tx_committed = v, False
        elif kind == "TX_COMMIT":
            require(tx == v and not tx_committed, "unmatched/duplicate TX store")
            tx_committed = True
            commits.append((v, not running))
            if not running:
                violations.append("POST_LATCH_TX")
        elif kind == "TX_END":
            require(tx == v and tx_committed and not isr, "TX return without matching store or ISR exit")
            tx = None
        elif kind == "ROW":
            row = v
            if not running and v:
                violations.append("POST_LATCH_ROW")
        elif kind == "COL":
            pass
        elif kind == "RUN":
            require(v in (0, 1), "invalid RUN state")
            run = v
            if not running and v:
                violations.append("POST_LATCH_RUN")
        elif kind == "ERR":
            require(v in (0, 1), "invalid ERR state")
            err = v
        elif kind == "TERMINAL":
            require(terminal and requested and not running, "terminal before latch or bad outcome")
            require(not isr and not scan and tx is None, "premature terminal in active ISR/scan/TX")
            require(v == 0 and row == 0 and run == 0 and err == 1, "terminal outputs/timer not safe")
            finished = True
        elif kind == "WATCHDOG":
            require(not terminal and requested and not running and not isr and not scan,
                    "invalid watchdog boundary")
            require(tx is not None and not tx_committed and v == 4, "watchdog not in blocked TX")
            violations.append("STOP_NOT_REACHED")
            finished = True
        elif kind != "LATCH":
            raise TraceError(f"unknown event {kind}")
        events.append((kind, v, observed))

    require(requested and not running and not isr and not scan and finished, "incomplete trace")
    require(sum(k == "ISR_ENTER" for k, _, _ in events) == 1 and
            sum(k == "ISR_EXIT" for k, _, _ in events) == 1, "missing INT0 observation")
    return Result(tuple(violations), terminal, tuple(commits), tuple(events))


# Exact expected BASELINE diagnostic outcomes, not post-repair acceptance tests.
# A changed result must be reviewed: neither a crash nor an unexpected improvement
# is counted as the expected replay.
CASES = {
    "tx_block_first": (("STOP_NOT_REACHED",), False, ()),
    "tx_block_second": (("STOP_NOT_REACHED",), False, ((204, False),)),
    "scan_before_stop": ((), True, ()),
    "scan_after_stop": (("POST_LATCH_ROW",), True, ()),
    "stop_after_blank": (("POST_LATCH_ROW",), True, ()),
    "stop_after_col": (("POST_LATCH_ROW",), True, ()),
    "normal_ack_then_stop": ((), True, ((204, False), (1, False))),
    "stop_at_tx_commit": (("POST_LATCH_TX", "POST_LATCH_RUN"), True, ((204, False), (1, True))),
}


def replay(executable, case):
    proc = subprocess.run([executable, case], capture_output=True, text=True,
                          timeout=10, check=False)
    require(not proc.stderr.strip(), f"harness stderr: {proc.stderr}")
    result = judge(proc.stdout, proc.returncode)
    expected = CASES[case]
    require((result.violations, result.terminal, result.commits) == expected,
            f"unexpected baseline {case}: {result}")
    # Also establish the requested injection location (not just final outputs).
    e = result.events
    kinds = [kind for kind, _, _ in e]
    req = kinds.index("REQUEST")
    if case.startswith("scan_") or case in ("stop_after_blank", "stop_after_col"):
        require(kinds.count("SCAN_ENTER") == kinds.count("SCAN_EXIT") == 1,
                "missing scan stimulus")
        start, end = kinds.index("SCAN_ENTER"), kinds.index("SCAN_EXIT")
        row_on = next((i for i, (k, v, _) in enumerate(e) if k == "ROW" and v), -1)
        require(row_on >= 0, "missing row-enable stimulus")
        if case == "scan_before_stop":
            require(start < row_on < end < req, "wrong scan-before-stop order")
        elif case == "scan_after_stop":
            require(req < start < row_on < end, "wrong scan-after-stop order")
        else:
            anchor = "ROW" if case == "stop_after_blank" else "COL"
            require(start < req < row_on < end and e[req - 1][0] == anchor and
                    (anchor != "ROW" or e[req - 1][1] == 0), "wrong nested stop position")
    else:
        require(kinds.count("TX_BEGIN") == (1 if case == "tx_block_first" else 2),
                "missing ACK stimulus")
        if case in ("tx_block_first", "tx_block_second"):
            require(kinds.index("TX_BEGIN") < req < kinds.index("WATCHDOG"),
                    "wrong blocked-TX stop order")
        elif case == "normal_ack_then_stop":
            require(max(i for i, k in enumerate(kinds) if k == "TX_END") < req,
                    "normal ACK did not finish before stop")
        else:
            require(kinds.index("TX_COMMIT") < req < kinds.index("TX_END"),
                    "stop not between actual TX store and macro return")
    return proc.stdout, proc.returncode, result


def main():
    if len(sys.argv) != 3 or sys.argv[2] not in CASES:
        raise SystemExit("usage: mcu08a_trace_oracle.py EXECUTABLE CASE")
    case = sys.argv[2]
    try:
        raw, _, result = replay(sys.argv[1], case)
    except (TraceError, subprocess.TimeoutExpired, OSError) as exc:
        print(f"HARNESS_ERROR: {exc}", file=sys.stderr)
        return 1
    print(raw, end="")
    if result.violations:
        print(f"BASELINE_XFAIL (NOT safety compliant): {', '.join(result.violations)}")
    else:
        print("BASELINE_POSITIVE: no observed post-latch forbidden commits; terminal reached")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
