/*
 * TinyCC configuration for Kiwi (replaces the file ./configure writes).
 *
 * Built twice by the top-level Makefile:
 *   - natively, as /bin/tcc inside Kiwi (compiled by gcc -D__kiwi__)
 *   - on the host, as build/host/kiwi-tcc, a cross compiler whose sysroot
 *     is build/root (CONFIG_SYSROOT is passed on the command line)
 * Both produce static i386 ELF programs for Kiwi.
 */
#define TCC_VERSION "0.9.27"
#define TCC_TARGET_I386 1
#define CONFIG_TCC_KIWI 1        /* see KIWI_PATCHES.md */
#define CONFIG_TCC_STATIC 1      /* no dlopen(): tcc itself is a static binary */
#define CONFIG_TCC_SEMLOCK 0

#ifndef CONFIG_SYSROOT
# define CONFIG_SYSROOT ""
#endif
#define CONFIG_TCCDIR              CONFIG_SYSROOT "/lib/tcc"
#define CONFIG_TCC_SYSINCLUDEPATHS CONFIG_SYSROOT "/usr/include:{B}/include"
#define CONFIG_TCC_LIBPATHS        CONFIG_SYSROOT "/usr/lib:{B}"
#define CONFIG_TCC_CRTPREFIX       CONFIG_SYSROOT "/usr/lib"
#define CONFIG_TCC_ELFINTERP       "-"
