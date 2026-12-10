#!/usr/bin/env python3
"""Decision-gate measurement matrix. Run on each board (Pico, Pico 2) with the same card.

    TAG=bb-rp2040 python3 tests/40_gate_matrix.py [--write-lba 4194304]

For each sys clock x requested SD clock it records what the firmware actually achieved
(clk_hz, hs, PIO divider implied), internal SDIO read throughput (no USB), CRC/retry counters,
and resource usage (info). --write-lba also benchmarks writes at that LBA (DESTROYS 8 MiB there).
USB MSC throughput is measured separately by tests/10_dd_sha256.sh (it needs the host block device).
"""
import argparse
import json
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from sdmux import SdMux  # noqa: E402

SYS_MHZ = {"RP2040": [125, 133, 150, 200], "RP2350": [150, 200]}
SD_HZ = [12_500_000, 25_000_000, 50_000_000]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--write-lba", type=int)
    ap.add_argument("--mib", type=int, default=8)
    a = ap.parse_args()
    tag = os.environ.get("TAG") or sys.exit("set TAG")
    m = SdMux(a.port, timeout=60)
    info = m.kv("info")
    chip = info["chip"]
    rows = []
    for mhz in SYS_MHZ[chip]:
        r = m.kv(f"sysclk {mhz}") if m.cmd("mux host").startswith("OK") else {}
        for hz in SD_HZ:
            row = {"sys_mhz": mhz, "req_hz": hz}
            resp = m.cmd(f"clk {hz}")
            st = m.kv("status")
            row.update(ok=resp.startswith("OK"), clk_hz=int(st["clk_hz"]), hs=st["hs"] == "1",
                       divider=round(mhz * 1e6 / max(int(st["clk_hz"]), 1), 2))
            if row["ok"]:
                m.cmd("reset_stats")
                b = m.kv(f"bench read {a.mib}")
                row["sdio_read_KiBps"] = int(b["KiBps"])
                if a.write_lba is not None:
                    b = m.kv(f"bench write {a.write_lba} {a.mib}")
                    row["sdio_write_KiBps"] = int(b["KiBps"])
                s = m.kv("stats")
                row.update(crc=int(s["crc"]), retries=int(s["retries"]), timeouts=int(s["timeouts"]))
            print(row, flush=True)
            rows.append(row)
    m.cmd("sysclk " + str(SYS_MHZ[chip][0]))
    m.cmd("clk 25000000")
    out = {"tag": tag, "info": info, "rows": rows}
    path = os.path.join(os.path.dirname(__file__), "..", "results", f"{tag}_gate_{time.strftime('%Y%m%d-%H%M%S')}.json")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    json.dump(out, open(path, "w"), indent=2)
    print("wrote", path)


if __name__ == "__main__":
    main()
