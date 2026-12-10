#!/usr/bin/env python3
"""Switch-cycle stress test (>=1000 cycles) with data-integrity verification.

    TAG=bb-rp2040-25mhz I_KNOW_THIS_ERASES=yes \
      python3 tests/30_switch_stress.py --dev /dev/rdisk4 --cycles 1000

Per cycle: mux dut -> [optional --dut-cmd] -> mux host -> wait for the block
device to answer again. Every --verify-every cycles (and at the end) the test
region is re-read and its sha256 compared to what was written at the start.
Firmware error counters (CRC/retry/timeout) are read before and after.
Writes a JSON summary to results/.
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from sdmux import SdMux  # noqa: E402

MiB = 1024 * 1024


def wait_readable(dev, timeout):
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout:
        try:
            fd = os.open(dev, os.O_RDONLY)
            try:
                if len(os.pread(fd, 512, 0)) == 512:
                    return time.monotonic() - t0
            finally:
                os.close(fd)
        except OSError:
            pass
        time.sleep(0.05)
    raise TimeoutError(f"{dev} did not come back within {timeout}s")


def region_sha(dev, offset, size):
    h = hashlib.sha256()
    fd = os.open(dev, os.O_RDONLY)
    try:
        pos = offset
        while pos < offset + size:
            chunk = os.pread(fd, min(MiB, offset + size - pos), pos)
            if not chunk:
                raise IOError("short read")
            h.update(chunk)
            pos += len(chunk)
    finally:
        os.close(fd)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dev", required=True, help="raw block device of the mux (e.g. /dev/rdisk4, /dev/sdb)")
    ap.add_argument("--port")
    ap.add_argument("--cycles", type=int, default=1000)
    ap.add_argument("--verify-every", type=int, default=50)
    ap.add_argument("--size-mib", type=int, default=8)
    ap.add_argument("--offset-mib", type=int, default=64)
    ap.add_argument("--dut-cmd", help="shell command run while the DUT owns the card; must exit 0")
    ap.add_argument("--dut-dwell", type=float, default=0.0, help="seconds to stay on the DUT side")
    a = ap.parse_args()
    tag = os.environ.get("TAG") or sys.exit("set TAG")
    if os.environ.get("I_KNOW_THIS_ERASES") != "yes":
        sys.exit(f"this overwrites {a.size_mib} MiB of {a.dev}; set I_KNOW_THIS_ERASES=yes")

    m = SdMux(a.port, timeout=15)
    print(m.cmd("mux host"))
    wait_readable(a.dev, 30)
    stats0 = m.kv("stats")
    off, size = a.offset_mib * MiB, a.size_mib * MiB

    pattern = os.urandom(size)
    want = hashlib.sha256(pattern).hexdigest()
    fd = os.open(a.dev, os.O_RDWR)
    os.pwrite(fd, pattern, off)
    os.fsync(fd)
    os.close(fd)

    res = {"tag": tag, "cycles_req": a.cycles, "fail": [], "t_to_dut": [], "t_to_host": [], "t_reenum": []}
    for i in range(1, a.cycles + 1):
        t0 = time.monotonic()
        r = m.cmd("mux dut")
        res["t_to_dut"].append(time.monotonic() - t0)
        if not r.startswith("OK"):
            res["fail"].append((i, "mux dut", r))
        if a.dut_cmd and subprocess.call(a.dut_cmd, shell=True) != 0:
            res["fail"].append((i, "dut-cmd", a.dut_cmd))
        time.sleep(a.dut_dwell)
        t0 = time.monotonic()
        r = m.cmd("mux host")
        res["t_to_host"].append(time.monotonic() - t0)
        if not r.startswith("OK"):
            res["fail"].append((i, "mux host", r))
        try:
            res["t_reenum"].append(wait_readable(a.dev, 30))
        except TimeoutError as e:
            res["fail"].append((i, "reappear", str(e)))
            break
        if i % a.verify_every == 0 or i == a.cycles:
            got = region_sha(a.dev, off, size)
            ok = got == want
            print(f"cycle {i}: verify {'ok' if ok else 'MISMATCH'}", flush=True)
            if not ok:
                res["fail"].append((i, "sha256", got))
    stats1 = m.kv("stats")
    res["cycles_done"] = i
    res["fw_stats_delta"] = {k: int(stats1[k]) - int(stats0.get(k, 0)) for k in stats1 if stats1[k].isdigit()}
    for k in ("t_to_dut", "t_to_host", "t_reenum"):
        v = sorted(res.pop(k)) or [0]
        res[k + "_ms"] = {"p50": round(v[len(v) // 2] * 1e3, 1), "max": round(v[-1] * 1e3, 1)}
    res["pass"] = not res["fail"]
    out = os.path.join(os.path.dirname(__file__), "..", "results", f"{tag}_stress_{time.strftime('%Y%m%d-%H%M%S')}.json")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    json.dump(res, open(out, "w"), indent=2)
    print(json.dumps(res, indent=2))
    sys.exit(0 if res["pass"] else 1)


if __name__ == "__main__":
    main()
