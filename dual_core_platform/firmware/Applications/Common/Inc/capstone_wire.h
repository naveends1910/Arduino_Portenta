#ifndef CAPSTONE_WIRE_H
#define CAPSTONE_WIRE_H

#include <stddef.h>
#include <stdint.h>

#define CAPSTONE_WIRE_HEADER_SIZE 12U
#define CAPSTONE_WIRE_TRAILER_SIZE 4U
#define CAPSTONE_WIRE_MAX_PAYLOAD 4096U
#define CAPSTONE_WIRE_MAX_FRAME \
    (CAPSTONE_WIRE_HEADER_SIZE + CAPSTONE_WIRE_MAX_PAYLOAD + CAPSTONE_WIRE_TRAILER_SIZE)
#define CAPSTONE_WIRE_VERSION 1U

typedef enum {
    CAPSTONE_WIRE_OK = 0,
    CAPSTONE_WIRE_ERROR_ARGUMENT = -1,
    CAPSTONE_WIRE_ERROR_LENGTH = -2,
    CAPSTONE_WIRE_ERROR_FORMAT = -3,
    CAPSTONE_WIRE_ERROR_VERSION = -4,
    CAPSTONE_WIRE_ERROR_CHECKSUM = -5,
    CAPSTONE_WIRE_ERROR_CAPACITY = -6
} CapstoneWireStatus;

typedef struct {
    uint8_t message_type;
    uint32_t sequence;
    const uint8_t *payload;
    uint16_t payload_length;
} CapstoneWireView;

/* Explicit byte encoding; payload and output storage must not overlap. */
CapstoneWireStatus capstone_wire_encode(uint8_t message_type,
                                        uint32_t sequence,
                                        const uint8_t *payload,
                                        uint16_t payload_length,
                                        uint8_t *output,
                                        size_t output_capacity,
                                        size_t *written_length);

/* View payload points into the caller-owned input frame. */
CapstoneWireStatus capstone_wire_decode(const uint8_t *frame,
                                        size_t frame_length,
                                        CapstoneWireView *view);

#endif
