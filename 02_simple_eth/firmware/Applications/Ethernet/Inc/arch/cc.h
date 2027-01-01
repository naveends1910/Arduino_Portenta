#ifndef PORTENTA_LWIP_ARCH_CC_H
#define PORTENTA_LWIP_ARCH_CC_H

#include <stdint.h>
#include <stddef.h>
#include <limits.h>

#define BYTE_ORDER LITTLE_ENDIAN
#define LWIP_PLATFORM_DIAG(message) ((void)0)
#define LWIP_PLATFORM_ASSERT(message) do { (void)(message); for (;;) { } } while (0)
#define PACK_STRUCT_BEGIN
#define PACK_STRUCT_STRUCT __attribute__((packed))
#define PACK_STRUCT_END
#define PACK_STRUCT_FIELD(x) x
#define LWIP_RAND() ((uint32_t)0x74706E74U)

typedef uint8_t u8_t;
typedef int8_t s8_t;
typedef uint16_t u16_t;
typedef int16_t s16_t;
typedef uint32_t u32_t;
typedef int32_t s32_t;
typedef uintptr_t mem_ptr_t;
typedef uint32_t sys_prot_t;

#endif
