#include "usb_cdc.h"
#include "usb_reset_policy.h"

#include <string.h>

#include "stm32h7xx_hal.h"
#include "usbd_cdc.h"
#include "usbd_core.h"

#define PORTENTA_USB_VID 0x2341U
#define PORTENTA_USB_PID 0x025BU
#define CDC_TX_RING_SIZE 4096U
static PCD_HandleTypeDef g_pcd;
static USBD_HandleTypeDef g_usb;
static volatile usb_reset_policy_t g_reset_policy;
static volatile uint8_t g_usb_init_status;
static _Alignas(4) uint8_t g_cdc_rx_buffer[CDC_DATA_HS_MAX_PACKET_SIZE];
static _Alignas(4) uint8_t g_cdc_tx_buffer[CDC_DATA_HS_MAX_PACKET_SIZE];
static volatile uint16_t g_rx_head;
static volatile uint16_t g_rx_tail;
static volatile uint32_t g_rx_dropped;
static uint8_t g_rx_ring[1024U];
static uint8_t g_tx_ring[CDC_TX_RING_SIZE];
static volatile uint16_t g_tx_head;
static volatile uint16_t g_tx_tail;
static volatile uint16_t g_tx_inflight;
static volatile uint8_t g_bulk_inflight;

static uint8_t device_descriptor[] = {
    18U, USB_DESC_TYPE_DEVICE, 0x00U, 0x02U, 0x02U, 0x00U, 0x00U,
    USB_MAX_EP0_SIZE,
    (uint8_t)PORTENTA_USB_VID, (uint8_t)(PORTENTA_USB_VID >> 8U),
    (uint8_t)PORTENTA_USB_PID, (uint8_t)(PORTENTA_USB_PID >> 8U),
    0x00U, 0x01U, 1U, 2U, 3U, 1U
};

static uint8_t lang_descriptor[] = {4U, USB_DESC_TYPE_STRING, 0x09U, 0x04U};
static uint8_t manufacturer_descriptor[64];
static uint8_t product_descriptor[64];
static uint8_t serial_descriptor[64];
static uint8_t config_descriptor[64];
static uint8_t interface_descriptor[64];

static uint8_t *get_device(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    *length = sizeof(device_descriptor);
    return device_descriptor;
}

static uint8_t *get_lang(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    *length = sizeof(lang_descriptor);
    return lang_descriptor;
}

static uint8_t *get_manufacturer(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    USBD_GetString((uint8_t *)"Arduino", manufacturer_descriptor, length);
    return manufacturer_descriptor;
}

static uint8_t *get_product(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    USBD_GetString((uint8_t *)"Portenta H7 Native", product_descriptor, length);
    return product_descriptor;
}

static uint8_t *get_serial(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    uint8_t serial[25] = {0U};
    const uint32_t uid[3] = {
        *(volatile const uint32_t *)(UID_BASE + 0U),
        *(volatile const uint32_t *)(UID_BASE + 4U),
        *(volatile const uint32_t *)(UID_BASE + 8U)
    };
    static const char hex[] = "0123456789ABCDEF";
    for (uint32_t word = 0U; word < 3U; ++word) {
        for (uint32_t nibble = 0U; nibble < 8U; ++nibble) {
            serial[word * 8U + nibble] = (uint8_t)hex[(uid[word] >> ((7U - nibble) * 4U)) & 0x0FU];
        }
    }
    USBD_GetString(serial, serial_descriptor, length);
    return serial_descriptor;
}

static uint8_t *get_configuration(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    USBD_GetString((uint8_t *)"CDC Configuration", config_descriptor, length);
    return config_descriptor;
}

static uint8_t *get_interface(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    USBD_GetString((uint8_t *)"Native Console", interface_descriptor, length);
    return interface_descriptor;
}

static USBD_DescriptorsTypeDef descriptors = {
    get_device, get_lang, get_manufacturer, get_product, get_serial,
    get_configuration, get_interface
};

