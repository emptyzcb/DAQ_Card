#include <assert.h>
#include <string.h>
#include "network_record.h"

int main(void)
{
    NetworkRecord old = {0}, next = {0}, torn;
    unsigned cut;
    const unsigned char ip[] = {192,168,1,10}, mask[] = {255,255,255,0}, gw[] = {192,168,1,1};
    memcpy(old.ip, ip, 4); memcpy(old.mask, mask, 4); memcpy(old.gateway, gw, 4);
    old.port = 5000; network_record_seal(&old, 1);
    assert(network_record_valid(&old));
    next = old; next.ip[3] = 20; network_record_seal(&next, 2);
    assert(network_record_select(&old, &next) == 2);
    torn = next; torn.checksum ^= 1;
    assert(!network_record_valid(&torn));
    assert(network_record_select(&old, &torn) == 1);
    /* Model every interrupted prefix of the new record: the previous one survives. */
    for (cut = 0; cut < sizeof(next); ++cut) {
        memset(&torn, 0xff, sizeof(torn));
        memcpy(&torn, &next, cut);
        assert(network_record_select(&old, &torn) == 1);
    }
    memset(&torn, 0xff, sizeof(torn));
    assert(network_record_select(&old, &torn) == 1);
    assert(network_record_select(&torn, &torn) == 0);
    next.ip[3] = 255; network_record_seal(&next, 3);
    assert(!network_record_valid(&next));
    next = old; next.mask[1] = 0; network_record_seal(&next, 3);
    assert(!network_record_valid(&next));
    next = old; next.port = 0; network_record_seal(&next, 3);
    assert(!network_record_valid(&next));
    next = old; next.port = 39590; network_record_seal(&next, 3);
    assert(!network_record_valid(&next));
    next = old; next.gateway[2] = 2; network_record_seal(&next, 3);
    assert(!network_record_valid(&next));
    return 0;
}
