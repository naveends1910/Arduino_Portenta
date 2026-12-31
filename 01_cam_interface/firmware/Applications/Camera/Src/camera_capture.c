#include "camera_capture.h"

#include "stm32h7xx_hal.h"

#include <stddef.h>

#define HM01B0_ADDRESS (0x24U << 1U)
#define HM01B0_ID_HIGH 0x0000U
#define HM01B0_ID_LOW  0x0001U
#define CAMERA_WIDTH 320U
#define CAMERA_HEIGHT 240U
#define CAMERA_BYTES (CAMERA_WIDTH * CAMERA_HEIGHT)
#define CAMERA_CLOCK_HZ 6000000U

static DCMI_HandleTypeDef g_dcmi;
static DMA_HandleTypeDef g_dcmi_dma;
static I2C_HandleTypeDef g_i2c3;
static TIM_HandleTypeDef g_camera_clock;
static volatile uint8_t g_frame_complete;
static volatile uint8_t g_frame_error;
static uint16_t g_sensor_id;
static uint8_t g_initialized;
static uint32_t g_frames_captured;

static const struct { uint16_t reg; uint8_t value; } g_hm01b0_qvga[] = {
    {0x1003U, 0x08U}, {0x1007U, 0x08U}, {0x3044U, 0x0AU},
    {0x3045U, 0x00U}, {0x3047U, 0x0AU}, {0x3050U, 0xC0U},
    {0x3051U, 0x42U}, {0x3052U, 0x50U}, {0x3053U, 0x00U},
    {0x3054U, 0x03U}, {0x3055U, 0xF7U}, {0x3056U, 0xF8U},
    {0x3057U, 0x29U}, {0x3058U, 0x1FU}, {0x3059U, 0x1EU},
    {0x3064U, 0x00U}, {0x3065U, 0x04U}, {0x3067U, 0x00U},
    {0x1000U, 0x43U}, {0x1001U, 0x43U}, {0x1002U, 0x43U},
    {0x0350U, 0x7FU}, {0x1006U, 0x01U}, {0x1003U, 0x00U},
    {0x1008U, 0x01U}, {0x1009U, 0xA0U}, {0x100AU, 0x60U},
    {0x100BU, 0x90U}, {0x100CU, 0x40U}, {0x1012U, 0x00U},
    {0x2000U, 0x07U}, {0x2003U, 0x00U}, {0x2004U, 0x1CU},
    {0x2007U, 0x00U}, {0x2008U, 0x58U}, {0x200BU, 0x00U},
    {0x200CU, 0x7AU}, {0x200FU, 0x00U}, {0x2010U, 0xB8U},
    {0x2013U, 0x00U}, {0x2014U, 0x58U}, {0x2017U, 0x00U},
    {0x2018U, 0x9BU}, {0x2100U, 0x01U}, {0x2101U, 0x64U},
    {0x2102U, 0x0AU}, {0x2103U, 0x03U}, {0x2104U, 0x05U},
    {0x2105U, 0x01U}, {0x2106U, 0x02U}, {0x2108U, 0x04U},
    {0x2109U, 0x04U}, {0x210BU, 0xC0U}, {0x0202U, 0x01U},
    {0x0203U, 0x08U}, {0x0205U, 0x00U}, {0x210DU, 0x20U},
    {0x020EU, 0x01U}, {0x020FU, 0x00U}, {0x210EU, 0x00U},
    {0x210FU, 0x00U}, {0x2110U, 0x3CU}, {0x2111U, 0x00U},
    {0x2112U, 0x32U}, {0x2150U, 0x00U}, {0x0340U, 0x01U},
    {0x0341U, 0x04U}, {0x0342U, 0x01U}, {0x0343U, 0x78U},
    {0x3010U, 0x01U}, {0x0383U, 0x01U}, {0x0387U, 0x01U},
    {0x0390U, 0x00U}, {0x3011U, 0x70U}, {0x3059U, 0x02U},
    {0x3060U, 0x0BU}, {0x0101U, 0x00U}, {0x0104U, 0x01U},
    {0x3068U, 0x21U}
};