static int8_t cdc_init(void)
{
    return (USBD_CDC_SetRxBuffer(&g_usb, g_cdc_rx_buffer) == USBD_OK)
        ? (int8_t)USBD_OK
        : (int8_t)USBD_FAIL;
}
static int8_t cdc_deinit(void) { return (int8_t)USBD_OK; }
static int8_t cdc_receive(uint8_t *buffer, uint32_t *length)
{
    for (uint32_t i = 0U; i < *length; ++i) {
        const uint16_t next = (uint16_t)((g_rx_head + 1U) % sizeof(g_rx_ring));
        if (next == g_rx_tail) {
            ++g_rx_dropped;
        } else {
            g_rx_ring[g_rx_head] = buffer[i];
            g_rx_head = next;
        }
    }
    if ((USBD_CDC_SetRxBuffer(&g_usb, buffer) != USBD_OK) ||
        (USBD_CDC_ReceivePacket(&g_usb) != USBD_OK)) {
        return (int8_t)USBD_FAIL;
    }
    *length = 0U;
    return (int8_t)USBD_OK;
}

static int8_t cdc_transmit_complete(uint8_t *buffer, uint32_t *length, uint8_t epnum)
{
    (void)buffer;
    (void)length;
    if ((epnum & 0x7FU) == 1U) {
        g_bulk_inflight = 0U;
    }
    if (((epnum & 0x7FU) == 1U) && (g_tx_inflight != 0U)) {
        g_tx_tail = (uint16_t)((g_tx_tail + g_tx_inflight) & (CDC_TX_RING_SIZE - 1U));
        g_tx_inflight = 0U;
    }
    return (int8_t)USBD_OK;
}

static uint8_t g_line_coding[7] = {0x00U, 0xC2U, 0x01U, 0x00U, 0U, 0U, 8U};

static int8_t cdc_control(uint8_t command, uint8_t *buffer, uint16_t length)
{
    if ((command == CDC_GET_LINE_CODING) && (length >= 7U)) {
        memcpy(buffer, g_line_coding, sizeof(g_line_coding));
    } else if ((command == CDC_SET_LINE_CODING) && (length >= 7U)) {
        memcpy(g_line_coding, buffer, sizeof(g_line_coding));
        const uint32_t baud = (uint32_t)buffer[0] |
            ((uint32_t)buffer[1] << 8U) |
            ((uint32_t)buffer[2] << 16U) |
            ((uint32_t)buffer[3] << 24U);
        usb_reset_policy_request(&g_reset_policy, baud, HAL_GetTick());
    } else if ((command == CDC_SET_CONTROL_LINE_STATE) && (length == 0U)) {
        const USBD_SetupReqTypedef *request = (const USBD_SetupReqTypedef *)buffer;
        usb_reset_policy_set_dtr(&g_reset_policy,
                                 (request->wValue & 1U) != 0U ? 1U : 0U);
    }
    return (int8_t)USBD_OK;
}

static USBD_CDC_ItfTypeDef cdc_interface = {
    cdc_init, cdc_deinit, cdc_control, cdc_receive, cdc_transmit_complete
};

static uint8_t usb_phy_init(void)
{
    /* USB-C D+/D- run through the board's USB3320 ULPI PHY. Its RESETB
     * input is pulled low on the module unless PJ4 actively releases it. */
    __HAL_RCC_GPIOJ_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOJ, GPIO_PIN_4, GPIO_PIN_SET);
    GPIO_InitTypeDef reset_gpio = {0};
    reset_gpio.Pin = GPIO_PIN_4;
    reset_gpio.Mode = GPIO_MODE_OUTPUT_PP;
    reset_gpio.Pull = GPIO_NOPULL;
    reset_gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOJ, &reset_gpio);
    HAL_Delay(10U);

    __HAL_RCC_USB1_OTG_HS_CLK_ENABLE();
    __HAL_RCC_USB1_OTG_HS_ULPI_CLK_ENABLE();
    if (((RCC->AHB1ENR & (RCC_AHB1ENR_USB1OTGHSEN |
                          RCC_AHB1ENR_USB1OTGHSULPIEN)) ==
         (RCC_AHB1ENR_USB1OTGHSEN | RCC_AHB1ENR_USB1OTGHSULPIEN)) &&
        ((GPIOJ->ODR & GPIO_PIN_4) != 0U)) {
        return 1U;
    }
    return 0U;
}

