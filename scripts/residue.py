#!/usr/bin/env python3
"""Find AROS guests, replays and virtual displays of this project that are running.

They would compete for the processor and make a measurement worthless. Without
arguments, lists them; the exit status is 1 when there are any.
"""
import subprocess
import sys
import time

PROGRAMS = ("AROSBootstrap", "AROSreplay", "record_harness", "rigel-harness")
# How every script here starts its guests. When the script ends, in whatever way, the
# kernel ends all that runs below it: --kill-child ends the first process of the new
# process namespace, and with that one the whole namespace.
CONTAINED = ("setpriv", "--pdeathsig", "KILL", "unshare", "-Urmpf", "--kill-child", "--mount-proc")


def running():
    """(pid, seconds it has existed, seconds of processor time, command) of each."""
    found = []
    table = subprocess.check_output(["ps", "-eo", "pid=,etimes=,cputimes=,comm=,args="], text=True)
    for line in table.splitlines():
        pid, age, used, name, command = line.split(None, 4)
        if any(name == program[:15] for program in PROGRAMS):
            found.append((int(pid), int(age), int(used), command))
    return found


def describe(found):
    return "; ".join(f"{command[:60]} (pid {pid}, {age} s old, {used} s of processor time)" for pid, age, used, command in found)


def require_none(when):
    found = running()
    if found:
        raise RuntimeError(f"{when}: other guests are running, which would spoil the result: {describe(found)}. "
                           "They are not ended for you: they may be somebody's work")


def settled(before, seconds=5):
    """After a run: whatever was not there before must be gone."""
    known = {entry[0] for entry in before}
    end = time.monotonic() + seconds
    while (left := [entry for entry in running() if entry[0] not in known]) and time.monotonic() < end:
        time.sleep(0.1)
    if left:
        raise RuntimeError(f"Still running after the test: {describe(left)}")


if __name__ == "__main__":
    entries = running()
    print(describe(entries) or "none")
    sys.exit(bool(entries))
