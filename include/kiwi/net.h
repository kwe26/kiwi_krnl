/* Kiwi network driver ABI: raw Ethernet frames on /dev/net0. */
#ifndef _KIWI_NET_H
#define _KIWI_NET_H

#include <stdint.h>

#define KIWI_NET_MTU 1500
#define KIWI_NET_FRAME_MAX 1514

#define NET_GET_INFO   0x4E00   /* struct kiwi_net_info * */
#define NET_GET_STATS  0x4E01   /* struct kiwi_net_stats * */
#define NET_SET_MAC    0x4E02   /* struct kiwi_mac * */
#define NET_FLUSH      0x4E03   /* discard received frames */
#define NET_LINK_UP    0x4E04   /* returns 1 if link is up */

struct kiwi_mac { uint8_t byte[6]; };

struct kiwi_net_info {
    uint32_t version;
    uint32_t vendor_id, device_id;
    uint32_t link_up;
    uint32_t mtu;
    uint32_t frame_max;
    uint32_t rx_ring, tx_ring;
    uint32_t hardware;                 /* 1 = e1000 PCI, 0 = no NIC */
    uint32_t mac_valid;
    struct kiwi_mac mac;
    char     driver[32];
};

struct kiwi_net_stats {
    uint32_t rx_frames, tx_frames;
    uint32_t rx_bytes, tx_bytes;
    uint32_t rx_dropped, tx_dropped;
    uint32_t link_changes;
};

#endif
