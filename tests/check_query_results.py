"""Check signed function results independently of CLI diagnostics and exit codes."""
import os
import subprocess
import sys


def check(binary, layer, fault, result, sends, reads, elapsed):
    env = dict(os.environ, QUERY_CASE="feedback", QUERY_AT="1",
               QUERY_FAULT=fault, QUERY_TIMER="", LC_ALL="C")
    p = subprocess.run([binary, layer], env=env, capture_output=True,
                       text=True, encoding="utf-8", timeout=3)
    # The simulated first round replies with -2 rpm. A post-query clock
    # failure leaves that reply intact. All other failures keep the sentinel.
    rpm = -2.0 if result in (0, -4, -5) else 999.0
    trace = [line for line in p.stderr.splitlines() if line.startswith("fixture:")]
    expected = (["fixture: open"] + ["fixture: tx=80000100/2/356b"] * sends +
                [f"fixture: sent={sends} reads={reads} elapsed={elapsed}"])
    if p.returncode != 0 or p.stdout != f"{result} {rpm:.1f}\n" or trace != expected:
        sys.exit(f"{layer}/{fault}: expected rc={result}, rpm={rpm}, {expected!r}, got {p!r}")
    print(f"{layer}/{fault}: rc={result} OK")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: check_query_results.py QUERY_RESULTS_BINARY")
    binary = sys.argv[1]
    # One process per case gives every call a fresh fixture and monotonic clock.
    for layer in ("query", "cli", "timed"):
        for fault, result, reads, elapsed in (
            ("normal", 0, 1, 100),
            ("other_id", 0, 2, 200),
            ("over_limit", 0, 2, 200),
            ("interrupt", 0, 1, 200),
            ("early_zero", 0, 1, 200),
            ("silent", -2, 0, 500),
            ("noise", -2, 5, 500),
            ("send_error", -1, 0, 0),
            ("read_error", -1, 1, 100),
            ("poll_error", -1, 0, 100),
            ("poll_failure", -1, 0, 100),
            ("internal_clock", -1, 0, 0),
            ("wait_clock", -1, 0, 0),
        ):
            check(binary, layer, fault, result, 1, reads, elapsed)
    check(binary, "invalid", "normal", -1, 0, 0, 0)
    check(binary, "timed", "start_error", -3, 0, 0, 0)
    check(binary, "timed", "timestamp_error", -4, 1, 1, 100)
    check(binary, "timed", "negative_rtt", -5, 1, 1, 100)
