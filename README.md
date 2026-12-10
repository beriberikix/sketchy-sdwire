# sketchy-sdwire

A low-cost, open-source SD card mux. A USB host and a device-under-test share one microSD card. The host sees it as
USB mass storage; the DUT sees it through a microSD-male plug. A command flips the mux and power-cycles the card on every switch.

**Status: Phase 0 (breadboard prototype) is ready to build. Nothing has been measured on hardware yet.**
The hardware/ PCB phases wait for the decision gate in [docs/decision-gate.md](docs/decision-gate.md).

| Dir | Contents |
|---|---|
| `prototype/` | Shopping list, pin-level wiring and breadboard notes ([prototype/README.md](prototype/README.md)) |
| `firmware/` | Pico SDK firmware for RP2040 and RP2350 from one codebase: PIO-SDIO, TinyUSB MSC, 2× CDC (control, DUT console), break-before-make mux |
| `tests/` | Validation scripts shared by the breadboard and the PCB (dd+sha256, f3, switch stress, gate matrix, DUT dmesg) |
| `tools/sdmux.py` | Host CLI for the control port |
| `docs/` | Protocol, decision gate, research notes (parts, prices, licences, errata) |
| `hardware/` | Empty until the gate is passed (Phase 1-3) |

## Build the firmware
```sh
export PICO_SDK_PATH=~/.local/toolchains/pico-sdk          # SDK 2.1.1 with TinyUSB 0.18
export PICO_TOOLCHAIN_PATH=~/.local/toolchains/arm-gnu-toolchain-14.2.rel1-darwin-arm64-arm-none-eabi
cd firmware
cmake -B build-pico  -DPICO_BOARD=pico  && cmake --build build-pico  -j   # RP2040 -> build-pico/sdmux.uf2
cmake -B build-pico2 -DPICO_BOARD=pico2 && cmake --build build-pico2 -j   # RP2350 -> build-pico2/sdmux.uf2
```
Hold BOOTSEL, plug in, and copy the .uf2 to the RPI-RP2 / RP2350 drive.

## Use
```sh
pip install pyserial
tools/sdmux.py --port /dev/cu.usbmodemXXXX1 status
tools/sdmux.py dut        # card -> DUT (host sees "no medium")
tools/sdmux.py host       # card -> USB host
```
The DUT console is the second CDC port.

## Validate (same scripts for breadboard and PCB; results go to results/)
```sh
TAG=bb-rp2040 python3 tests/40_gate_matrix.py                                    # clocks, SDIO throughput, resources
TAG=bb-rp2040-25m I_KNOW_THIS_ERASES=yes tests/10_dd_sha256.sh /dev/diskN 256    # USB throughput + sha256
TAG=bb-rp2040-25m tests/20_f3.sh /Volumes/SDTEST                                 # f3write/f3read
TAG=bb-rp2040-25m I_KNOW_THIS_ERASES=yes python3 tests/30_switch_stress.py --dev /dev/rdiskN --cycles 1000
ssh pi@dut 'bash -s' < tests/90_dut_mmc_errors.sh                                # on the DUT
```

## Licences
- Project code: MIT (see LICENSE).
- `firmware/lib/SDIO_RP2350` is vendored from Rabbit Hole Computing and is MIT; see VENDORED.md for the one local patch.
- carlk3's SDIO driver was deliberately avoided: it is labelled Apache-2.0 but is GPL-derived.

## Open risks
- SDIO_RP2350 is untested by upstream on the RP2040. This is the main breadboard experiment.
- USB Full-Speed caps *host-side* throughput at about 1 MB/s, so re-flashing an image takes tens of minutes. DUT boot speed is unaffected: the DUT talks to the card directly through the bus switch. A HS card-reader IC would be 20-30× faster for flashing; see the gate doc.
- The reference DUT is a Raspberry Pi 4. Which bus mode it negotiates through the mux (3.3 V high-speed vs 1.8 V UHS) is UNVERIFIED and is checked by `tests/90_dut_mmc_errors.sh`. The UHS voltage switch is undone only by a card power cycle, which every mux switch performs.
- The USB VID/PID is TinyUSB's development pair (0xCAFE). A real PID is needed before release.
- JLC stock of the QSPI flash parts was "n/a" on 2026-12-10 (NOR shortage).
- The TS3A27518E has no Ioff, so a powered DUT with an unpowered mux back-drives it. The CBTLV3257 has Ioff.
