#include "capstone_mailbox.h"

_Static_assert(sizeof(CapstoneSharedMailbox) <= (64U * 1024U),
               "Shared mailbox must fit in STM32H747 SRAM4");

static uint32_t next_index(uint32_t index)
{
    ++index;
    return index == CAPSTONE_MAILBOX_SLOT_COUNT ? 0U : index;
}

void capstone_mailbox_init(CapstoneSharedMailbox *mailbox)
{
    if (mailbox == 0) {
        return;
    }

    atomic_init(&mailbox->magic, 0U);
    atomic_init(&mailbox->version, CAPSTONE_MAILBOX_VERSION);
    atomic_init(&mailbox->m7_to_m4.head, 0U);
    atomic_init(&mailbox->m7_to_m4.tail, 0U);
    atomic_init(&mailbox->m4_to_m7.head, 0U);
    atomic_init(&mailbox->m4_to_m7.tail, 0U);
    atomic_store_explicit(&mailbox->magic, CAPSTONE_MAILBOX_MAGIC,
                          memory_order_release);
}

uint8_t capstone_mailbox_is_ready(const CapstoneSharedMailbox *mailbox)
{
    if (mailbox == 0) {
        return 0U;
    }
    const uint32_t magic = atomic_load_explicit(&mailbox->magic, memory_order_acquire);
    const uint32_t version = atomic_load_explicit(&mailbox->version, memory_order_relaxed);
    return (magic == CAPSTONE_MAILBOX_MAGIC) &&
           (version == CAPSTONE_MAILBOX_VERSION) ? 1U : 0U;
}

CapstoneMailboxStatus capstone_mailbox_send(CapstoneSpscQueue *queue,
                                            uint8_t message_type,
                                            uint32_t sequence,
                                            const uint8_t *payload,
                                            uint16_t payload_length)
{
    if ((queue == 0) || ((payload_length != 0U) && (payload == 0))) {
        return CAPSTONE_MAILBOX_ERROR_ARGUMENT;
    }

    const uint32_t head = atomic_load_explicit(&queue->head, memory_order_relaxed);
    const uint32_t tail = atomic_load_explicit(&queue->tail, memory_order_acquire);
    if ((head >= CAPSTONE_MAILBOX_SLOT_COUNT) ||
        (tail >= CAPSTONE_MAILBOX_SLOT_COUNT)) {
        return CAPSTONE_MAILBOX_ERROR_STATE;
    }
    const uint32_t next = next_index(head);
    if (next == tail) {
        return CAPSTONE_MAILBOX_FULL;
    }

    size_t written_length = 0U;
    const CapstoneWireStatus wire_status =
        capstone_wire_encode(message_type, sequence, payload, payload_length,
                             queue->slots[head], CAPSTONE_WIRE_MAX_FRAME,
                             &written_length);
    if (wire_status != CAPSTONE_WIRE_OK) {
        if ((wire_status == CAPSTONE_WIRE_ERROR_CAPACITY) ||
            (wire_status == CAPSTONE_WIRE_ERROR_LENGTH)) {
            return CAPSTONE_MAILBOX_ERROR_CAPACITY;
        }
        return CAPSTONE_MAILBOX_ERROR_ARGUMENT;
    }

    atomic_store_explicit(&queue->head, next, memory_order_release);
    return CAPSTONE_MAILBOX_OK;
}

static uint16_t frame_payload_length(const uint8_t *frame)
{
    return (uint16_t)((uint16_t)frame[6] | ((uint16_t)frame[7] << 8U));
}

CapstoneMailboxStatus capstone_mailbox_receive(CapstoneSpscQueue *queue,
                                               uint8_t *message_type,
                                               uint32_t *sequence,
                                               uint8_t *payload,
                                               size_t payload_capacity,
                                               uint16_t *payload_length)
{
    if ((queue == 0) || (message_type == 0) || (sequence == 0) ||
        (payload_length == 0) || ((payload_capacity != 0U) && (payload == 0))) {
        return CAPSTONE_MAILBOX_ERROR_ARGUMENT;
    }
    *message_type = 0U;
    *sequence = 0U;
    *payload_length = 0U;

    const uint32_t tail = atomic_load_explicit(&queue->tail, memory_order_relaxed);
    const uint32_t head = atomic_load_explicit(&queue->head, memory_order_acquire);
    if ((head >= CAPSTONE_MAILBOX_SLOT_COUNT) ||
        (tail >= CAPSTONE_MAILBOX_SLOT_COUNT)) {
        return CAPSTONE_MAILBOX_ERROR_STATE;
    }
    if (tail == head) {
        return CAPSTONE_MAILBOX_EMPTY;
    }

    const uint8_t *const frame = queue->slots[tail];
    const uint16_t frame_payload = frame_payload_length(frame);
    if (frame_payload > CAPSTONE_WIRE_MAX_PAYLOAD) {
        atomic_store_explicit(&queue->tail, next_index(tail), memory_order_release);
        return CAPSTONE_MAILBOX_ERROR_FRAME;
    }
    const size_t frame_length = CAPSTONE_WIRE_HEADER_SIZE + (size_t)frame_payload +
                                CAPSTONE_WIRE_TRAILER_SIZE;
    CapstoneWireView view;
    if (capstone_wire_decode(frame, frame_length, &view) != CAPSTONE_WIRE_OK) {
        atomic_store_explicit(&queue->tail, next_index(tail), memory_order_release);
        return CAPSTONE_MAILBOX_ERROR_FRAME;
    }
    *payload_length = view.payload_length;
    if ((payload_capacity < view.payload_length) ||
        ((view.payload_length != 0U) && (payload == 0))) {
        return CAPSTONE_MAILBOX_ERROR_CAPACITY;
    }
    for (uint16_t index = 0U; index < view.payload_length; ++index) {
        payload[index] = view.payload[index];
    }
    *message_type = view.message_type;
    *sequence = view.sequence;
    atomic_store_explicit(&queue->tail, next_index(tail), memory_order_release);
    return CAPSTONE_MAILBOX_OK;
}
