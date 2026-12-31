#ifndef STM32H7XX_HAL_CONF_H
#define STM32H7XX_HAL_CONF_H

 
#define HAL_MODULE_ENABLED
#define HAL_CORTEX_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED
#define HAL_DCMI_MODULE_ENABLED
#define HAL_FLASH_MODULE_ENABLED
#define HAL_ETH_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_I2C_MODULE_ENABLED
#define HAL_MDMA_MODULE_ENABLED
#define HAL_PCD_MODULE_ENABLED
#define HAL_PWR_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_SDRAM_MODULE_ENABLED
#define HAL_SAI_MODULE_ENABLED
#define HAL_TIM_MODULE_ENABLED
#define HAL_SD_MODULE_ENABLED

 


#define ETH_RX_DESC_CNT                12U
#define ETH_TX_DESC_CNT                8U
#define HSE_VALUE                  25000000UL
#define HSE_STARTUP_TIMEOUT        100UL
#define CSI_VALUE                  4000000UL
#define HSI_VALUE                  64000000UL
#define LSE_VALUE                  32768UL
#define LSE_STARTUP_TIMEOUT        5000UL
#define LSI_VALUE                  32000UL
#define EXTERNAL_CLOCK_VALUE       12288000UL

#define VDD_VALUE                  3300UL
#define TICK_INT_PRIORITY          0x0FUL
#define USE_RTOS                   0U
#define USE_SD_TRANSCEIVER         0U
#define USE_SPI_CRC                1U
#define USE_FLASH_ECC              0U
#define USE_SDIO_TRANSCEIVER       0U
#define SDIO_MAX_IO_NUMBER         7U

#define USE_HAL_CORTEX_REGISTER_CALLBACKS 0U
#define USE_HAL_FLASH_REGISTER_CALLBACKS  0U
#define USE_HAL_GPIO_REGISTER_CALLBACKS   0U
#define USE_HAL_PCD_REGISTER_CALLBACKS    0U
#define USE_HAL_PWR_REGISTER_CALLBACKS    0U
#define USE_HAL_RCC_REGISTER_CALLBACKS    0U

#define assert_param(expr) ((void)0U)

#include "stm32h7xx_hal_rcc.h"
#include "stm32h7xx_hal_gpio.h"
#include "stm32h7xx_hal_cortex.h"
#include "stm32h7xx_hal_flash.h"
#include "stm32h7xx_hal_mdma.h"
#include "stm32h7xx_hal_dma.h"
#include "stm32h7xx_hal_dcmi.h"
#include "stm32h7xx_hal_tim.h"
#include "stm32h7xx_hal_sdram.h"
#include "stm32h7xx_hal_eth.h"
#include "stm32h7xx_hal_i2c.h"
#include "stm32h7xx_hal_sai.h"
#include "stm32h7xx_hal_sd.h"
#include "stm32h7xx_hal_pcd.h"
#include "stm32h7xx_hal_pwr.h"

#endif
