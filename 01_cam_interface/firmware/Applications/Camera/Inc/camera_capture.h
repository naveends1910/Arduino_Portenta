#ifndef PORTENTA_CAMERA_CAPTURE_H
#define PORTENTA_CAMERA_CAPTURE_H

#include <stdint.h>

typedef enum {
    PORTENTA_CAMERA_OK = 0,
    PORTENTA_CAMERA_I2C_ERROR,
    PORTENTA_CAMERA_SENSOR_ID,
    PORTENTA_CAMERA_CONFIG_ERROR,
    PORTENTA_CAMERA_CAPTURE_TIMEOUT,
    PORTENTA_CAMERA_CAPTURE_ERROR,
    PORTENTA_CAMERA_BUSY
} portenta_camera_result_t;

#define PORTENTA_CAMERA_WIDTH  320U
#define PORTENTA_CAMERA_HEIGHT 240U
#define PORTENTA_CAMERA_BYTES  (PORTENTA_CAMERA_WIDTH * PORTENTA_CAMERA_HEIGHT)

 

portenta_camera_result_t PortentaCamera_Init(void);
portenta_camera_result_t PortentaCamera_Capture(uint8_t *frame,
                                                uint32_t frame_bytes,
                                                uint32_t timeout_ms);
 
portenta_camera_result_t PortentaCamera_StartCapture(uint8_t *frame, uint32_t frame_bytes);
portenta_camera_result_t PortentaCamera_PollCapture(void);
void PortentaCamera_AbortCapture(void);
uint16_t PortentaCamera_GetSensorId(void);
uint32_t PortentaCamera_GetFrameCount(void);
portenta_camera_result_t PortentaCamera_CaptureQvga(uint8_t *frame,
                                                    uint32_t frame_bytes,
                                                    uint32_t timeout_ms);

#endif
