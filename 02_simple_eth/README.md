# 02 Simple Ethernet

## Base and local sources

This is a full copy of `01_cam_interface` with its camera application removed from the M7 build and a local Ethernet/LwIP application added. The HAL, LwIP 2.2.1, Ethernet driver, CMSIS files, startup, and application sources required by this project are stored under this project directory; the build does not use source files from sibling projects.

The M7 initializes the Portenta Ethernet MAC/PHY and LwIP with a deterministic static address `192.168.1.100/24`, handles ICMP, and keeps polling the network. It also exposes a UDP echo endpoint on port `5005` for direct laptop-to-board transport checks. USB CDC provides `help` and `status`; the status line includes clock, PHY registers, startup result, carrier, and UDP readiness. The project includes the reference PHY strap/TX pin setup, the 400/200 MHz clock tree, and non-cacheable Ethernet DMA SRAM.

## Build and flash

The project builds from its own `firmware/` tree and does not read sources from
another project. Set `STM32_GNU_TOOLCHAIN_BIN` to the Arm GNU Embedded tools
directory, then run from this directory:

```sh
cmake -S firmware -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/firmware/cmake/arm-none-eabi-toolchain.cmake"
cmake --build build
```

```sh
dfu-util -d 2341:035b -a 0 -s 0x08100000 -D build/portenta_m4.bin
dfu-util -d 2341:035b -a 0 -s 0x08040000:leave -D build/portenta_m7.bin
```

The M4 image is written first at `0x08100000`; the M7 image is written to
`0x08040000` and requests DFU leave/reboot. If DFU is unavailable, the same HEX
files can be written through an ST-LINK with STM32CubeProgrammer:

```sh
STM32_Programmer_CLI -c port=SWD -w build/portenta_m4.hex -v
STM32_Programmer_CLI -c port=SWD -w build/portenta_m7.hex -v -rst
```

## Manual check

Connect the Ethernet cable between the Vision Shield and laptop adapter (or through a switch). Set the laptop Ethernet adapter to `192.168.1.1/24`, confirm the interface reports `LOWER_UP`/carrier, then ping `192.168.1.100`:

```sh
sudo ip addr flush dev <ethernet-interface>
sudo ip addr add 192.168.1.1/24 dev <ethernet-interface>
sudo ip link set <ethernet-interface> up
ping -c 5 192.168.1.100
python3 tests/hil_test.py --interface <ethernet-interface> --ip 192.168.1.100
```

Green toggling indicates the MCU sees PHY link. Blue blinking means Ethernet startup failed. The HIL check validates the route and carrier, sends five ICMP pings, then sends a unique UDP payload to port 5005 and requires an exact echo. It does not change host networking.

Run the board check with the actual Portenta adapter name:

```sh
python3 tests/hil_test.py --interface <portenta-interface> --report 02_hil_report.json
```

The check verifies that the route to `192.168.1.100` uses that adapter, checks
carrier, and sends five pings only when both checks pass. It never changes the
host network configuration.

## Latest board result — 2027-01-01

Project 02 was aligned with the verified reference startup/service order. The
startup file no longer contains stale camera/profiler vector references, and
the CMake link float ABI now matches the hard-float compile ABI. Both images
clean-build and were transferred over DFU (M4 2,488 bytes, M7 92,940 bytes).

After reboot, USB CDC enumerated and `status` reported 400/200 MHz clocks,
`eth_started=1`, `start_result=0`, `ready=1`, `udp_echo=1`, PHY ID `0x0007C131`,
100 Mb/s full duplex, and `192.168.1.100`. The HIL suite passed all four
checks: route interlock, carrier, five ICMP replies, and exact UDP echo. The
report is [`board_hil_2027-01-01_refalign.json`](board_hil_2027-01-01_refalign.json).

## Earlier board result — 2026-12-29

The standalone firmware clean-built and both M4/M7 images transferred in DFU.
On the latest board run the host route interlock passed, but the Ethernet
adapter reported carrier `0`; ping and UDP echo were skipped. The USB CDC
device also did not enumerate, so the new `status` console could not be read.
This means UDP echo is implemented and builds, but is not yet board-verified.
See [`board_hil_2026-12-29.json`](board_hil_2026-12-29.json) and the root
[`BOARD_TEST_RESULTS.md`](../BOARD_TEST_RESULTS.md).
