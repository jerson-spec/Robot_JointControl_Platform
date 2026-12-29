"""Exercise the ten-round feedback CLI with simulated CAN and time."""
import os
import re
import subprocess
import sys
from itertools import zip_longest

if not __debug__:
    sys.exit("Run without -O so the regression checks are active.")


def expected_row(n):
    en, re, st, sp = ((n >> bit) & 1 for bit in range(4))
    return (f"round [{n:02d}]: En:{en}, Re:{re}, St:{st}, Sp:{sp}, "
            f"angle:{n}.0°, rpm:-{n * 2}.0;")


def check(binary, fault, at, rounds, sent, reads, elapsed, error="", *,
          timer="", starts=None, waits=None):
    # Request numbers start at 1. Requests 13, 14 and 15 belong to round 5.
    env = dict(os.environ, QUERY_CASE="feedback", QUERY_FAULT=fault,
               QUERY_AT=str(at), QUERY_TIMER=timer, LC_ALL="C")
    label = timer or (f"{fault} at request {at}" if at else "normal")
    # A failed status request still counts as the start of a round.
    if starts is None:
        starts = list(range(0, ((sent + 2) // 3) * 1000, 1000))
    if waits is None:
        waits = starts[1:]
    expected = [expected_row(n) for n in range(1, rounds + 1)]
    commands = (["3a", "36", "35"] * 10)[:sent]
    trace = (["fixture: open"] +
             [f"fixture: tx=80000100/2/{cmd}6b" for cmd in commands] +
             [f"fixture: sent={sent} reads={reads} elapsed={elapsed}"])
    for debug in (False, True):
        args = [binary, "100", "1"] + (["--debug"] if debug else [])
        p = subprocess.run(args, env=env, capture_output=True, text=True,
                           encoding="utf-8", timeout=3)
        lines = p.stderr.splitlines()
        assert (p.returncode == 0) == (rounds == 10), (label, p)
        rows = zip_longest(expected, p.stdout.splitlines())
        for line_no, (want, got) in enumerate(rows, 1):
            assert got == want, (
                f"{label}, debug={debug}, stdout line {line_no}\n"
                f"expected: {want!r}\n"
                f"actual:   {got!r}"
            )
        for event, expected_ms in (("start", starts), ("wait", waits)):
            actual_ms = [int(s.split("=")[1]) for s in lines if s.startswith(f"timer: {event}=")]
            assert actual_ms == expected_ms, (label, event, expected_ms, actual_ms)
        assert [s for s in lines if s.startswith("fixture:")] == trace, (label, p)
        diagnostics = [s for s in lines if not s.startswith(("fixture:", "timer:"))]
        errors = [error, f"round {rounds + 1} motor query error!"] if error else []
        if timer in ("init_error", "round_error"):
            errors = ["clock get time error!"]
        elif timer == "sleep_error":
            assert diagnostics and re.fullmatch(
                r"clock sleep error: .+ in round \[2\]!", diagnostics[-1]
            ), (label, p)
            errors = [diagnostics[-1]]
        if not debug:
            assert diagnostics == errors, (fault, p)
        else:
            # The fixture counts read attempts. A failed read delivers no frame.
            frames = reads - int(fault == "read_error")
            assert sum(s.startswith(("00000100  ", "00000101  ")) for s in diagnostics) == frames, (fault, p)
            if errors:
                assert diagnostics[-len(errors):] == errors, (label, p)
            if fault == "other_id":
                assert "rx frame id:" in p.stderr and "ret   = -1" not in diagnostics, p
            if fault == "wrong_command":
                assert "function(0x36)" in p.stderr and diagnostics.count("ret   = -1") == 1, p
            if fault == "over_limit":
                assert "0x1389" in p.stderr and diagnostics.count("ret   = -1") == 1, p
    unit = "round" if rounds == 1 else "rounds"
    print(f"{label}: {rounds} {unit}, sent={sent}, reads={reads}, elapsed={elapsed} ms OK")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: check_feedback.py FEEDBACK_BINARY")
    binary = sys.argv[1]
    check(binary, "normal", 0, 10, 30, 30, 9300)
    check(binary, "silent", 1, 0, 1, 0, 500, "Timeout!")
    check(binary, "silent", 14, 4, 14, 13, 4600, "Timeout!")
    check(binary, "noise", 14, 4, 14, 18, 4600, "Timeout!")
    check(binary, "other_id", 14, 10, 30, 31, 9300)
    check(binary, "wrong_command", 15, 10, 30, 31, 9300)
    check(binary, "over_limit", 15, 10, 30, 31, 9300)
    check(binary, "send_error", 13, 4, 13, 12, 4000, "can write error")
    check(binary, "read_error", 15, 4, 15, 15, 4300, "can read error")

    deadlines = list(range(1000, 10000, 1000))
    check(binary, "normal", 0, 10, 30, 30, 9300, timer="startup_gap",
          starts=[1] + deadlines)
    check(binary, "normal", 0, 10, 30, 30, 9300, timer="exact")
    check(binary, "normal", 0, 10, 30, 30, 9300, timer="interrupt",
          waits=[1000, 1000] + deadlines)
    check(binary, "normal", 0, 10, 30, 30, 9300, timer="late_wakeup",
          starts=[0, 1017] + deadlines[1:], waits=deadlines)
    check(binary, "normal", 0, 10, 30, 30, 10300, timer="overrun",
          starts=[0] + list(range(2000, 11000, 1000)))
    check(binary, "normal", 0, 10, 30, 30, 11300, timer="multi_overrun",
          starts=[0] + list(range(3000, 12000, 1000)))
    check(binary, "normal", 0, 0, 0, 0, 0, timer="init_error")
    check(binary, "normal", 0, 1, 3, 3, 300, timer="round_error")
    check(binary, "normal", 0, 1, 3, 3, 300, timer="sleep_error", waits=[1000])
    print(f"{binary}: OK (default + --debug)")
