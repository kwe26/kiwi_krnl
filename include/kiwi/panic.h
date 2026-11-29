/*
 * <kiwi/panic.h> - kernel panic ("bug check") codes and the panic syscall.
 *
 * When the kernel hits an unrecoverable error it stops the machine and
 * shows a blue screen with a STOP code from this table, four parameters,
 * the CPU registers, a symbolized stack trace and the tail of the kernel
 * log.  The same report is written to the serial port.
 *
 * User space can ask for a panic on purpose (for testing the crash path):
 *
 *     #include <kiwi/panic.h>
 *     kiwi_panic(KP_MANUALLY_INITIATED_CRASH, "testing");   // never returns
 *     kiwi_panic(KP_TEST_PAGE_FAULT, 0);   // make the kernel itself fault
 *
 * Boot options (kernel command line):
 *     panic=key       wait for a key, then reboot (default)
 *     panic=halt      stay on the blue screen forever
 *     panic=N         reboot automatically after N seconds
 *     bsod=off        classic one-line text panic instead of the blue screen
 *
 * Keyboard: hold Ctrl and press Scroll Lock twice to crash on purpose.
 */
#ifndef _KIWI_PANIC_H
#define _KIWI_PANIC_H
#include <sys/cdefs.h>
__BEGIN_DECLS

/* STOP codes */
#define KP_KERNEL_PANIC              0x00000001u  /* generic panic() */
#define KP_BAD_BOOT                  0x0000007Bu  /* not booted by multiboot, no init */
#define KP_MEMORY_MANAGEMENT         0x0000001Au  /* frame allocator inconsistency */
#define KP_NO_MEMORY                 0x0000001Eu  /* kernel allocation failed at boot */
#define KP_KERNEL_PAGE_FAULT         0x00000050u  /* page fault in kernel mode */
#define KP_ZRAM_CORRUPTION           0x0000005Au  /* compressed memory pool damaged */
#define KP_UNEXPECTED_KERNEL_TRAP    0x0000007Fu  /* CPU exception in kernel mode */
#define KP_SCHEDULER_FAULT           0x000000C5u  /* impossible scheduler state */
#define KP_MANUALLY_INITIATED_CRASH  0x000000E2u  /* Ctrl+ScrollLock x2, kpanic */
#define KP_CRITICAL_PROCESS_DIED     0x000000EFu
#define KP_KJS_EXCEPTION             0x00000118u  /* unhandled JavaScript exception */
#define KP_GPU_DRIVER_FAILED         0x00000141u  /* gpud stopped or freeze */
#define KP_LOGON_DUPLICATE           0x00000142u  /* duplicate logon/Deskie session */
#define KP_DOUBLE_DESKIE             0x00000143u  /* duplicate Deskie process for same user */  /* gpud stopped or failed */  /* init exited */

/* test codes for kiwi_panic(): crash through a real CPU exception */
#define KP_TEST_PAGE_FAULT           0x0000F001u  /* kernel touches unmapped memory */
#define KP_TEST_INVALID_OPCODE       0x0000F002u  /* kernel executes ud2 */
#define KP_TEST_DIVIDE_ERROR         0x0000F003u  /* kernel divides by zero */

/* kernel command-line values of panic= */
#define KP_ACTION_KEY   0
#define KP_ACTION_HALT  (-1)

/* stop the system with a blue screen (never returns on success) */
int kiwi_panic(unsigned int code, const char *message);

__END_DECLS
#endif