void HAL_PCD_MspInit(PCD_HandleTypeDef *pcd)
{
    if (pcd->Instance != USB1_OTG_HS) {
        return;
    }
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOH_CLK_ENABLE();
    __HAL_RCC_GPIOI_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;

    gpio.Pin = GPIO_PIN_5 | GPIO_PIN_3;
    gpio.Alternate = GPIO_AF10_OTG1_HS;
    HAL_GPIO_Init(GPIOA, &gpio);

    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_5 | GPIO_PIN_10 |
               GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13;
    HAL_GPIO_Init(GPIOB, &gpio);

    gpio.Pin = GPIO_PIN_0;
    HAL_GPIO_Init(GPIOC, &gpio);

    gpio.Pin = GPIO_PIN_4;
    HAL_GPIO_Init(GPIOH, &gpio);

    gpio.Pin = GPIO_PIN_11;
    HAL_GPIO_Init(GPIOI, &gpio);

    HAL_NVIC_SetPriority(OTG_HS_IRQn, 5U, 0U);
    HAL_NVIC_EnableIRQ(OTG_HS_IRQn);
}

static USBD_StatusTypeDef status_from_hal(HAL_StatusTypeDef status)
{
    return (status == HAL_OK) ? USBD_OK : USBD_FAIL;
}

USBD_StatusTypeDef USBD_LL_Init(USBD_HandleTypeDef *device)
{
    if (usb_phy_init() == 0U) {
        g_usb_init_status = 1U;
        return USBD_FAIL;
    }
    memset(&g_pcd, 0, sizeof(g_pcd));
    g_pcd.Instance = USB1_OTG_HS;
    g_pcd.Init.dev_endpoints = 4U;
    g_pcd.Init.Host_channels = 0U;
    g_pcd.Init.speed = PCD_SPEED_HIGH;
    g_pcd.Init.dma_enable = DISABLE;
    g_pcd.Init.ep0_mps = EP_MPS_64;
    g_pcd.Init.phy_itface = PCD_PHY_ULPI;
    g_pcd.Init.Sof_enable = DISABLE;
    g_pcd.Init.low_power_enable = DISABLE;
    g_pcd.Init.lpm_enable = DISABLE;
    g_pcd.Init.battery_charging_enable = DISABLE;
    g_pcd.Init.vbus_sensing_enable = DISABLE;
    g_pcd.Init.use_dedicated_ep1 = DISABLE;
    device->pData = &g_pcd;
    g_pcd.pData = device;
    if (HAL_PCD_Init(&g_pcd) != HAL_OK) {
        g_usb_init_status = 2U;
        return USBD_FAIL;
    }
    /* The OTG-HS core has 4 KiB of shared FIFO RAM that must be partitioned
     * before endpoints can move data. EP0 enumeration works without it, but
     * the CDC bulk endpoint stays silent. Sizes are in 32-bit words (ST CDC
     * HS example): RX 512 B x2, EP0 IN 512 B, EP1 (CDC data) IN ~1.5 KiB. */
    (void)HAL_PCDEx_SetRxFiFo(&g_pcd, 0x200U);
    (void)HAL_PCDEx_SetTxFiFo(&g_pcd, 0U, 0x80U);
    (void)HAL_PCDEx_SetTxFiFo(&g_pcd, 1U, 0x174U);
    (void)HAL_PCDEx_SetTxFiFo(&g_pcd, 2U, 0x20U);
    g_pcd.Setup[0] = 0U;
    g_pcd.Setup[1] = 0U;
    g_pcd.Setup[2] = 0U;
    g_pcd.Setup[3] = 0U;
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_DeInit(USBD_HandleTypeDef *device)
{
    (void)device;
    return status_from_hal(HAL_PCD_DeInit(&g_pcd));
}

USBD_StatusTypeDef USBD_LL_Start(USBD_HandleTypeDef *device)
{
    (void)device;
    return status_from_hal(HAL_PCD_Start(&g_pcd));
}

USBD_StatusTypeDef USBD_LL_Stop(USBD_HandleTypeDef *device)
{
    (void)device;
    return status_from_hal(HAL_PCD_Stop(&g_pcd));
}

USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *device, uint8_t ep, uint8_t type, uint16_t size)
{
    (void)device;
    return status_from_hal(HAL_PCD_EP_Open(&g_pcd, ep, size, type));
}

USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *device, uint8_t ep)
{
    (void)device;
    return status_from_hal(HAL_PCD_EP_Close(&g_pcd, ep));
}

USBD_StatusTypeDef USBD_LL_FlushEP(USBD_HandleTypeDef *device, uint8_t ep)
{
    (void)device;
    return status_from_hal(HAL_PCD_EP_Flush(&g_pcd, ep));
}

USBD_StatusTypeDef USBD_LL_StallEP(USBD_HandleTypeDef *device, uint8_t ep)
{
    (void)device;
    return status_from_hal(HAL_PCD_EP_SetStall(&g_pcd, ep));
}

USBD_StatusTypeDef USBD_LL_ClearStallEP(USBD_HandleTypeDef *device, uint8_t ep)
{
    (void)device;
    return status_from_hal(HAL_PCD_EP_ClrStall(&g_pcd, ep));
}

USBD_StatusTypeDef USBD_LL_SetUSBAddress(USBD_HandleTypeDef *device, uint8_t address)
{
    (void)device;
    return status_from_hal(HAL_PCD_SetAddress(&g_pcd, address));
}

USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *device, uint8_t ep, uint8_t *buffer, uint32_t size)
{
    (void)device;
    return status_from_hal(HAL_PCD_EP_Transmit(&g_pcd, ep, buffer, size));
}

USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *device, uint8_t ep, uint8_t *buffer, uint32_t size)
{
    (void)device;
    return status_from_hal(HAL_PCD_EP_Receive(&g_pcd, ep, buffer, size));
}

uint8_t USBD_LL_IsStallEP(USBD_HandleTypeDef *device, uint8_t ep)
{
    (void)device;
    PCD_EPTypeDef *endpoint = ((ep & 0x80U) != 0U) ? &g_pcd.IN_ep[ep & 0x0FU] : &g_pcd.OUT_ep[ep & 0x0FU];
    return endpoint->is_stall;
}

uint32_t USBD_LL_GetRxDataSize(USBD_HandleTypeDef *device, uint8_t ep)
{
    (void)device;
    return HAL_PCD_EP_GetRxCount(&g_pcd, ep);
}

void USBD_LL_Delay(uint32_t delay_ms)
{
    HAL_Delay(delay_ms);
}

void OTG_HS_IRQHandler(void)
{
    HAL_PCD_IRQHandler(&g_pcd);
}

void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *pcd)
{
    (void)USBD_LL_SetupStage((USBD_HandleTypeDef *)pcd->pData, (uint8_t *)pcd->Setup);
}

void HAL_PCD_ResetCallback(PCD_HandleTypeDef *pcd)
{
    USBD_HandleTypeDef *device = (USBD_HandleTypeDef *)pcd->pData;
    const USBD_SpeedTypeDef speed =
        (pcd->Init.speed == PCD_SPEED_HIGH) ? USBD_SPEED_HIGH : USBD_SPEED_FULL;
    (void)USBD_LL_SetSpeed(device, speed);
    (void)USBD_LL_Reset(device);
    g_tx_head = 0U;
    g_tx_tail = 0U;
    g_tx_inflight = 0U;
}