static HAL_StatusTypeDef hm01b0_write(uint16_t reg, uint8_t value)
{
    uint8_t bytes[3] = {(uint8_t)(reg >> 8U), (uint8_t)reg, value};
    return HAL_I2C_Master_Transmit(&g_i2c3, HM01B0_ADDRESS, bytes, sizeof(bytes), 100U);
}

static HAL_StatusTypeDef hm01b0_read(uint16_t reg, uint8_t *value)
{
    uint8_t address[2] = {(uint8_t)(reg >> 8U), (uint8_t)reg};
    HAL_StatusTypeDef status = HAL_I2C_Master_Transmit(&g_i2c3, HM01B0_ADDRESS,
                                                       address, sizeof(address), 100U);
    if (status == HAL_OK) {
        status = HAL_I2C_Master_Receive(&g_i2c3, HM01B0_ADDRESS, value, 1U, 100U);
    }
    return status;
}

static HAL_StatusTypeDef camera_sensor_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOC_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_13;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &gpio);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);
    HAL_Delay(10U);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
    HAL_Delay(20U);

    __HAL_RCC_GPIOH_CLK_ENABLE();
    __HAL_RCC_I2C3_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_7 | GPIO_PIN_8;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF4_I2C3;
    HAL_GPIO_Init(GPIOH, &gpio);
    g_i2c3.Instance = I2C3;
    g_i2c3.Init.Timing = 0x00C0EAFFU;
    g_i2c3.Init.OwnAddress1 = 0U;
    g_i2c3.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    g_i2c3.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    g_i2c3.Init.OwnAddress2 = 0U;
    g_i2c3.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
    g_i2c3.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    g_i2c3.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&g_i2c3) != HAL_OK) {
        return HAL_ERROR;
    }
    uint8_t id_high = 0U;
    uint8_t id_low = 0U;
    if ((hm01b0_read(HM01B0_ID_HIGH, &id_high) != HAL_OK) ||
        (hm01b0_read(HM01B0_ID_LOW, &id_low) != HAL_OK)) {
        g_sensor_id = 0xFFFFU;
        return HAL_ERROR;
    }
    g_sensor_id = (uint16_t)(((uint16_t)id_high << 8U) | id_low);
    if (g_sensor_id != 0x01B0U) {
         
        return HAL_ERROR;
    }
    if (hm01b0_write(0x0103U, 0x01U) != HAL_OK) {
        return HAL_ERROR;
    }
    HAL_Delay(5U);
    for (uint32_t i = 0U; i < (sizeof(g_hm01b0_qvga) / sizeof(g_hm01b0_qvga[0])); ++i) {
        if (hm01b0_write(g_hm01b0_qvga[i].reg, g_hm01b0_qvga[i].value) != HAL_OK) {
            return HAL_ERROR;
        }
    }
    return hm01b0_write(0x0100U, 0x01U);
}

static HAL_StatusTypeDef camera_clock_start(void)
{
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOK_CLK_ENABLE();
    __HAL_RCC_TIM1_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_1;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF1_TIM1;
    HAL_GPIO_Init(GPIOK, &gpio);
    const uint32_t timer_clock = HAL_RCC_GetPCLK2Freq() * 2U;
    const uint32_t period = (timer_clock / CAMERA_CLOCK_HZ) - 1U;
    g_camera_clock.Instance = TIM1;
    g_camera_clock.Init.Prescaler = 0U;
    g_camera_clock.Init.CounterMode = TIM_COUNTERMODE_UP;
    g_camera_clock.Init.Period = period;
    g_camera_clock.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    g_camera_clock.Init.RepetitionCounter = 0U;
    g_camera_clock.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&g_camera_clock) != HAL_OK) {
        return HAL_ERROR;
    }
    TIM_OC_InitTypeDef channel = {0};
    channel.OCMode = TIM_OCMODE_PWM1;
    channel.Pulse = (period + 1U) / 2U;
    channel.OCPolarity = TIM_OCPOLARITY_HIGH;
    channel.OCFastMode = TIM_OCFAST_DISABLE;
    if ((HAL_TIM_PWM_ConfigChannel(&g_camera_clock, &channel, TIM_CHANNEL_1) != HAL_OK) ||
        (HAL_TIM_PWM_Start(&g_camera_clock, TIM_CHANNEL_1) != HAL_OK)) {
        return HAL_ERROR;
    }
    return HAL_OK;
}

