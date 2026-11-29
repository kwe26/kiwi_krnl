/* First x86_64 kernel checkpoint: long-mode entry and serial proof. */
#include <stdint.h>

static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0,%1" :: "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile ("inb %1,%0" : "=a"(value) : "Nd"(port));
    return value;
}

static void serial_putc(char c)
{
    while (!(inb(0x3fd) & 0x20)) {}
    outb(0x3f8, (uint8_t)c);
}

static void serial_write(const char *s)
{
    while (*s) serial_putc(*s++);
}

void kmain64(uint32_t multiboot_info)
{
    (void)multiboot_info;
    serial_write("\nKiwi x86_64 kernel: long mode active\n");
    serial_write("x86_32 user-ABI compatibility is the next migration stage.\n");
    for (;;) __asm__ volatile ("hlt");
}
