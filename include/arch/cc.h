#ifndef RW007_LWIP_ARCH_CC_H
#define RW007_LWIP_ARCH_CC_H

#include "usart1_log.h"
#include <stdint.h>

void LwipPlatformAssert(const char *message, const char *file, int line);
uint32_t LwipPlatformRandom32(void);

#define LWIP_RAND() ((u32_t)LwipPlatformRandom32())
#define LWIP_PLATFORM_DIAG(args) do { USART1_Log args; } while (0)
#define LWIP_PLATFORM_ASSERT(message) \
    do { \
        LwipPlatformAssert((message), __FILE__, __LINE__); \
        for (;;) { } \
    } while (0)

#endif
