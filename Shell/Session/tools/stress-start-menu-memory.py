#!/usr/bin/env python3
"""Exercise the live shell's Start menu and record PSS after each close."""
import argparse
import json
import os
import socket
import time
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--pid", required=True, type=int)
parser.add_argument("--cycles", type=int, default=30)
parser.add_argument("--socket", default="/tmp/astrea-shell-v1")
parser.add_argument("--settle", type=float, default=20)
args = parser.parse_args()
if args.cycles < 1 or args.settle < 17:
    parser.error("cycles must be positive; settle must allow retirement and heap trim")
proc = Path(f"/proc/{args.pid}")
if (proc / "comm").read_text().strip() != "astrea-shell":
    parser.error("PID does not belong to astrea-shell")

def request(command):
    with socket.socket(socket.AF_UNIX) as sock:
        sock.settimeout(5)
        sock.connect(args.socket)
        sock.sendall((command + "\n").encode())
        if command == "status":
            with sock.makefile("rb") as stream:
                return json.loads(stream.readline())

def residency():
    return request("status")["surfaceResidency"]["surfaces"]["startMenu"]

def wait_visible(wanted):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        if residency()["visible"] == wanted:
            return
        time.sleep(.05)
    raise RuntimeError(f"menu visibility did not become {wanted}")

def sample(label):
    slot = residency()
    memory = {}
    for line in (proc / "smaps_rollup").read_text().splitlines():
        fields = line.split()
        if len(fields) >= 3 and fields[2] == "kB":
            memory[fields[0].rstrip(":")] = int(fields[1])
    print(label, memory["Pss"], memory["Anonymous"], memory["AnonHugePages"],
          len(os.listdir(proc / "fd")), len(os.listdir(proc / "task")),
          slot["createCount"], slot["destroyCount"], int(slot["created"]), flush=True)

if residency()["visible"]:
    parser.error("close the Start menu before running the benchmark")
print("cycle pss_kib anonymous_kib thp_kib fds threads created destroyed resident", flush=True)
sample("baseline")
try:
    for cycle in range(1, args.cycles + 1):
        request("startmenu show")
        wait_visible(True)
        time.sleep(.3)
        request("startmenu hide")
        wait_visible(False)
        time.sleep(.15)
        sample(str(cycle))
finally:
    request("startmenu hide")
time.sleep(args.settle)
sample("settled")
if residency()["created"]:
    raise RuntimeError("Start menu did not retire after inactivity")
