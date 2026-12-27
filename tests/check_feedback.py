"""Exercise the ten-round feedback CLI with simulated CAN and time."""
import os
import subprocess
import sys
from itertools import zip_longest

if not __debug__:
    sys.exit("Run without -O so the regression checks are active.")


def expected_row(n):
    en, re, st, sp = ((n >> bit) & 1 for bit in range(4))
    return (f"round [{n:02d}]: En:{en}, Re:{re}, St:{st}, Sp:{sp}, "
            f"angle:{n}.0°, rpm:-{n * 2}.0;")


def check(binary, fault, at, rounds, sent, reads, elapsed, error=""):
    # Request numbers start at 1. Requests 13, 14 and 15 belong to round 5.
    env = dict(os.environ, QUERY_CASE="feedback", QUERY_FAULT=fault, QUERY_AT=str(at))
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
        assert (p.returncode == 0) == (rounds == 10), (fault, p)
        rows = zip_longest(expected, p.stdout.splitlines())
        for line_no, (want, got) in enumerate(rows, 1):
            assert got == want, (
                f"{fault}, debug={debug}, stdout line {line_no}\n"
                f"expected: {want!r}\n"
                f"actual:   {got!r}"
            )
        assert [s for s in lines if s.startswith("fixture:")] == trace, (fault, p)
        diagnostics = [s for s in lines if not s.startswith("fixture:")]
        errors = [error, f"round {rounds + 1} motor query error!"] if error else []
        if not debug:
            assert diagnostics == errors, (fault, p)
        else:
            # The fixture counts read attempts. A failed read delivers no frame.
            frames = reads - int(fault == "read_error")
            assert sum(s.startswith(("00000100  ", "00000101  ")) for s in diagnostics) == frames, (fault, p)
            if error:
                assert diagnostics[-2:] == errors, (fault, p)
            if fault == "other_id":
                assert "rx frame id:" in p.stderr and "ret   = -1" not in diagnostics, p
            if fault == "wrong_command":
                assert "function(0x36)" in p.stderr and diagnostics.count("ret   = -1") == 1, p
            if fault == "over_limit":
                assert "0x1389" in p.stderr and diagnostics.count("ret   = -1") == 1, p
    label = f"{fault} at request {at}" if at else "normal"
    print(f"{label}: {rounds} rounds, sent={sent}, reads={reads} OK")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: check_feedback.py FEEDBACK_BINARY")
    binary = sys.argv[1]
    check(binary, "normal", 0, 10, 30, 30, 3000)
    check(binary, "silent", 1, 0, 1, 0, 500, "Timeout!")
    check(binary, "silent", 14, 4, 14, 13, 1800, "Timeout!")
    check(binary, "noise", 14, 4, 14, 18, 1800, "Timeout!")
    check(binary, "other_id", 14, 10, 30, 31, 3100)
    check(binary, "wrong_command", 15, 10, 30, 31, 3100)
    check(binary, "over_limit", 15, 10, 30, 31, 3100)
    check(binary, "send_error", 13, 4, 13, 12, 1200, "can write error")
    check(binary, "read_error", 15, 4, 15, 15, 1500, "can read error")
    print(f"{binary}: OK (default + --debug)")