void HAL_PCD_DataOutStageCallback(PCD_HandleTypeDef *pcd, uint8_t ep)
{
    (void)USBD_LL_DataOutStage((USBD_HandleTypeDef *)pcd->pData, ep, pcd->OUT_ep[ep].xfer_buff);
}

void HAL_PCD_DataInStageCallback(PCD_HandleTypeDef *pcd, uint8_t ep)
{
    (void)USBD_LL_DataInStage((USBD_HandleTypeDef *)pcd->pData, ep, pcd->IN_ep[ep].xfer_buff);
}

void HAL_PCD_SOFCallback(PCD_HandleTypeDef *pcd)
{
    (void)USBD_LL_SOF((USBD_HandleTypeDef *)pcd->pData);
}

void HAL_PCD_ConnectCallback(PCD_HandleTypeDef *pcd)
{
    (void)USBD_LL_DevConnected((USBD_HandleTypeDef *)pcd->pData);
}

void HAL_PCD_DisconnectCallback(PCD_HandleTypeDef *pcd)
{
    (void)USBD_LL_DevDisconnected((USBD_HandleTypeDef *)pcd->pData);
}

void HAL_PCD_SuspendCallback(PCD_HandleTypeDef *pcd)
{
    (void)USBD_LL_Suspend((USBD_HandleTypeDef *)pcd->pData);
}

void HAL_PCD_ResumeCallback(PCD_HandleTypeDef *pcd)
{
    (void)USBD_LL_Resume((USBD_HandleTypeDef *)pcd->pData);
}

uint8_t PortentaUsbCdc_Init(void)
{
    g_usb_init_status = 0U;
    SystemCoreClockUpdate();
    (void)HAL_Init();
    __enable_irq();
    memset(&g_usb, 0, sizeof(g_usb));
    if (USBD_Init(&g_usb, &descriptors, 0U) != USBD_OK) {
        if (g_usb_init_status == 0U) {
            g_usb_init_status = 3U;
        }
        return g_usb_init_status;
    }
    if (USBD_RegisterClass(&g_usb, USBD_CDC_CLASS) != USBD_OK) {
        g_usb_init_status = 4U;
        return g_usb_init_status;
    }
    if (USBD_CDC_RegisterInterface(&g_usb, &cdc_interface) != USBD_OK) {
        g_usb_init_status = 5U;
        return g_usb_init_status;
    }
    if (USBD_Start(&g_usb) != USBD_OK) {
        g_usb_init_status = 6U;
        return g_usb_init_status;
    }
    g_usb_init_status = 7U;
    return g_usb_init_status;
}

void PortentaUsbCdc_Poll(void)
{
    if (usb_reset_policy_should_reset(&g_reset_policy, HAL_GetTick()) != 0U) {
        __disable_irq();
        HAL_PWR_EnableBkUpAccess();
        RTC->BKP0R = 0xDF59U;
        __DSB();
        NVIC_SystemReset();
    }

    if ((PortentaUsbCdc_GetStatus() == 8U) && (g_tx_inflight == 0U) &&
        (g_tx_head != g_tx_tail)) {
        USBD_CDC_HandleTypeDef *cdc =
            (USBD_CDC_HandleTypeDef *)g_usb.pClassDataCmsit[g_usb.classId];
        if ((cdc != NULL) && (cdc->TxState == 0U)) {
            uint16_t count = (uint16_t)((g_tx_head - g_tx_tail) & (CDC_TX_RING_SIZE - 1U));
            const uint16_t contiguous = (uint16_t)(CDC_TX_RING_SIZE - g_tx_tail);
            if (count > contiguous) {
                count = contiguous;
            }
            if (count > sizeof(g_cdc_tx_buffer)) {
                count = sizeof(g_cdc_tx_buffer);
            }
            for (uint16_t i = 0U; i < count; ++i) {
                g_cdc_tx_buffer[i] = g_tx_ring[g_tx_tail + i];
            }
            if (USBD_CDC_SetTxBuffer(&g_usb, g_cdc_tx_buffer, count) == USBD_OK) {
                g_tx_inflight = count;
                __DMB();
                if (USBD_CDC_TransmitPacket(&g_usb) != USBD_OK) {
                    g_tx_inflight = 0U;
                }
            }
        }
    }
}

