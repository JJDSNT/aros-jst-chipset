#!/usr/bin/env python3
"""Tell whether this Linux machine's clock can be used to measure time.

Only reads; needs no privileges. Compares the clock that programs use for time
(CLOCK_MONOTONIC) with the hardware's own (CLOCK_MONOTONIC_RAW), and looks for
jumps of the time of day and for programs that change the clock's speed meanwhile. Ends with status 0 when the clock is reliable and 1
when it is not.
"""
import argparse
import ctypes
import os
from pathlib import Path
import shutil
import subprocess
import time

RATE_LIMIT = 0.0006     # what a time service may correct (500 ppm), and a little more
JUMP_LIMIT = 0.005      # seconds between two readings 20 ms apart


class Timex(ctypes.Structure):
    _fields_ = [("modes", ctypes.c_uint), ("offset", ctypes.c_long), ("freq", ctypes.c_long),
                ("maxerror", ctypes.c_long), ("esterror", ctypes.c_long), ("status", ctypes.c_int),
                ("constant", ctypes.c_long), ("precision", ctypes.c_long), ("tolerance", ctypes.c_long),
                ("time", ctypes.c_long * 2), ("tick", ctypes.c_long), ("rest", ctypes.c_byte * 256)]


def read(path):
    try:
        return Path(path).read_text().strip()
    except OSError:
        return "unknown"


def services():
    """Programs that may be setting the clock."""
    names = ("systemd-timesyncd", "chronyd", "chrony", "ntpd", "ntp", "openntpd", "ptp4l", "phc2sys")
    found = []
    if shutil.which("systemctl"):
        for name in names:
            state = subprocess.run(["systemctl", "is-active", name], capture_output=True, text=True).stdout.strip()
            if state == "active":
                found.append(f"{name} (service)")
    running = {read(path / "comm") for path in Path("/proc").iterdir() if path.name.isdigit()}
    return found + sorted(name for name in running if name in names)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--seconds", type=int, default=60)
    args = parser.parse_args()

    libc = ctypes.CDLL(None, use_errno=True)

    def kernel():
        timex = Timex()     # modes = 0: read only
        libc.adjtimex(ctypes.byref(timex))
        return timex

    timex = kernel()
    usual = 1000000 // os.sysconf("SC_CLK_TCK")
    print(f"date              {time.strftime('%Y-%m-%d %H:%M:%S %z')}")
    print(f"kernel            {os.uname().release}")
    print(f"started           {float(read('/proc/uptime').split()[0]) / 3600:.1f} hours ago, boot {read('/proc/sys/kernel/random/boot_id')[:8]}")
    print(f"clock source      {read('/sys/devices/system/clocksource/clocksource0/current_clocksource')}"
          f" (of {read('/sys/devices/system/clocksource/clocksource0/available_clocksource')})")
    print(f"kernel's tick     {timex.tick} microseconds, usually {usual}; fine correction {timex.freq / 65536:+.1f} ppm")
    print(f"time services     {', '.join(services()) or 'none seen'}")
    print(f"measuring for {args.seconds} seconds", flush=True)

    def clocks():
        return [time.clock_gettime(clock) for clock in (time.CLOCK_MONOTONIC, time.CLOCK_MONOTONIC_RAW, time.CLOCK_REALTIME)]

    first = last = clocks()
    jumps, ticks = [], [(0, timex.tick)]
    while last[1] - first[1] < args.seconds:
        time.sleep(0.02)
        now = clocks()
        jump = (now[2] - last[2]) - (now[0] - last[0])
        if abs(jump) > JUMP_LIMIT:
            jumps.append((now[1] - first[1], jump))
        last = now
        tick = kernel().tick
        if tick != ticks[-1][1]:
            ticks.append((now[1] - first[1], tick))
    speed = (last[0] - first[0]) / (last[1] - first[1])
    print(f"clock's speed     {speed:.5f} of the hardware's")
    for when, jump in jumps:
        print(f"time of day       jumped by {jump:+.3f} s after {when:.0f} s")
    for when, tick in ticks[1:]:
        print(f"kernel's tick     changed to {tick} after {when:.0f} s")
    if not jumps:
        print("time of day       no jumps")

    problems = []
    if abs(speed - 1) > RATE_LIMIT:
        problems.append(f"the clock runs {abs(speed - 1) * 100:.1f}% {'slow' if speed < 1 else 'fast'}")
    if any(tick != usual for _, tick in ticks):
        problems.append("the kernel's tick is not the usual one")
    if jumps:
        problems.append("the time of day jumps")
    print("NOT RELIABLE: " + "; ".join(problems) if problems else "RELIABLE for measuring time")
    raise SystemExit(bool(problems))


if __name__ == "__main__":
    main()