void HAL_DCMI_MspInit(DCMI_HandleTypeDef *hdcmi)
{
    (void)hdcmi;
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_DCMI_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOH_CLK_ENABLE();
    __HAL_RCC_GPIOI_CLK_ENABLE();
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF13_DCMI;
    gpio.Pin = GPIO_PIN_4 | GPIO_PIN_6; HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_14;
    HAL_GPIO_Init(GPIOH, &gpio);
    gpio.Pin = GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7;
    HAL_GPIO_Init(GPIOI, &gpio);

    __HAL_RCC_DMA2_CLK_ENABLE();
    g_dcmi_dma.Instance = DMA2_Stream3;
    g_dcmi_dma.Init.Request = DMA_REQUEST_DCMI;
    g_dcmi_dma.Init.Direction = DMA_PERIPH_TO_MEMORY;
    g_dcmi_dma.Init.PeriphInc = DMA_PINC_DISABLE;
    g_dcmi_dma.Init.MemInc = DMA_MINC_ENABLE;
    g_dcmi_dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    g_dcmi_dma.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
    g_dcmi_dma.Init.Mode = DMA_NORMAL;
    g_dcmi_dma.Init.Priority = DMA_PRIORITY_HIGH;
    g_dcmi_dma.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
    g_dcmi_dma.Init.MemBurst = DMA_MBURST_INC4;
    g_dcmi_dma.Init.PeriphBurst = DMA_PBURST_SINGLE;
    (void)HAL_DMA_Init(&g_dcmi_dma);
    __HAL_LINKDMA(&g_dcmi, DMA_Handle, g_dcmi_dma);
    HAL_NVIC_SetPriority(DCMI_IRQn, 5U, 0U);
    HAL_NVIC_EnableIRQ(DCMI_IRQn);
    HAL_NVIC_SetPriority(DMA2_Stream3_IRQn, 5U, 0U);
    HAL_NVIC_EnableIRQ(DMA2_Stream3_IRQn);
}

void DCMI_IRQHandler(void) { HAL_DCMI_IRQHandler(&g_dcmi); }
void DMA2_Stream3_IRQHandler(void) { HAL_DMA_IRQHandler(&g_dcmi_dma); }

void HAL_DCMI_FrameEventCallback(DCMI_HandleTypeDef *hdcmi)
{
    (void)hdcmi;
    g_frame_complete = 1U;
}

void HAL_DCMI_ErrorCallback(DCMI_HandleTypeDef *hdcmi)
{
    (void)hdcmi;
    g_frame_error = 1U;
}

portenta_camera_result_t PortentaCamera_Init(void)
{
    if (g_initialized != 0U) {
        return PORTENTA_CAMERA_OK;
    }
     

    if (camera_clock_start() != HAL_OK) {
        return PORTENTA_CAMERA_CONFIG_ERROR;
    }
    HAL_Delay(10U);
    if (camera_sensor_init() != HAL_OK) {
        return PORTENTA_CAMERA_SENSOR_ID;
    }
    g_dcmi.Instance = DCMI;
    g_dcmi.Init.SynchroMode = DCMI_SYNCHRO_HARDWARE;
    g_dcmi.Init.PCKPolarity = DCMI_PCKPOLARITY_FALLING;
    g_dcmi.Init.VSPolarity = DCMI_VSPOLARITY_LOW;
    g_dcmi.Init.HSPolarity = DCMI_HSPOLARITY_LOW;
    g_dcmi.Init.CaptureRate = DCMI_CR_ALL_FRAME;
    g_dcmi.Init.ExtendedDataMode = DCMI_EXTEND_DATA_8B;
    g_dcmi.Init.JPEGMode = DCMI_JPEG_DISABLE;
    g_dcmi.Init.ByteSelectMode = DCMI_BSM_ALL;
    g_dcmi.Init.ByteSelectStart = DCMI_OEBS_ODD;
    g_dcmi.Init.LineSelectMode = DCMI_LSM_ALL;
    g_dcmi.Init.LineSelectStart = DCMI_OELS_ODD;
    if (HAL_DCMI_Init(&g_dcmi) != HAL_OK) {
        return PORTENTA_CAMERA_CONFIG_ERROR;
    }
     

    if ((HAL_DCMI_ConfigCROP(&g_dcmi, 0U, 0U, CAMERA_WIDTH - 1U, CAMERA_HEIGHT - 1U) != HAL_OK) ||
        (HAL_DCMI_EnableCROP(&g_dcmi) != HAL_OK)) {
        return PORTENTA_CAMERA_CONFIG_ERROR;
    }
    __HAL_DCMI_DISABLE_IT(&g_dcmi, DCMI_IT_LINE);
    g_initialized = 1U;
    return PORTENTA_CAMERA_OK;
}