uint8_t PortentaUsbCdc_GetStatus(void)
{
    if ((g_usb_init_status == 7U) && (g_usb.dev_state == USBD_STATE_CONFIGURED)) {
        return 8U;
    }
    return g_usb_init_status;
}

uint8_t PortentaUsbCdc_ReadByte(uint8_t *byte)
{
    if ((byte == NULL) || (g_rx_tail == g_rx_head)) {
        return 0U;
    }
    *byte = g_rx_ring[g_rx_tail];
    g_rx_tail = (uint16_t)((g_rx_tail + 1U) % sizeof(g_rx_ring));
    return 1U;
}

uint8_t PortentaUsbCdc_Write(const uint8_t *bytes, uint32_t length)
{
    if ((bytes == NULL) || (g_usb_init_status != 7U)) {
        return 0U;
    }
    for (uint32_t i = 0U; i < length; ++i) {
        const uint16_t next = (uint16_t)((g_tx_head + 1U) & (CDC_TX_RING_SIZE - 1U));
        if (next == g_tx_tail) {
            return 0U;
        }
        g_tx_ring[g_tx_head] = bytes[i];
        __DMB();
        g_tx_head = next;
    }
    return 1U;
}

uint8_t PortentaUsbCdc_WriteBlocking(const uint8_t *bytes, uint32_t length,
                                     uint32_t timeout_ms)
{
    const uint32_t start = HAL_GetTick();
    /* Drain queued console text first so the byte order on the wire holds. */
    while ((g_tx_head != g_tx_tail) || (g_tx_inflight != 0U)) {
        if (PortentaUsbCdc_GetStatus() != 8U) return 0U;
        PortentaUsbCdc_Poll();
        if ((uint32_t)(HAL_GetTick() - start) > timeout_ms) return 0U;
    }
    while (length != 0U) {
        /* Large transfers let the HS core stream back-to-back 512 B packets
         * straight from the caller's buffer (zero copy). */
        const uint32_t chunk = (length > 16384U) ? 16384U : length;
        USBD_CDC_HandleTypeDef *cdc =
            (USBD_CDC_HandleTypeDef *)g_usb.pClassDataCmsit[g_usb.classId];
        if ((PortentaUsbCdc_GetStatus() != 8U) || (cdc == NULL)) return 0U;
        g_bulk_inflight = 1U;
        if ((USBD_CDC_SetTxBuffer(&g_usb, (uint8_t *)bytes, chunk) != USBD_OK) ||
            (USBD_CDC_TransmitPacket(&g_usb) != USBD_OK)) {
            g_bulk_inflight = 0U;
            return 0U;
        }
        while ((g_bulk_inflight != 0U) || (cdc->TxState != 0U)) {
            /* Host closed the port (DTR dropped): stop at once instead of
             * blocking the whole super-loop for the timeout (measured 2 s
             * loop stall before this check). */
            /* Any byte from the host is a stop request in stream mode. */
            if ((g_reset_policy.dtr_asserted == 0U) || (g_rx_head != g_rx_tail) ||
                ((uint32_t)(HAL_GetTick() - start) > timeout_ms)) {
                (void)USBD_LL_FlushEP(&g_usb, CDC_IN_EP);
                cdc->TxState = 0U;
                g_bulk_inflight = 0U;
                return 0U;
            }
        }
        bytes += chunk;
        length -= chunk;
    }
    return 1U;
}
