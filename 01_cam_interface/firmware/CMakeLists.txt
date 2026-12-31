cmake_minimum_required(VERSION 3.20)
project(PortentaH7DualCore LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMSIS_CORE "${CMAKE_CURRENT_LIST_DIR}/Drivers/CMSIS/Include")
set(CMSIS_DEVICE "${CMAKE_CURRENT_LIST_DIR}/Drivers/CMSIS/Device/ST/STM32H7xx/Include")
set(HAL_ROOT "${CMAKE_CURRENT_LIST_DIR}/Drivers/STM32H7xx_HAL_Driver")
set(HAL_SRC "${HAL_ROOT}/Src")
set(COMMON "${CMAKE_CURRENT_LIST_DIR}/Applications/Common")

function(configure_core target cpu core_define fpu linker)
  target_include_directories(${target} PRIVATE
    Core/Inc CoreM4/Inc
    "${COMMON}/Inc")
  target_include_directories(${target} SYSTEM PRIVATE "${CMSIS_CORE}" "${CMSIS_DEVICE}")
  target_compile_definitions(${target} PRIVATE STM32H747xx ${core_define})
  target_compile_options(${target} PRIVATE
    -mcpu=${cpu} -mthumb -mfpu=${fpu} -mfloat-abi=hard
    -ffreestanding -fno-builtin -ffunction-sections -fdata-sections
    -Wall -Wextra -Wshadow -Wconversion -Werror=implicit-function-declaration)
  target_link_options(${target} PRIVATE
    -mcpu=${cpu} -mthumb -mfpu=${fpu} -mfloat-abi=hard -nostartfiles
    "-T${CMAKE_CURRENT_LIST_DIR}/${linker}"
    -Wl,--gc-sections -Wl,--build-id=none
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${target}.map"
    -Wl,--print-memory-usage)
  set_target_properties(${target} PROPERTIES SUFFIX ".elf"
    LINK_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/${linker}")
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${target}> "${CMAKE_CURRENT_BINARY_DIR}/${target}.hex"
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}> "${CMAKE_CURRENT_BINARY_DIR}/${target}.bin"
    COMMAND ${CMAKE_SIZE} --format=berkeley $<TARGET_FILE:${target}>
    COMMENT "Creating ELF, HEX, BIN, map, and size outputs for ${target}")
endfunction()

add_executable(portenta_m7
  Core/Src/startup.c Core/Src/platform_m7.c Core/Src/shared_mailbox.c Core/Src/main_m7.c
  Core/Src/system_clock.c
  Applications/Common/Src/capstone_wire.c Applications/Common/Src/capstone_mailbox.c
  Applications/Camera/Src/camera_capture.c
  "${HAL_SRC}/stm32h7xx_hal.c" "${HAL_SRC}/stm32h7xx_hal_cortex.c"
  "${HAL_SRC}/stm32h7xx_hal_gpio.c" "${HAL_SRC}/stm32h7xx_hal_dma.c"
  "${HAL_SRC}/stm32h7xx_hal_dma_ex.c"
  "${HAL_SRC}/stm32h7xx_hal_dcmi.c" "${HAL_SRC}/stm32h7xx_hal_i2c.c"
  "${HAL_SRC}/stm32h7xx_hal_tim.c" "${HAL_SRC}/stm32h7xx_hal_rcc.c"
  "${HAL_SRC}/stm32h7xx_hal_rcc_ex.c" "${HAL_SRC}/stm32h7xx_hal_pwr.c"
  "${HAL_SRC}/stm32h7xx_hal_pwr_ex.c" "${HAL_SRC}/stm32h7xx_hal_flash.c"
  "${HAL_SRC}/stm32h7xx_hal_flash_ex.c")
target_include_directories(portenta_m7 PRIVATE
  Applications/Camera/Inc
  "${HAL_ROOT}/Inc")
target_compile_definitions(portenta_m7 PRIVATE USE_HAL_DRIVER)
configure_core(portenta_m7 cortex-m7 CORE_CM7 fpv5-d16 Linker/STM32H747XIHX_M7.ld)

add_executable(portenta_m4
  Core/Src/startup.c CoreM4/Src/platform_m4.c CoreM4/Src/main_m4.c
  Core/Src/shared_mailbox.c
  Applications/Common/Src/capstone_wire.c Applications/Common/Src/capstone_mailbox.c)
configure_core(portenta_m4 cortex-m4 CORE_CM4 fpv4-sp-d16 Linker/STM32H747XIHX_M4.ld)
