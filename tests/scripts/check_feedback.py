"""Exercise the ten-round feedback CLI with simulated CAN and time."""
import os
import re
import subprocess
import sys
from itertools import zip_longest

if not __debug__:
    sys.exit("Run without -O so the regression checks are active.")

COMMANDS = ("3a", "36", "35")
NAMES = ("status", "position", "speed")


def expected_row(n, times, rtts):
    en, re, st, sp = ((n >> bit) & 1 for bit in range(4))
    status, position, speed = times
    status_rtt, position_rtt, speed_rtt = rtts
    return (f"round [{n:02d}]: En:{en}, Re:{re}, St:{st}, Sp:{sp}, "
            f"angle:{n}.0°, rpm:-{n * 2}.0, t_status_ms:{status:.3f}, "
            f"t_position_ms:{position:.3f}, t_speed_ms:{speed:.3f}, "
            f"status_rtt_ms:{status_rtt:.3f}, position_rtt_ms:{position_rtt:.3f}, "
            f"speed_rtt_ms:{speed_rtt:.3f};")


def expected_stats(name, values):
    count = len(values)
    return (f"{name:<8} count={count:02d} min={min(values):.3f} "
            f"avg={sum(values) / count:.3f} max={max(values):.3f} ms")


def expected_queries(sent, fault, at):
    # Count the scheduled send attempts in the scenario, including a failed
    # write. A start_error targets the next command, which was never sent.
    for cmd, name in zip(COMMANDS, NAMES):
        attempts = sent.count(cmd)
        affected = at > 0 and COMMANDS[(at - 1) % len(COMMANDS)] == cmd
        timeouts = int(affected and fault in ("silent", "noise"))
        errors = int(affected and fault in ("send_error", "read_error", "poll_error",
                                           "poll_failure", "internal_clock", "wait_clock"))
        time_errors = int(affected and fault in ("start_error", "timestamp_error", "negative_rtt"))
        # A valid reply still counts if the completion timestamp or RTT is bad.
        success = attempts - timeouts - errors
        rate = f"{100 * success / attempts:.2f}%" if attempts else "N/A"
        yield (f"{name:<8} attempts={attempts:02d} success={success:02d} "
               f"timeout={timeouts:02d} error={errors} time_error={time_errors} rate={rate}")


