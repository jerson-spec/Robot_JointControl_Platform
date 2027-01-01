"""Characterize two position queries on one simulated socket after a timeout."""
import os
import subprocess
import sys

FRAMES = {
    "A": "00000100  [007]  36 00 00 00 00 0a 6b",
    "B": "00000100  [007]  36 00 00 00 00 14 6b",
    "status": "00000100  [003]  3a 03 6b",
}


def check(binary, case, arrivals, reads, end, angle, pending):
    env = dict(os.environ, QUERY_CASE="late_reply", QUERY_FAULT=case, LC_ALL="C")
    want = f"A rc=-2 end=500 angle=-999.0\nB rc=0 end={end} angle={angle:.1f}\n"
    # Check the independent wire trace as well as the values returned by C.
    tx = "fixture: tx=80000100/2/366b"
    expected = ["fixture: open", tx, "late: send=0", "timer: wait=1000"]
    for source, arrival in arrivals:
        if arrival < 1000:
            expected.append(f"late: queued={source} at={arrival}")
    expected.extend([tx, "late: send=1000"])
    for source, arrival in arrivals:
        if 1000 <= arrival <= end:
            expected.append(f"late: queued={source} at={arrival}")
        if source in reads:
            expected.append(f"late: read={source} at={reads[source]}")
    expected.append("timer: wait=1200")
    for source, arrival in arrivals:
        if arrival > end:
            expected.append(f"late: queued={source} at={arrival}")
    expected.extend([f"late: pending={pending}",
                     f"fixture: sent=2 reads={len(reads)} elapsed=1200"])
    for debug in (False, True):
        args = [binary] + (["--debug"] if debug else [])
        p = subprocess.run(args, env=env, capture_output=True, text=True,
                           encoding="utf-8", timeout=3)
        lines = p.stderr.splitlines()
        trace = [s for s in lines if s.startswith(("fixture:", "timer:", "late:"))]
        frames = [s.rstrip() for s in lines if s.startswith("00000100  ")]
        raw = [FRAMES[source] for source in reads] if debug else []
        if p.returncode or p.stdout != want or trace != expected or frames != raw:
            sys.exit(f"{case} debug={debug}: expected {want!r}, {expected!r}, {raw!r}, got {p!r}")
    source = list(reads)[-1]
    outcome = "STALE reply reproduced" if source == "A" else "control"
    print(f"{case} ({outcome}): A timeout at 500 ms, B rc=0 at {end} ms, angle={angle:.1f}, "
          f"source={source}, pending={pending} at 1200 ms (default + --debug) OK")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: check_late_reply.py LATE_REPLY_BINARY")
    binary = sys.argv[1]
    b = ("B", 1100)
    check(binary, "baseline", [b], {"B": 1100}, 1100, 2.0, "none")
    check(binary, "status", [("status", 700), b], {"status": 1000, "B": 1100}, 1100, 2.0, "none")
    # These two expectations document the hazard in the unmodified query loop.
    check(binary, "before_send", [("A", 700), b], {"A": 1000}, 1000, 1.0, "B")
    check(binary, "after_send", [("A", 1050), b], {"A": 1050}, 1050, 1.0, "B")
