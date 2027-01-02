"""Check full control frames and signed results against the offline CAN fixture."""
import os
import subprocess
import sys

TX = {
    "enable": ["80000100/5/f3ab01006b"],
    "disable": ["80000100/5/f3ab00006b"],
    "stop": ["80000100/4/fe98006b"],
    "move": ["80000100/8/fd00012c01f40078", "80000101/8/fd0000038402006b"],
    "move_bytes": ["80000200/8/fd01ffff12347530", "80000201/8/fd89abcdef02006b"],
}


def check(action, case, result, reads, elapsed):
    p = subprocess.run([sys.argv[1], action], env=dict(os.environ, QUERY_CASE=case),
                       capture_output=True, text=True, encoding="utf-8", timeout=3)
    frames = TX.get(action, [])
    if case == "send_error":
        frames = frames[:1]  # The fixture logs each attempted write, including failures.
    expected = ["fixture: open"]
    expected.extend(f"fixture: tx={frame}" for frame in frames)
    expected.append(f"fixture: sent={len(frames)} reads={reads} elapsed={elapsed}")
    trace = [s for s in p.stderr.splitlines() if s.startswith("fixture:")]
    if p.returncode or p.stdout != f"{result}\n" or trace != expected:
        sys.exit(f"{action}/{case}: expected {result}, {expected!r}, got {p!r}")


if __name__ == "__main__":
    for command in TX:
        check(command, "normal", 0, 1, 100)
    check("enable", "reject_e2", -3, 1, 100)
    check("stop", "reject_ee", -3, 1, 100)
    for fault in ("standard", "other_id", "remote", "short", "long", "checksum", "wrong_command"):
        check("disable", fault, 0, 2, 200)
    check("stop", "unexpected_code", -2, 5, 500)
    check("enable", "silent", -2, 0, 500)
    check("stop", "send_error", -4, 0, 0)
    check("enable", "internal_clock", -5, 0, 0)
    check("stop", "poll_error", -5, 0, 100)
    check("disable", "read_error", -5, 1, 100)
    check("invalid", "normal", -1, 0, 0)
    check("invalid_move", "normal", -1, 0, 0)
    check("move", "send_error", -4, 0, 0)
    check("move", "second_send_error", -6, 0, 0)
    check("move", "delayed_silent", -2, 0, 505)
    check("move", "read_error", -5, 1, 100)
    for fault in ("reject_e2", "reject_ee"):
        check("move", fault, -3, 1, 100)
    for fault in ("other_id", "wrong_command", "checksum"):
        check("move", fault, 0, 2, 200)
    check("move", "unexpected_code", -2, 5, 500)
    print("F3 enable/disable, FE stop and FD relative move: OK")
