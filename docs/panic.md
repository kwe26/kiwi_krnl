# Kernel panic: the blue screen

When the Kiwi kernel hits an error it cannot recover from, it stops the
machine and shows a full-screen report in VGA text mode, white on blue. This
happens even when the desktop is running in graphics mode. The same report
goes to the serial port (COM1), so headless runs and `tools/kiwitest.py`
can see it too.

```
                                   Kiwi

  A fatal exception has occurred at 0010a6ab in syscall_dispatch+0x13cb.
  Kiwi has been stopped to prevent damage to your data.

  *** STOP: 0x00000050 (0x3FFFFBAD,0x00000000,0x0010A6AB,0x00000000)
  PAGE_FAULT_IN_KERNEL_MODE
  kernel read from unmapped address 3ffffbad

  EAX=00000000 EBX=0000f001 ECX=0000f001 EDX=00305868 ESI=400e573c EDI=c022012c
  EBP=00305980 ESP=00305748 EIP=0010a6ab EFL=00010046 CS=0008 DS=0010
  CR0=80010033 CR2=3ffffbad CR3=02437000 CR4=00000610  INT=0e ERR=00000000
  Process: kpanic (pid 3)   Uptime: 00:00:04   Kiwi 0.1.0
  Memory: 93340/130556 KB free, heap 1055/32639 KB, zram 0 pages in 0 KB

  Stack trace:
    0010a6ab syscall_dispatch+0x13cb  00101b8c isr_dispatch+0xfc
    0010dbd7 isr_common+0x1a

  Kernel log:
    initrd: 71 entries, 1175 KB of files held in 587 KB (49%)
    zram: user page budget 18160 pages (70 MB), proactive idle compression on

  Press any key to restart your computer _
```

The code is in [kernel/panic.c](../kernel/panic.c), and the STOP codes are in
[include/kiwi/panic.h](../include/kiwi/panic.h).

## What the screen shows

| line | meaning |
|------|---------|
| `A fatal exception has occurred at ... in fn+0x..` | The faulting instruction and the kernel function that contains it. |
| `*** STOP: 0xCODE (p1,p2,p3,p4)` | The bug-check code and four parameters (see the table below). |
| `NAME` | The code's symbolic name. |
| message | The text passed to `kpanic()` / `panic()`. |
| `EAX ... EDI`, `EBP ESP EIP EFL CS DS` | General registers. When the panic came from a CPU exception, they are the registers at the moment of the fault. |
| `CR0 CR2 CR3 CR4 INT ERR` | Control registers: `CR2` is the last page-fault address and `CR3` the page directory. Also the interrupt vector and the CPU error code. |
| `Process` | The process that was running (`idle` for pid 0), plus uptime and release. |
| `Memory` | Free physical memory, kernel heap use, and the compressed-memory (zram) pool. |
| `Stack trace` | Return addresses from walking the saved-EBP chain, resolved to `function+offset`. |
| `Kernel log` | The last lines of the kernel log (`dmesg`), with escapes removed. |

### STOP codes

| code | name | parameters | raised by |
|------|------|------------|-----------|
| `0x01` | `KERNEL_PANIC` | p1 = caller EIP | any plain `panic()` |
| `0x1A` | `MEMORY_MANAGEMENT` | | the frame allocator, on a bad free |
| `0x1E` | `NO_MEMORY` | | boot-time allocations (zram table, initrd) |
| `0x50` | `PAGE_FAULT_IN_KERNEL_MODE` | fault address, error code, EIP | a kernel page fault |
| `0x5A` | `ZRAM_POOL_CORRUPTION` | | compressed slots that fail to decode or are freed twice |
| `0x7B` | `INACCESSIBLE_BOOT_ENVIRONMENT` | | not booted by multiboot, or `/bin/init` cannot start |
| `0x7F` | `UNEXPECTED_KERNEL_MODE_TRAP` | vector, error code, EIP | any other CPU exception in ring 0 |
| `0xC5` | `SCHEDULER_FAULT` | | a zombie was scheduled |
| `0xE2` | `MANUALLY_INITIATED_CRASH` | pid, EIP | `kpanic`, Ctrl+Scroll Lock ×2, `kiwi_panic()` |
| `0xEF` | `CRITICAL_PROCESS_DIED` | pid | init (pid 1) exited |

A fault in a *user* process never panics. The process gets "segmentation
fault" (or the exception name) and exits with status 11, as on Unix.

## Symbolized stack traces

The kernel is linked twice. The first image (`build/kiwi0.elf`) provides
the function addresses. [tools/ksyms.sh](../tools/ksyms.sh) turns them into
a sorted table in `build/k/ksyms.S`. The second link places that table in
its own `.ksyms` section after `.data`, so no code or data address moves.
The Makefile checks this by comparing the function symbols of both images.
The kernel is built with `-fno-omit-frame-pointer`, so the EBP chain is
always walkable.

To go from an address to a source line, use the unstripped kernel:

```bash
addr2line -f -e build/kiwi.elf 0x0010a6ab
```

## Crashing on purpose

All of these produce the blue screen, which is useful for testing the crash
path and for seeing it:

| how | example |
|-----|---------|
| shell command | `kpanic` (asks first), `kpanic -y "testing"` |
| real CPU faults in the kernel | `kpanic -y -t pf` (page fault), `-t ud` (invalid opcode), `-t de` (divide error) |
| any STOP code | `kpanic -y -c 0x1A "pretend the allocator broke"` |
| keyboard | hold **Ctrl** and press **Scroll Lock** twice (works in the desktop too) |
| QEMU monitor | `sendkey ctrl-scroll_lock` twice |
| JavaScript | `import * as kernel from 'kernel'; kernel.panic(kernel.KP_MANUALLY_INITIATED_CRASH, 'msg')` |
| C | `#include <kiwi/panic.h>` then `kiwi_panic(KP_MANUALLY_INITIATED_CRASH, "msg");` |

All of these go through system call 43 (`SYS_panic`). The `KP_TEST_*`
codes make the kernel run a faulting instruction itself, so the report
contains a real trap frame.

## Boot options

Pass them on the kernel command line, for example
`make run APPEND="panic=10"` or `tools/kiwitest.py --append "panic=halt"`.

| option | effect |
|--------|--------|
| `panic=key` | Default. Wait for a key press (or a byte on the serial port), then reboot. |
| `panic=N` | Reboot automatically after N seconds. The bottom line counts down, and a key reboots at once. |
| `panic=halt` | Stay on the report forever. |
| `bsod=off` | Print the report as plain text on the console instead of the blue screen. |

Reboot uses the 8042 keyboard-controller reset line, with a triple fault as
the fallback. The Makefile and kiwitest run QEMU with `-no-reboot`, so
there a reboot ends QEMU.

## How it works

- `kpanic(code, regs, fmt, ...)` turns off interrupts. A panic during a
  panic only prints one line to serial.
- If the framebuffer is in graphics mode, `fb_text_mode()` restores the VGA
  registers, palette and font that were saved at boot. The report is then
  written directly to `0xB8000`, and the hardware cursor is hidden.
- Waiting runs with interrupts off. Keys are read by polling the 8042 and
  the UART. Timeouts count seconds on the CMOS real-time clock.
- `panic(...)` is a macro for `kpanic(KP_KERNEL_PANIC, 0, ...)`. Without a
  trap frame, the report describes `kpanic`'s caller.
