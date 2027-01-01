#include "capstone_wire.h"

static void write_le16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8U);
}

static void write_le32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8U);
    bytes[2] = (uint8_t)(value >> 16U);
    bytes[3] = (uint8_t)(value >> 24U);
}

static uint16_t read_le16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8U));
}

static uint32_t read_le32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8U) |
           ((uint32_t)bytes[2] << 16U) |
           ((uint32_t)bytes[3] << 24U);
}

static uint32_t crc32_ieee(const uint8_t *data, size_t length)
{
    uint32_t crc = UINT32_MAX;
    for (size_t index = 0U; index < length; ++index) {
        crc ^= data[index];
        for (uint32_t bit = 0U; bit < 8U; ++bit) {
            const uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1U) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

CapstoneWireStatus capstone_wire_encode(uint8_t message_type,
                                        uint32_t sequence,
                                        const uint8_t *payload,
                                        uint16_t payload_length,
                                        uint8_t *output,
                                        size_t output_capacity,
                                        size_t *written_length)
{
    if (written_length == 0) {
        return CAPSTONE_WIRE_ERROR_ARGUMENT;
    }
    *written_length = 0U;
    if ((output == 0) || ((payload_length != 0U) && (payload == 0)) ||
        (message_type == 0U)) {
        return CAPSTONE_WIRE_ERROR_ARGUMENT;
    }
    if (payload_length > CAPSTONE_WIRE_MAX_PAYLOAD) {
        return CAPSTONE_WIRE_ERROR_LENGTH;
    }
    const size_t frame_length = CAPSTONE_WIRE_HEADER_SIZE + payload_length +
                                CAPSTONE_WIRE_TRAILER_SIZE;
    if (output_capacity < frame_length) {
        return CAPSTONE_WIRE_ERROR_CAPACITY;
    }

    output[0] = (uint8_t)'C';
    output[1] = (uint8_t)'P';
    output[2] = (uint8_t)'H';
    output[3] = (uint8_t)'7';
    output[4] = CAPSTONE_WIRE_VERSION;
    output[5] = message_type;
    write_le16(&output[6], payload_length);
    write_le32(&output[8], sequence);
    for (uint16_t index = 0U; index < payload_length; ++index) {
        output[CAPSTONE_WIRE_HEADER_SIZE + index] = payload[index];
    }
    const uint32_t crc = crc32_ieee(output, CAPSTONE_WIRE_HEADER_SIZE + payload_length);
    write_le32(&output[CAPSTONE_WIRE_HEADER_SIZE + payload_length], crc);
    *written_length = frame_length;
    return CAPSTONE_WIRE_OK;
}

CapstoneWireStatus capstone_wire_decode(const uint8_t *frame,
                                        size_t frame_length,
                                        CapstoneWireView *view)
{
    if (view == 0) {
        return CAPSTONE_WIRE_ERROR_ARGUMENT;
    }
    *view = (CapstoneWireView){0};
    if (frame == 0) {
        return CAPSTONE_WIRE_ERROR_ARGUMENT;
    }
    if (frame_length < (CAPSTONE_WIRE_HEADER_SIZE + CAPSTONE_WIRE_TRAILER_SIZE)) {
        return CAPSTONE_WIRE_ERROR_LENGTH;
    }
    if ((frame[0] != (uint8_t)'C') || (frame[1] != (uint8_t)'P') ||
        (frame[2] != (uint8_t)'H') || (frame[3] != (uint8_t)'7')) {
        return CAPSTONE_WIRE_ERROR_FORMAT;
    }
    if (frame[4] != CAPSTONE_WIRE_VERSION) {
        return CAPSTONE_WIRE_ERROR_VERSION;
    }
    if (frame[5] == 0U) {
        return CAPSTONE_WIRE_ERROR_FORMAT;
    }
    const uint16_t payload_length = read_le16(&frame[6]);
    if (payload_length > CAPSTONE_WIRE_MAX_PAYLOAD) {
        return CAPSTONE_WIRE_ERROR_LENGTH;
    }
    const size_t expected_length = CAPSTONE_WIRE_HEADER_SIZE + payload_length +
                                   CAPSTONE_WIRE_TRAILER_SIZE;
    if (frame_length != expected_length) {
        return CAPSTONE_WIRE_ERROR_LENGTH;
    }
    const uint32_t expected_crc = read_le32(&frame[CAPSTONE_WIRE_HEADER_SIZE + payload_length]);
    if (crc32_ieee(frame, CAPSTONE_WIRE_HEADER_SIZE + payload_length) != expected_crc) {
        return CAPSTONE_WIRE_ERROR_CHECKSUM;
    }

    view->message_type = frame[5];
    view->sequence = read_le32(&frame[8]);
    view->payload = &frame[CAPSTONE_WIRE_HEADER_SIZE];
    view->payload_length = payload_length;
    return CAPSTONE_WIRE_OK;
}
