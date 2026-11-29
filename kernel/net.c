/* Minimal e1000 PCI network driver: raw Ethernet frames over /dev/net0.
 *
 * This is a hardware driver, not a claim of full IP/TCP compatibility.
 * Kiwi has no in-kernel socket layer; user space receives/sends raw
 * Ethernet frames.  QEMU e1000 is supported; no NIC is a clean no-op.
 */
#include "kernel.h"
#include <kiwi/net.h>

#define RX_RING 32
#define TX_RING 32
#define BUF_SIZE 2048

#define E1000_CTRL       0x0000
#define E1000_STATUS     0x0008
#define E1000_ICR        0x00C0
#define E1000_IMC        0x00D8
#define E1000_RCTL       0x0100
#define E1000_TCTL       0x0400
#define E1000_TIPG       0x0410
#define E1000_RDBAL      0x2800
#define E1000_RDBAH      0x2804
#define E1000_RDLEN      0x2808
#define E1000_RDH        0x2810
#define E1000_RDT        0x2818
#define E1000_TDBAL      0x3800
#define E1000_TDBAH      0x3804
#define E1000_TDLEN      0x3808
#define E1000_TDH        0x3810
#define E1000_TDT        0x3818
#define E1000_RAL        0x5400
#define E1000_RAH        0x5404

#define E1000_CTRL_RST   0x04000000u
#define E1000_RCTL_EN    0x00000002u
#define E1000_RCTL_UPE   0x00000008u
#define E1000_RCTL_MPE   0x00000010u
#define E1000_RCTL_BAM   0x00008000u
#define E1000_RCTL_SECRC 0x04000000u
#define E1000_TCTL_EN    0x00000002u
#define E1000_TCTL_PSP   0x00000008u
#define E1000_RXDD       0x01
#define E1000_TXDD       0x01
#define E1000_TXEOP      0x01
#define E1000_TXIFCS     0x02
#define E1000_TXRS       0x08

struct e1000_rx_desc {
    uint64_t addr; uint16_t length, checksum; uint8_t status, errors; uint16_t special;
} __attribute__((packed));
struct e1000_tx_desc {
    uint64_t addr; uint16_t length; uint8_t cso, cmd, status, css; uint16_t special;
} __attribute__((packed));

static volatile uint32_t *e1000_mmio;
static int net_present;
static uint32_t net_mmio_phys;
static uint32_t rx_head, tx_tail;
static struct e1000_rx_desc rx_desc[RX_RING] __attribute__((aligned(16)));
static struct e1000_tx_desc tx_desc[TX_RING] __attribute__((aligned(16)));
static uint8_t rx_buf[RX_RING][BUF_SIZE] __attribute__((aligned(16)));
static uint8_t tx_buf[TX_RING][BUF_SIZE] __attribute__((aligned(16)));
static struct kiwi_net_info net_info;
static struct kiwi_net_stats net_stats;

static uint32_t e1000_read(uint32_t off) { return e1000_mmio[off / 4]; }
static void e1000_write(uint32_t off, uint32_t val) { e1000_mmio[off / 4] = val; }

static int e1000_probe(void)
{
    struct kiwi_pcidev *nic = 0;
    for (int i = 0; i < pci_ndev; i++) {
        struct kiwi_pcidev *d = &pci_devs[i];
        if (d->cls == 0x02 && d->vendor == 0x8086 &&
            (d->device == 0x100e || d->device == 0x100f || d->device == 0x10d3 || d->device == 0x153a)) { nic = d; break; }
        if (!nic && d->cls == 0x02 && d->vendor == 0x8086) nic = d;
    }
    if (!nic) return 0;
    net_info.vendor_id = nic->vendor;
    net_info.device_id = nic->device;
    if (!(nic->bar[0] & 1)) net_mmio_phys = nic->bar[0] & ~0xFu;
    if (!net_mmio_phys) return 0;
    e1000_mmio = (volatile uint32_t *)(uint32_t)net_mmio_phys;
    uint32_t cmdoff = 4;
    outl(0xCF8, 0x80000000u | (uint32_t)nic->bus << 16 | (uint32_t)nic->dev << 11 | (uint32_t)nic->fn << 8 | cmdoff);
    uint32_t cmd = inl(0xCFC);
    outl(0xCF8, 0x80000000u | (uint32_t)nic->bus << 16 | (uint32_t)nic->dev << 11 | (uint32_t)nic->fn << 8 | cmdoff);
    outl(0xCFC, cmd | 2 | 4);             /* memory space + bus master */
    /* Map 4MB kernel MMIO page; never expose physical address to user space. */
    vmm_map_mmio(net_mmio_phys, 0x400000u);
    return 1;
}

