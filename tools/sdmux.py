#!/usr/bin/env python3
"""Host-side control for the sketchy-sdwire mux over its USB CDC port.

Protocol: one ASCII command per line, firmware answers with a single line
starting with "OK" or "ERR". See docs/cdc-protocol.md.

    sdmux.py [--port /dev/cu.usbmodemXXXX] host|dut|off|status|info|stats|raw "<cmd>"
"""
import argparse
import glob
import sys
import time

try:
    import serial  # pyserial
except ImportError:
    sys.exit("pyserial missing: pip install pyserial")

USB_VID = 0xCAFE  # development VID/PID, see firmware/src/usb_descriptors.c


def find_port():
    try:
        from serial.tools import list_ports
        for p in list_ports.comports():
            if p.vid == USB_VID and p.pid == 0x4D58 and (p.interface or "").startswith("sdmux control"):
                return p.device
    except Exception:
        pass
    cands = sorted(glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/ttyACM*"))
    if len(cands) == 1:
        return cands[0]
    sys.exit(f"cannot pick a port automatically ({cands}); pass --port")


class SdMux:
    def __init__(self, port=None, timeout=5.0):
        self.ser = serial.Serial(port or find_port(), 115200, timeout=timeout)
        self.ser.reset_input_buffer()

    def cmd(self, line, timeout=None):
        if timeout is not None:
            self.ser.timeout = timeout
        self.ser.write((line.strip() + "\n").encode())
        while True:
            resp = self.ser.readline().decode(errors="replace").strip()
            if not resp:
                raise TimeoutError(f"no answer to {line!r}")
            if resp.startswith(("OK", "ERR")):
                return resp
            # informational lines ("# ...") are echoed to stderr
            print(resp, file=sys.stderr)

    def kv(self, line, timeout=None):
        """Run a command and parse 'OK k=v k=v' into a dict."""
        resp = self.cmd(line, timeout)
        if not resp.startswith("OK"):
            raise RuntimeError(resp)
        out = {}
        for tok in resp.split()[1:]:
            if "=" in tok:
                k, v = tok.split("=", 1)
                out[k] = v
        return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("action", choices=["host", "dut", "off", "status", "info", "stats", "raw"])
    ap.add_argument("arg", nargs="?")
    a = ap.parse_args()
    m = SdMux(a.port, timeout=10)
    line = {"host": "mux host", "dut": "mux dut", "off": "mux off"}.get(a.action, a.action)
    if a.action == "raw":
        line = a.arg or "status"
    t0 = time.monotonic()
    resp = m.cmd(line)
    print(resp, f"({(time.monotonic() - t0) * 1000:.0f} ms)")
    sys.exit(0 if resp.startswith("OK") else 1)


if __name__ == "__main__":
    main()
