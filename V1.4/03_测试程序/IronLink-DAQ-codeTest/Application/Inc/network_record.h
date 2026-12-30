#ifndef NETWORK_RECORD_H
#define NETWORK_RECORD_H
#include <stdint.h>

#define NETWORK_RECORD_MAGIC 0x4e455432UL
typedef struct {
    uint32_t magic, generation;
    uint8_t ip[4], mask[4], gateway[4];
    uint16_t port, reserved;
    uint32_t checksum, marker;
} NetworkRecord;
typedef char network_record_size_check[sizeof(NetworkRecord) == 32 ? 1 : -1];

static uint32_t network_u32(const uint8_t *p)
{ return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3]; }
static uint32_t network_record_checksum(const NetworkRecord *r)
{
    const uint8_t *p = (const uint8_t *)r; uint32_t h = 2166136261UL; unsigned i;
    for (i=0; i<24; ++i) h = (h ^ p[i]) * 16777619UL;
    return h;
}
static void network_record_seal(NetworkRecord *r, uint32_t generation)
{
    r->magic = NETWORK_RECORD_MAGIC; r->generation = generation; r->reserved = 0;
    r->marker = ~NETWORK_RECORD_MAGIC; r->checksum = network_record_checksum(r);
}
static int network_record_valid(const NetworkRecord *r)
{
    uint32_t ip = network_u32(r->ip), mask = network_u32(r->mask), gw = network_u32(r->gateway);
    uint32_t host = ip & ~mask;
    if (r->magic != NETWORK_RECORD_MAGIC || r->marker != ~NETWORK_RECORD_MAGIC ||
        r->checksum != network_record_checksum(r) || r->port == 0 ||
        r->port == 39590 || r->port == 39591 || r->ip[0] == 0 ||
        r->ip[0] == 127 || r->ip[0] >= 224 || mask == 0 || mask == 0xffffffffUL ||
        ((~mask & (~mask + 1U)) != 0) || host == 0 || host == ~mask) return 0;
    if (gw != 0 && ((gw & mask) != (ip & mask) || (gw & ~mask) == 0 ||
                    (gw & ~mask) == ~mask || gw == ip)) return 0;
    return 1;
}
/* 0: none, 1: A, 2: B; modular generation comparison handles wraparound. */
static int network_record_select(const NetworkRecord *a, const NetworkRecord *b)
{
    int av = network_record_valid(a), bv = network_record_valid(b);
    if (av && bv) return (int32_t)(b->generation - a->generation) > 0 ? 2 : 1;
    return av ? 1 : (bv ? 2 : 0);
}
#endif