static void e1000_mac(void)
{
    uint32_t lo = e1000_read(E1000_RAL), hi = e1000_read(E1000_RAH);
    uint8_t mac[6] = { (uint8_t)lo, (uint8_t)(lo >> 8), (uint8_t)(lo >> 16), (uint8_t)(lo >> 24),
                       (uint8_t)hi, (uint8_t)(hi >> 8) };
    int any = 0; for (int i = 0; i < 6; i++) any |= mac[i];
    if (any && mac[0] != 0xFF) {
        memcpy(net_info.mac.byte, mac, 6); net_info.mac_valid = 1;
    }
}

static int e1000_init(void)
{
    memset(rx_desc, 0, sizeof rx_desc); memset(tx_desc, 0, sizeof tx_desc);
    memset(rx_buf, 0, sizeof rx_buf); memset(tx_buf, 0, sizeof tx_buf);
    rx_head = tx_tail = 0;
    e1000_write(E1000_IMC, 0xFFFFFFFFu);  /* polling driver: disable interrupts */
    e1000_write(E1000_CTRL, e1000_read(E1000_CTRL) | E1000_CTRL_RST);
    for (int i = 0; i < 100000 && (e1000_read(E1000_CTRL) & E1000_CTRL_RST); i++) {}
    e1000_write(E1000_CTRL, (e1000_read(E1000_CTRL) & ~0x10u) | 0x40u | 0x20u); /* SLU | ASDE */
    e1000_write(E1000_IMC, 0xFFFFFFFFu);
    (void)e1000_read(E1000_ICR);
    e1000_mac();
    for (uint32_t i = 0; i < RX_RING; i++) {
        rx_desc[i].addr = (uint32_t)rx_buf[i]; rx_desc[i].status = 0; rx_desc[i].length = 0;
    }
    e1000_write(E1000_RDBAL, (uint32_t)rx_desc); e1000_write(E1000_RDBAH, 0);
    e1000_write(E1000_RDLEN, RX_RING * sizeof(struct e1000_rx_desc));
    e1000_write(E1000_RDH, 0); e1000_write(E1000_RDT, RX_RING - 1);
    e1000_write(E1000_RCTL, E1000_RCTL_EN | E1000_RCTL_UPE | E1000_RCTL_MPE | E1000_RCTL_BAM | E1000_RCTL_SECRC);
    for (uint32_t i = 0; i < TX_RING; i++) { tx_desc[i].status = E1000_TXDD; tx_desc[i].cmd = 0; }
    e1000_write(E1000_TDBAL, (uint32_t)tx_desc); e1000_write(E1000_TDBAH, 0);
    e1000_write(E1000_TDLEN, TX_RING * sizeof(struct e1000_tx_desc));
    e1000_write(E1000_TDH, 0); e1000_write(E1000_TDT, 0);
    e1000_write(E1000_TCTL, E1000_TCTL_EN | E1000_TCTL_PSP | (0x10u << 4) | (0x40u << 12));
    e1000_write(E1000_TIPG, 0x0060200Au);
    return 1;
}

void net_init(void)
{
    memset(&net_info, 0, sizeof net_info); memset(&net_stats, 0, sizeof net_stats);
    net_info.version = 1; net_info.mtu = KIWI_NET_MTU; net_info.frame_max = KIWI_NET_FRAME_MAX;
    net_info.rx_ring = RX_RING; net_info.tx_ring = TX_RING;
    memcpy(net_info.driver, "kiwi-e1000", sizeof("kiwi-e1000"));
    net_present = e1000_probe();
    if (net_present) net_present = e1000_init();
    net_info.hardware = (uint32_t)net_present;
    net_info.link_up = net_present && (e1000_read(E1000_STATUS) & 2) ? 1 : 0;
    kprintf("net: %s, link %s, MAC %x:%x:%x:%x:%x:%x\n", net_present ? "kiwi-e1000" : "no NIC",
            net_info.link_up ? "up" : "down", net_info.mac.byte[0], net_info.mac.byte[1], net_info.mac.byte[2],
            net_info.mac.byte[3], net_info.mac.byte[4], net_info.mac.byte[5]);
}

