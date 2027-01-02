"""Run the query CLIs linked with query_fixture.c. No CAN device required."""
import os
import re
import subprocess
import sys

if not __debug__:
    sys.exit("Run without -O so the regression checks are active.")


def invoke(binary, case, *args):
    return subprocess.run(
        [binary, *args], env=dict(os.environ, QUERY_CASE=case),
        capture_output=True, text=True, encoding="utf-8", timeout=3
    )


def run(binary, case, *args):
    quiet = invoke(binary, case, *args)
    debug = invoke(binary, case, *args, "--debug")
    assert (quiet.returncode, quiet.stdout) == (debug.returncode, debug.stdout), (quiet, debug)
    if "fixture: open" not in quiet.stderr:
        assert "fixture: open" not in debug.stderr and not quiet.stdout, (quiet, debug)
        return quiet

    def diagnostics(proc):
        return [line for line in proc.stderr.splitlines() if not line.startswith("fixture:")]

    def counters(proc):
        return [line for line in proc.stderr.splitlines() if line.startswith("fixture:")]

    assert counters(quiet) == counters(debug), (quiet, debug)
    errors = {"noise": ["Timeout!"], "silent": ["Timeout!"],
              "send_error": ["can write error"], "read_error": ["can read error"],
              "poll_error": ["CAN poll error: 0x8"]}
    assert diagnostics(quiet) == errors.get(case, []), (case, quiet)
    if case in ("silent", "send_error", "read_error", "poll_error"):
        assert debug.stderr == quiet.stderr, debug
        return quiet

    lines = diagnostics(debug)
    filtered = case in ("standard", "other_id", "remote")
    rejected = case in ("short", "long", "checksum", "sign", "over_limit", "wrong_command")
    reads = 5 if case == "noise" else 2 if filtered or rejected else 1
    frames = [line for line in lines if re.match(r"^[0-9a-f]{8}  ", line)]
    assert len(frames) == reads and lines[0] == frames[0], (case, debug)
    returns = [line for line in lines if line.startswith("ret   = ")]
    expected = ["ret   = -1"] * 5 if case == "noise" else (
        ["ret   = -1"] * int(rejected) + ["ret   = 0"])
    assert returns == expected, (case, debug)
    if case == "remote":
        assert frames[0] == "00000100  remote frame", debug
    if filtered:
        assert "rx frame id:" in lines[1], debug
    if rejected or case == "noise":
        assert "error" in lines[1], debug
    if case == "over_limit":
        assert "35 01 13 89 6b" in frames[0] and "0x1389" in lines[1], debug
    if case == "noise":
        assert lines[-1] == "Timeout!", debug
    else:
        elapsed = 200 if case == "interrupt" else reads * 100
        assert f"sent=1 reads={reads} elapsed={elapsed}" in quiet.stderr, quiet
    return quiet


def check(binary, function, expected):
    cases = {"normal": 1, "interrupt": 1, "short": 2, "checksum": 2,
             "other_id": 2, "standard": 2, "remote": 2}
    if function in ("35", "36"):
        cases["sign"] = 2
    if function == "35":
        cases.update(over_limit=2, wrong_command=2, long=2)
    for case, reads in cases.items():
        p = run(binary, case, "100", "1")
        assert p.returncode == 0, (case, p)
        assert f"tx=80000100/2/{function}6b" in p.stderr, (case, p)
        assert f"sent=1 reads={reads} " in p.stderr, (case, p)
        assert p.stdout == expected + "\n", (case, p)

    if function == "36":
        for case, value in (("zero", "0.0"), ("positive", "29.1"), ("high", "214748364.9")):
            p = run(binary, case, "100", "1")
            assert p.returncode == 0 and p.stdout == f"angle = {value}°\n", p
    elif function == "35":
        for case, value in (("zero", "0.0"), ("positive", "29.1"),
                            ("max_positive", "500.0"), ("max_negative", "-500.0")):
            p = run(binary, case, "100", "1")
            assert p.returncode == 0 and p.stdout == f"rpm = {value} rpm\n", p
    else:
        p = run(binary, "stalled", "100", "1")
        assert p.returncode == 0 and p.stdout == (
            "Enabled         : 0\nReached         : 0\n"
            "Stalled         : 1\nStall protected : 1\n"
        ), p

    for case in ("silent", "noise", "send_error", "read_error", "poll_error"):
        p = run(binary, case, "200", "1")
        assert p.returncode != 0 and "sent=1 " in p.stderr, (case, p)
        assert not p.stdout, (case, p)
        if case in ("silent", "noise"):
            assert "Timeout!" in p.stderr and "elapsed=500" in p.stderr, (case, p)
            if case == "noise":
                assert "reads=5 " in p.stderr, p

    p = run(binary, "normal", "7FF", "0")
    assert p.returncode == 0 and "tx=000007ff/" in p.stderr, p
    for args in [("800", "0"), ("20000000", "1"), ("100", "2"), ("-1", "1"),
                 (" 1", "1"), ("10Z", "1"), ("", "1"), ("100",)]:
        p = run(binary, "normal", *args)
        assert p.returncode != 0 and "fixture: open" not in p.stderr, (args, p)
    p = invoke(binary, "normal", "100", "1", "--unknown")
    assert p.returncode != 0 and "fixture: open" not in p.stderr and not p.stdout, p
    print(f"{binary}: OK (default + --debug)")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("Usage: check_queries.py STATUS_BINARY POSITION_BINARY SPEED_BINARY")
    check(sys.argv[1], "3a", "Enabled         : 1\nReached         : 1\n"
          "Stalled         : 0\nStall protected : 0")
    check(sys.argv[2], "36", "angle = -29.1°")
    check(sys.argv[3], "35", "rpm = -29.1 rpm")