static uint8_t *g_capture_target;

portenta_camera_result_t PortentaCamera_StartCapture(uint8_t *frame, uint32_t frame_bytes)
{
    if ((frame == NULL) || (frame_bytes < CAMERA_BYTES) ||
        (((uintptr_t)frame & 31U) != 0U)) {
        return PORTENTA_CAMERA_CONFIG_ERROR;
    }
    if (g_capture_target != NULL) {
        return PORTENTA_CAMERA_BUSY;
    }
    const portenta_camera_result_t init = PortentaCamera_Init();
    if (init != PORTENTA_CAMERA_OK) {
        return init;
    }
    g_frame_complete = 0U;
    g_frame_error = 0U;
    SCB_CleanInvalidateDCache_by_Addr((uint32_t *)frame, (int32_t)CAMERA_BYTES);
    __DSB();
     

    if (HAL_DCMI_Start_DMA(&g_dcmi, DCMI_MODE_SNAPSHOT, (uint32_t)frame,
                           CAMERA_BYTES / sizeof(uint32_t)) != HAL_OK) {
        return PORTENTA_CAMERA_CONFIG_ERROR;
    }
    g_capture_target = frame;
    return PORTENTA_CAMERA_OK;
}

portenta_camera_result_t PortentaCamera_PollCapture(void)
{
    if (g_capture_target == NULL) {
        return PORTENTA_CAMERA_CONFIG_ERROR;
    }
    if ((g_frame_complete == 0U) && (g_frame_error == 0U)) {
        return PORTENTA_CAMERA_BUSY;
    }
    (void)HAL_DCMI_Stop(&g_dcmi);
    SCB_InvalidateDCache_by_Addr((uint32_t *)g_capture_target, (int32_t)CAMERA_BYTES);
    __DSB();
    g_capture_target = NULL;
    if (g_frame_error != 0U) {
        return PORTENTA_CAMERA_CAPTURE_ERROR;
    }
    ++g_frames_captured;
    return PORTENTA_CAMERA_OK;
}

void PortentaCamera_AbortCapture(void)
{
    if (g_capture_target != NULL) {
        (void)HAL_DCMI_Stop(&g_dcmi);
        g_capture_target = NULL;
    }
}

portenta_camera_result_t PortentaCamera_Capture(uint8_t *frame,
                                                uint32_t frame_bytes,
                                                uint32_t timeout_ms)
{
    portenta_camera_result_t result = PortentaCamera_StartCapture(frame, frame_bytes);
    if (result != PORTENTA_CAMERA_OK) {
        return result;
    }
    const uint32_t start = HAL_GetTick();
    while ((result = PortentaCamera_PollCapture()) == PORTENTA_CAMERA_BUSY) {
        if ((uint32_t)(HAL_GetTick() - start) >= timeout_ms) {
            PortentaCamera_AbortCapture();
            return PORTENTA_CAMERA_CAPTURE_TIMEOUT;
        }
    }
    return result;
}

portenta_camera_result_t PortentaCamera_CaptureQvga(uint8_t *frame,
                                                    uint32_t frame_bytes,
                                                    uint32_t timeout_ms)
{
    return PortentaCamera_Capture(frame, frame_bytes, timeout_ms);
}

uint16_t PortentaCamera_GetSensorId(void) { return g_sensor_id; }
uint32_t PortentaCamera_GetFrameCount(void) { return g_frames_captured; }