def check(binary, fault, at, rounds, sent, reads, elapsed, error="", *,
          timer="", starts=None, waits=None, samples=None, rtts=None):
    # Request numbers start at 1. Requests 13, 14 and 15 belong to round 5.
    env = dict(os.environ, QUERY_CASE="feedback", QUERY_FAULT=fault,
               QUERY_AT=str(at), QUERY_TIMER=timer, LC_ALL="C")
    label = timer or (f"{fault} at request {at}" if at else "normal")
    # A failed status request still counts as the start of a round.
    if starts is None:
        starts = list(range(0, ((sent + 2) // 3) * 1000, 1000))
    if waits is None:
        waits = starts[1:]
    # Completion times include gaps between queries. Check RTTs independently.
    samples = samples or {}
    rtts = rtts or {}
    expected = []
    # Compute summaries from the scenario inputs, before formatting any RTT.
    measurements = [rtts.get(n, (100, 100, 100)) for n in range(1, rounds + 1)]
    for n, values in enumerate(measurements, 1):
        start = starts[n - 1]
        times = samples.get(n, (start + 100, start + 200, start + 300))
        expected.append(expected_row(n, times, values))
    if rounds == 10:
        for name, values in zip(NAMES, zip(*measurements)):
            expected.append(expected_stats(name, values))
    commands = COMMANDS * 10
    expected.extend(expected_queries(commands[:sent], fault, at))
    trace = (["fixture: open"] +
             [f"fixture: tx=80000100/2/{cmd}6b" for cmd in commands[:sent]] +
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
        errors = []
        if error:
            errors = [error, f"round {rounds + 1} motor query error(0x{commands[at - 1]})!"]
        elif fault in ("internal_clock", "wait_clock", "poll_failure"):
            prefix = "poll" if fault == "poll_failure" else "clock_gettime"
            assert len(diagnostics) >= 2 and diagnostics[-2].startswith(prefix + ":"), (label, p)
            errors = [diagnostics[-2], f"round {rounds + 1} motor query error(0x{commands[at - 1]})!"]
        elif fault == "negative_rtt":
            errors = ["round 5 invalid timestamp after 0x36: elapsed = 4099.000 ms, rtt = -1.000 ms"]
        # Line numbers and strerror() text vary by build and platform.
        pattern = {
            "init_error": r"clock get time error!in line\(\d+\)",
            "round_error": r"clock_gettime during scheduling: .+",
            "sleep_error": r"clock sleep error: .+ in round \[2\]!",
        }.get(timer)
        if fault in ("start_error", "timestamp_error"):
            phase = "before" if fault == "start_error" else "after"
            cmd = commands[at - 1].upper()
            pattern = rf"round {rounds + 1} clock_gettime failed {phase} 0x{cmd}: .+"
        if pattern:
            assert diagnostics and re.fullmatch(pattern, diagnostics[-1]), (label, p)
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
    check(binary, "other_id", 14, 10, 30, 31, 9300,
          samples={5: (4100, 4300, 4400)}, rtts={5: (100, 200, 100)})
    for fault in ("wrong_command", "over_limit"):
        check(binary, fault, 15, 10, 30, 31, 9300,
              samples={5: (4100, 4200, 4400)}, rtts={5: (100, 100, 200)})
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

    check(binary, "normal", 0, 10, 30, 30, 9300, timer="fractional",
          samples={1: (100.125, 200.250, 300.375)}, rtts={1: (100.125,) * 3})
    # A failed completion timestamp must stop round 5 at the exact request.
    for request, elapsed in ((13, 4100), (14, 4200), (15, 4300)):
        check(binary, "timestamp_error", request, 4, request, request, elapsed)

    # The 7 ms gap is outside the call, the 5 ms send delay is inside it.
    check(binary, "normal", 0, 10, 30, 30, 9300, timer="query_gap",
          samples={1: (100, 207, 307)})
    check(binary, "send_delay", 13, 10, 30, 30, 9300,
          samples={5: (4105, 4205, 4305)}, rtts={5: (105, 100, 100)})
    check(binary, "start_error", 1, 0, 0, 0, 0)
    # Round 5 wakes up even if the status request never reaches the bus.
    for request, elapsed in ((13, 4000), (14, 4100), (15, 4200)):
        check(binary, "start_error", request, 4, request - 1, request - 1, elapsed,
              waits=deadlines[:4])
    check(binary, "negative_rtt", 14, 4, 14, 14, 4200)

    # Check both ends of the sample window and failure on the last request.
    check(binary, "send_delay", 1, 10, 30, 30, 9300,
          samples={1: (105, 205, 305)}, rtts={1: (105, 100, 100)})
    check(binary, "over_limit", 30, 10, 30, 31, 9400,
          samples={10: (9100, 9200, 9400)}, rtts={10: (100, 100, 200)})
    check(binary, "silent", 30, 9, 30, 29, 9700, "Timeout!")
    # Four extra 1.4 us delays give 100.001 ms on average at display precision.
    # Averaging already printed rows would incorrectly yield 100.000 ms.
    check(binary, "normal", 0, 10, 30, 30, 9300, timer="stats_precision",
          samples={n: tuple((n - 1) * 1000 + t for t in (100.0014, 200.0014, 300.0014))
                   for n in range(1, 5)},
          rtts={n: (100.0014, 100, 100) for n in range(1, 5)})

    # Failure in round 3 exercises 2/3 = 66.67%. Both poll failure paths
    # and both internal deadline clocks must count as query errors.
    check(binary, "silent", 8, 2, 8, 7, 2600, "Timeout!")
    check(binary, "poll_error", 14, 4, 14, 13, 4200, "CAN poll error: 0x8")
    check(binary, "poll_failure", 14, 4, 14, 13, 4200)
    for fault in ("internal_clock", "wait_clock"):
        check(binary, fault, 14, 4, 14, 13, 4100)
    print(f"{binary}: OK (default + --debug)")
