# Arduino Portenta H7 native dual-core platform

This folder contains the platform-only source for the STM32H747 Portenta H7: independent Cortex-M7 and Cortex-M4 bare-metal images, the M7-to-M4 boot handoff, and a bounded shared-SRAM4 message exchange.

It intentionally does not include camera, Ethernet, visual-inspection, or motion-control applications. Those are separate projects in the parent repository.

## Build

Install CMake, Ninja, and the Arm GNU Embedded toolchain. Set `STM32_GNU_TOOLCHAIN_BIN` to the directory containing `arm-none-eabi-gcc`, `arm-none-eabi-objcopy`, and `arm-none-eabi-size`.

```sh
cmake -S firmware -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=firmware/cmake/arm-none-eabi-toolchain.cmake
cmake --build build
```

The build creates `portenta_m7.elf/.hex/.bin` and `portenta_m4.elf/.hex/.bin` in `build/`. Review the linker maps before flashing. Flashing the M4 image before the M7 image is recommended because the M7 image releases the M4 from reset.

## Design

- M7 image: `0x08040000`; M7 initializes the mailbox, then releases M4.
- M4 image: `0x08100000`; M4 starts independently and responds to M7 mailbox requests.
- Shared SRAM4: `0x38000000`, 64 KiB; the bounded mailbox is linked at the same address by both images.
- Message framing is versioned and length-bounded, includes a sequence and CRC-32, and transfers values rather than pointers.

This minimal platform leaves the clock tree inherited from the Portenta boot path and does not claim calibrated timing or stress-tested reset recovery. The LED indicators show qualitative liveness and accepted mailbox replies only. The December 28, 2026 cross-build produced 2,688-byte M7 and 2,048-byte M4 BIN files, with 33,120 bytes allocated to the mailbox in each linker map. These images have not yet been flashed and validated on the board; those figures are build measurements, not hardware results.

## Third-party source

CMSIS device and core headers are included under `firmware/Drivers/CMSIS` with their upstream license and source notes. See `firmware/Drivers/CMSIS/README.md` and `firmware/Drivers/CMSIS/LICENSE.txt`.
