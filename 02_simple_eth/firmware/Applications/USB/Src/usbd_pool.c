#include "usbd_conf.h"

#include <stddef.h>

#define USBD_POOL_BYTES 4096U

static _Alignas(8) uint8_t g_usbd_pool[USBD_POOL_BYTES];
static uint32_t g_usbd_pool_used;

void *USBD_static_malloc(uint32_t size)
{
    /* Only the CDC class handle is allocated; the stack frees it on every
     * de-configure, so one reusable slot avoids exhausting the pool on
     * repeated host SET_CONFIGURATION / re-enumeration. */
    if (size > USBD_POOL_BYTES) {
        return NULL;
    }
    g_usbd_pool_used = size;
    return g_usbd_pool;
}

void USBD_static_free(void *pointer)
{
    if (pointer == g_usbd_pool) {
        g_usbd_pool_used = 0U;
    }
}