static int net_receive(uint8_t *u, uint32_t n)
{
    if (!net_present || n == 0) return 0;
    struct e1000_rx_desc *d = &rx_desc[rx_head];
    if (!(d->status & E1000_RXDD)) return 0;
    uint32_t len = d->length; if (len > n) len = n; if (len > BUF_SIZE) len = BUF_SIZE;
    memcpy(u, rx_buf[rx_head], len);
    d->status = 0; d->length = 0;
    uint32_t old = rx_head; rx_head = (rx_head + 1) % RX_RING;
    e1000_write(E1000_RDT, old);
    net_stats.rx_frames++; net_stats.rx_bytes += len;
    return (int)len;
}

static int net_read(struct file *f, uint8_t *u, uint32_t n)
{
    (void)f;
    if (!user_ok(u, n)) return -EFAULT;
    return net_receive(u, n);
}

static int net_write(struct file *f, const uint8_t *u, uint32_t n)
{
    (void)f;
    if (!user_ok(u, n)) return -EFAULT;
    if (!net_present) return -ENODEV;
    if (n == 0) return 0;
    if (n > KIWI_NET_FRAME_MAX) { net_stats.tx_dropped++; return -EINVAL; }
    uint32_t slot = tx_tail;
    for (uint32_t spin = 0; !(tx_desc[slot].status & E1000_TXDD) && spin < 100000; spin++) {}
    if (!(tx_desc[slot].status & E1000_TXDD)) { net_stats.tx_dropped++; return -EAGAIN; }
    uint32_t len = n; if (len < 60) len = 60;
    memcpy(tx_buf[slot], u, n); if (len > n) memset(tx_buf[slot] + n, 0, len - n);
    tx_desc[slot].addr = (uint32_t)tx_buf[slot]; tx_desc[slot].length = (uint16_t)len;
    tx_desc[slot].cso = 0; tx_desc[slot].css = 0; tx_desc[slot].special = 0;
    tx_desc[slot].cmd = E1000_TXEOP | E1000_TXIFCS | E1000_TXRS; tx_desc[slot].status = 0;
    tx_tail = (tx_tail + 1) % TX_RING; e1000_write(E1000_TDT, tx_tail);
    net_stats.tx_frames++; net_stats.tx_bytes += n;
    return (int)n;
}

static int net_ioctl(struct file *f, int req, uint32_t arg)
{
    (void)f;
    switch (req) {
    case NET_GET_INFO:
        net_info.link_up = net_present && (e1000_read(E1000_STATUS) & 2) ? 1 : 0;
        return copy_to_user((void *)arg, &net_info, sizeof net_info);
    case NET_GET_STATS: return copy_to_user((void *)arg, &net_stats, sizeof net_stats);
    case NET_SET_MAC: {
        struct kiwi_mac mac;
        if (copy_from_user(&mac, (const void *)arg, sizeof mac) < 0) return -EFAULT;
        memcpy(net_info.mac.byte, mac.byte, 6); net_info.mac_valid = 1;
        e1000_write(E1000_RAL, (uint32_t)mac.byte[0] | ((uint32_t)mac.byte[1] << 8) | ((uint32_t)mac.byte[2] << 16) | ((uint32_t)mac.byte[3] << 24));
        e1000_write(E1000_RAH, (uint32_t)mac.byte[4] | ((uint32_t)mac.byte[5] << 8) | 0x80000000u);
        return 0;
    }
    case NET_FLUSH: { uint8_t tmp[KIWI_NET_FRAME_MAX]; while (net_receive(tmp, sizeof tmp) > 0) {} return 0; }
    case NET_LINK_UP: return net_present && (e1000_read(E1000_STATUS) & 2) ? 1 : 0;
    }
    return -ENOTTY;
}

const struct devops net_devops = { .name = "net0", .read = net_read, .write = net_write, .ioctl = net_ioctl };