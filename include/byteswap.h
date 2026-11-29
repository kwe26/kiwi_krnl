#ifndef _BYTESWAP_H
#define _BYTESWAP_H
#include <stdint.h>
static inline uint16_t bswap_16(uint16_t x) { return (uint16_t)(x << 8 | x >> 8); }
static inline uint32_t bswap_32(uint32_t x)
{
    return x >> 24 | (x >> 8 & 0xff00) | (x << 8 & 0xff0000) | x << 24;
}
static inline uint64_t bswap_64(uint64_t x)
{
    return (uint64_t)bswap_32((uint32_t)x) << 32 | bswap_32((uint32_t)(x >> 32));
}
#endif
