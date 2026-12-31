# 01 Camera interface

## Base project and camera code

This project is a full copy of `dual_core_platform`, extended with the local HM01B0 camera driver and one-shot capture application. The build compiles `firmware/Applications/Camera/Src/camera_capture.c` from this project. The M7 app configures the HM01B0 over I2C, starts its 6 MHz camera clock, configures DCMI/DMA, captures one 320×240 8-bit grayscale frame, and keeps the 76,800-byte frame in M7 RAM. Shared STM32 HAL configuration lives in `Applications/Common/Inc`; this project has no Ethernet application. The M4 image remains the dual-core mailbox responder.

## Build

Install CMake, Ninja, and Arm GNU Embedded tools. Set `STM32_GNU_TOOLCHAIN_BIN` to the directory containing `arm-none-eabi-gcc`, `arm-none-eabi-objcopy`, and `arm-none-eabi-size`. From this directory:

```sh
cmake -S firmware -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/firmware/cmake/arm-none-eabi-toolchain.cmake"
cmake --build build
```

The build produces M7 and M4 ELF, HEX, BIN, and map files under `build/`. The M7 build was cross-compiled successfully. It reports about 77 KiB of static M7 RAM, including the 76,800-byte image buffer.

## Flash

Connect the Portenta H7 over ST-LINK/SWD, with the HM01B0 Vision Shield attached. With STM32CubeProgrammer installed, flash M4 before M7:

```sh
dfu-util -d 2341:035b -a 0 -s 0x08100000 -D build/portenta_m4.bin
dfu-util -d 2341:035b -a 0 -s 0x08040000:leave -D build/portenta_m7.bin
```

## Manual check

After reset, the M7 waits for one complete frame. On capture success, blue uses a one-second full on/off heartbeat driven by DWT; sensor initialization or capture failure uses a faster blue blink. Green remains a steady board indicator. Use a debugger to inspect `g_camera_capture_status`, `g_camera_capture_count`, `g_frame` (76,800 bytes), and `g_camera_frame_checksum`.
