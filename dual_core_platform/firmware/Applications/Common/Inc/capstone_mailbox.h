#ifndef CAPSTONE_MAILBOX_H
#define CAPSTONE_MAILBOX_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include "capstone_wire.h"

#define CAPSTONE_MAILBOX_SLOT_COUNT 4U
#define CAPSTONE_MAILBOX_USABLE_SLOTS (CAPSTONE_MAILBOX_SLOT_COUNT - 1U)
#define CAPSTONE_MAILBOX_SLOT_BYTES \
    ((CAPSTONE_WIRE_MAX_FRAME + 31U) & ~(size_t)31U)
#define CAPSTONE_MAILBOX_MAGIC 0x37424D43UL
#define CAPSTONE_MAILBOX_VERSION 1U

typedef enum {
    CAPSTONE_MAILBOX_OK = 0,
    CAPSTONE_MAILBOX_EMPTY = 1,
    CAPSTONE_MAILBOX_FULL = 2,
    CAPSTONE_MAILBOX_ERROR_ARGUMENT = -1,
    CAPSTONE_MAILBOX_ERROR_FRAME = -2,
    CAPSTONE_MAILBOX_ERROR_CAPACITY = -3,
    CAPSTONE_MAILBOX_ERROR_STATE = -4,
    CAPSTONE_MAILBOX_ERROR_NOT_READY = -5
} CapstoneMailboxStatus;

/*
 * One producer and one consumer per queue. The producer owns head and the
 * consumer owns tail. Slot storage is 32-byte aligned and padded. Place both
 * queues in shared SRAM4 configured non-cacheable on both cores (or provide
 * equivalent cache maintenance) before using this across the M7/M4 boundary.
 */
typedef struct {
    _Alignas(32) _Atomic uint32_t head;
    _Atomic uint32_t tail;
    _Alignas(32) uint8_t slots[CAPSTONE_MAILBOX_SLOT_COUNT]
                             [CAPSTONE_MAILBOX_SLOT_BYTES];
} CapstoneSpscQueue;

typedef struct {
    _Alignas(32) _Atomic uint32_t magic;
    _Atomic uint32_t version;
    CapstoneSpscQueue m7_to_m4;
    CapstoneSpscQueue m4_to_m7;
} CapstoneSharedMailbox;

/* Call exactly once from the owning/primary core before releasing its peer. */
void capstone_mailbox_init(CapstoneSharedMailbox *mailbox);
uint8_t capstone_mailbox_is_ready(const CapstoneSharedMailbox *mailbox);

/* Nonblocking single-producer/single-consumer framed message operations. */
CapstoneMailboxStatus capstone_mailbox_send(CapstoneSpscQueue *queue,
                                            uint8_t message_type,
                                            uint32_t sequence,
                                            const uint8_t *payload,
                                            uint16_t payload_length);

/*
 * Receive copies data out before releasing the slot. If payload_capacity is
 * too small, the message remains queued and *payload_length reports the need.
 * A malformed frame is consumed and reported so it cannot block the queue.
 */
CapstoneMailboxStatus capstone_mailbox_receive(CapstoneSpscQueue *queue,
                                               uint8_t *message_type,
                                               uint32_t *sequence,
                                               uint8_t *payload,
                                               size_t payload_capacity,
                                               uint16_t *payload_length);

#endif
