"""Run the query CLIs linked with query_fixture.c. No CAN device required."""
import os
import subprocess
import sys

if not __debug__:
    sys.exit("Run without -O so the regression checks are active.")


def run(binary, case, *args):
    return subprocess.run(
        [binary, *args], env=dict(os.environ, QUERY_CASE=case),
        capture_output=True, text=True, encoding="utf-8", timeout=3
    )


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
        assert p.stdout.count(expected) == 1, (case, p)
        if function in ("35", "36"):
            rejected = case in ("short", "long", "checksum", "sign", "over_limit", "wrong_command")
            prefix = "ret   = -1\n" if rejected else ""
            assert p.stdout == f"{prefix}ret   = 0\n{expected}\n", (case, p)

    if function == "36":
        for case, value in (("zero", "0.0"), ("positive", "29.1"), ("high", "214748364.9")):
            p = run(binary, case, "100", "1")
            assert p.returncode == 0 and p.stdout == f"ret   = 0\nangle = {value}°\n", p
    elif function == "35":
        for case, value in (("zero", "0.0"), ("positive", "29.1"),
                            ("max_positive", "500.0"), ("max_negative", "-500.0")):
            p = run(binary, case, "100", "1")
            assert p.returncode == 0 and p.stdout == f"ret   = 0\nrpm = {value} rpm\n", p
    else:
        p = run(binary, "stalled", "100", "1")
        assert p.returncode == 0 and p.stdout == (
            "Enabled         : 0\nReached         : 0\n"
            "Stalled         : 1\nStall protected : 1\n"
        ), p

    for case in ("silent", "noise", "send_error", "read_error", "poll_error"):
        p = run(binary, case, "200", "1")
        assert p.returncode != 0 and "sent=1 " in p.stderr, (case, p)
        assert not any(s in p.stdout for s in ("angle =", "rpm =", "Enabled")), (case, p)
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
    print(f"{binary}: OK")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("Usage: check_queries.py STATUS_BINARY POSITION_BINARY SPEED_BINARY")
    check(sys.argv[1], "3a", "Enabled         : 1\nReached         : 1\n"
          "Stalled         : 0\nStall protected : 0")
    check(sys.argv[2], "36", "angle = -29.1°")
    check(sys.argv[3], "35", "rpm = -29.1 rpm")
