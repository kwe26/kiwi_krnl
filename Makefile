# Kiwi - a tiny Unix-like kernel with heavy memory compression and a
# JavaScript userland (QuickJS).
#
#   make            build kernel, libc, programs and the initrd
#   make run        boot in QEMU (VGA window + serial on this terminal)
#   make run-nox    boot in QEMU with the serial console only
#   make check      syntax-check every JS file with a host build of kjs
#
# programs/*.c         -> /bin/<name>   (one C file = one program)
# programs/<dir>/*.c   -> /bin/<dir>    (multi-file C program, e.g. kjs)
# programs/*.cpp       -> /bin/<name>   (C++ program, cross-built with g++)
# programs/*.js        -> /bin/<name>   (JS program run via #!/bin/kjs)
# jslib/*.js           -> /lib/js/      (JS system libraries, jslib/apps: GUI apps)
# rootfs/              -> /             (config and data files)

CC      ?= gcc
CXX     := g++
CC      := $(if $(filter cc,$(CC)),gcc,$(CC))
LD      := ld
HOSTCC  := gcc
QEMU    ?= qemu-system-i386
QEMU64  ?= qemu-system-x86_64
B       := build

QJS_VERSION := 2026-06-04
QJS_DIR := third_party/quickjs
QJS_SRC := quickjs.c libregexp.c libunicode.c cutils.c dtoa.c

COMMON_FLAGS := -m32 -std=gnu11 -O2 -g -nostdinc -fno-pie -fno-pic \
                -fno-stack-protector -fcf-protection=none -U_FORTIFY_SOURCE \
                -fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns \
                -Iinclude -Icommon -MMD -MP
KCFLAGS := $(COMMON_FLAGS) -ffreestanding -fno-builtin -mgeneral-regs-only -fno-omit-frame-pointer \
           -Ikernel -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare
UCFLAGS := $(COMMON_FLAGS) -D__kiwi__ -fno-omit-frame-pointer -Wall \
           -Wno-unused-parameter
# C++ (programs/*.cpp): g++ against Kiwi's own C++ headers (include/c++)
# and runtime (libkxx.a); no exceptions or RTTI
CXXFLAGS := $(filter-out -std=gnu11,$(COMMON_FLAGS)) -std=gnu++20 -nostdinc++ \
            -Iinclude/c++ -D__kiwi__ -fno-exceptions -fno-rtti -fno-threadsafe-statics \
            -fno-omit-frame-pointer -Wall -Wno-unused-parameter
QJSFLAGS := $(COMMON_FLAGS) -D__kiwi__ -DCONFIG_VERSION=\"$(QJS_VERSION)\" -w
LIBGCC  := $(shell $(CC) -m32 -print-libgcc-file-name)

KERNEL_SRC := $(wildcard kernel/*.c) common/lz.c common/huff.c common/alloc.c
KERNEL_OBJ := $(patsubst %.c,$(B)/k/%.o,$(KERNEL_SRC)) $(B)/k/kernel/boot.o

LIBC_SRC := $(wildcard lib/*.c) common/alloc.c third_party/musl/crypt_sha256.c
LIBC_OBJ := $(patsubst %.c,$(B)/u/%.o,$(LIBC_SRC)) $(B)/u/lib/setjmp.o
CRT0     := $(B)/u/lib/crt0.o
LIBC     := $(B)/libc.a

QJS_OBJ  := $(patsubst %.c,$(B)/qjs/%.o,$(QJS_SRC))

LIBKXX_SRC := $(wildcard lib/cxx/*.cpp)
LIBKXX     := $(B)/libkxx.a

TCC_DIR  := third_party/tinycc
TCC_SRC  := $(wildcard $(TCC_DIR)/*.c $(TCC_DIR)/*.h)
TCC1_OBJ := $(B)/tcc1/libtcc1.o $(B)/tcc1/alloca86.o $(B)/tcc1/alloca86-bt.o

C_PROGS   := $(basename $(notdir $(wildcard programs/*.c)))
DIR_PROGS := $(notdir $(patsubst %/,%,$(dir $(wildcard programs/*/*.c))))
JS_PROGS  := $(basename $(notdir $(wildcard programs/*.js)))
CXX_PROGS := $(basename $(notdir $(wildcard programs/*.cpp)))
AS       ?= as
LINUX_TEST_ASM := $(wildcard tests/linux/*.S)
LINUX_TEST_BINS := $(patsubst tests/linux/%.S,$(B)/root/home/%,$(LINUX_TEST_ASM))
JS_LIBS   := $(notdir $(wildcard jslib/*.js)) $(patsubst jslib/%,%,$(wildcard jslib/*/*.js))
ROOT_FILES := $(shell find rootfs -type f 2>/dev/null)
HEADERS    := $(shell find include -type f -name '*.h' -o -type f -path 'include/c++/*')

BIN := $(B)/root/bin
SYSROOT := $(patsubst include/%,$(B)/root/usr/include/%,$(HEADERS)) \
           $(addprefix $(B)/root/usr/lib/,crt1.o crti.o crtn.o libc.a libm.a) \
           $(B)/root/lib/tcc/libtcc1.a

WINE_PE_TESTS := hello console winver notepad calc sysinfo

ALL_BINS := $(addprefix $(BIN)/,$(C_PROGS) $(sort $(DIR_PROGS)) $(JS_PROGS) $(CXX_PROGS)) \
            $(LINUX_TEST_BINS) \
            $(BIN)/wine \
            $(addprefix $(B)/root/home/wine/,$(addsuffix .exe,$(WINE_PE_TESTS))) \
            $(addprefix $(B)/root/home/wine/drive_c/windows/system32/,$(addsuffix .exe,$(WINE_PE_TESTS))) \
            $(addprefix $(B)/root/lib/js/,$(JS_LIBS)) \
            $(patsubst rootfs/%,$(B)/root/%,$(ROOT_FILES)) \
            $(BIN)/tcc $(BIN)/gcc $(BIN)/c99 $(BIN)/ar $(SYSROOT)

.PHONY: all kernel kernel64 run run-nox run64 run64-nox run64-compat run64-kjs compat-bundle check clean iso iso64
all: $(B)/kiwi.elf $(B)/initrd.img

kernel: $(B)/kiwi.elf

# ---- x86_64 migration checkpoint ----
# Kept separate from the production i386 target while compatibility-mode
# process and syscall paths are ported.
K64FLAGS := -m64 -std=gnu11 -O2 -g -nostdinc -ffreestanding -fno-pie -fno-pic \
           -fno-stack-protector -fcf-protection=none -mgeneral-regs-only -Iinclude -Wall -Wextra
K64OBJ := $(B)/k64/boot.o $(B)/k64/trap.o $(B)/k64/cpu.o $(B)/k64/main.o $(B)/k64/gpu64.o

kernel64: $(B)/kiwi64.elf

$(B)/k64/boot.o: kernel/x64/boot.S
	@mkdir -p $(dir $@)
	$(CC) -m64 -c $< -o $@

$(B)/k64/trap.o: kernel/x64/trap.S
	@mkdir -p $(dir $@)
	$(CC) -m64 -c $< -o $@

$(B)/k64/cpu.o: kernel/x64/cpu.c
	@mkdir -p $(dir $@)
	$(CC) $(K64FLAGS) -c $< -o $@

$(B)/k64/main.o: kernel/x64/main.c
	@mkdir -p $(dir $@)
	$(CC) $(K64FLAGS) -c $< -o $@

$(B)/k64/gpu64.o: kernel/x64/gpu64.c
	@mkdir -p $(dir $@)
	$(CC) $(K64FLAGS) -c $< -o $@

$(B)/kiwi64.elf: $(K64OBJ) kernel/x64/linker.ld
	$(LD) -m elf_x86_64 -T kernel/x64/linker.ld -o $@ $(K64OBJ)

# QEMU's -kernel shortcut accepts only an ELF32 Multiboot container.  The
# contained code is still x86_64 after the bootstrap's protected-mode jump.
$(B)/kiwi64.boot: $(B)/kiwi64.elf
	objcopy -O elf32-i386 $< $@

# The normal x64 boot target now starts KJS through the i386 compatibility ABI.
run64: $(B)/kiwi64.boot $(B)/compat-kjs.bundle
	$(QEMU64) -m 128M -kernel $(B)/kiwi64.boot -initrd $(B)/compat-kjs.bundle -serial stdio -no-reboot

run64-nox: $(B)/kiwi64.boot $(B)/compat-kjs.bundle
	$(QEMU64) -m 128M -kernel $(B)/kiwi64.boot -initrd $(B)/compat-kjs.bundle -display none -serial stdio -no-reboot

# Loads a real static ELF32 test through the x64 compatibility loader.
run64-compat: $(B)/kiwi64.boot $(B)/root/home/linux-hello
	$(QEMU64) -m 128M -kernel $(B)/kiwi64.boot -initrd $(B)/root/home/linux-hello -serial stdio -no-reboot

# Boots the existing static i386 KJS ELF as the x64 compat module.
run64-kjs: $(B)/kiwi64.boot $(B)/root/bin/kjs
	$(QEMU64) -m 128M -kernel $(B)/kiwi64.boot -initrd $(B)/root/bin/kjs -serial stdio -no-reboot

# Raw KJS/root bundle for the next x64 compat ramfs syscall stage.
$(B)/compat-kjs.bundle: $(B)/root/bin/kjs $(ALL_BINS) tools/mkcompatbundle.py
	python3 tools/mkcompatbundle.py $(B)/root/bin/kjs $(B)/root $@

compat-bundle: $(B)/compat-kjs.bundle

# ---- kernel ----
$(B)/k/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(KCFLAGS) -c $< -o $@

$(B)/k/kernel/boot.o: kernel/boot.S
	@mkdir -p $(dir $@)
	$(CC) -m32 -c $< -o $@

# Two-pass link: the first image gives the function addresses, which become
# a sorted symbol table (.ksyms, after .data) for blue-screen stack traces.
$(B)/kiwi0.elf: $(KERNEL_OBJ) kernel/linker.ld
	$(LD) -m elf_i386 -T kernel/linker.ld -o $@ $(KERNEL_OBJ) $(LIBGCC)

$(B)/k/ksyms.S: $(B)/kiwi0.elf tools/ksyms.sh
	sh tools/ksyms.sh $< > $@

$(B)/k/ksyms.o: $(B)/k/ksyms.S
	$(CC) -m32 -c $< -o $@

$(B)/kiwi.elf: $(KERNEL_OBJ) $(B)/k/ksyms.o kernel/linker.ld
	$(LD) -m elf_i386 -T kernel/linker.ld -o $@ $(KERNEL_OBJ) $(B)/k/ksyms.o $(LIBGCC)
	@nm $(B)/kiwi0.elf | grep ' [Tt] ' | sort > $(B)/k/syms0.txt
	@nm $@ | grep ' [Tt] ' | sort | cmp -s - $(B)/k/syms0.txt || \
	    { echo "ksyms: code moved between link passes"; rm -f $@; exit 1; }

# ---- libc ----
$(B)/u/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(UCFLAGS) -c $< -o $@

$(B)/u/lib/%.o: lib/%.S
	@mkdir -p $(dir $@)
	$(CC) -m32 -c $< -o $@

$(LIBC): $(LIBC_OBJ)
	rm -f $@
	ar rcs $@ $^

# ---- C++ runtime ----
$(B)/u/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(LIBKXX): $(patsubst %.cpp,$(B)/u/%.o,$(LIBKXX_SRC))
	rm -f $@
	ar rcs $@ $^

# ---- QuickJS (engine core only) ----
$(B)/qjs/%.o: $(QJS_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(QJSFLAGS) -c $< -o $@

USER_LINK = $(LD) -m elf_i386 -T lib/user.ld -o $@ $(CRT0) $^ $(LIBC) $(LIBGCC)

# ---- Wine port: PE32 runner and Win32 shim ----
WINE_PORT_SRC := $(wildcard wine/kiwi/*.c)
WINE_PORT_OBJ := $(patsubst %.c,$(B)/u/%.o,$(WINE_PORT_SRC))

$(BIN)/wine: $(WINE_PORT_OBJ) $(CRT0) $(LIBC) lib/user.ld
	@mkdir -p $(dir $@)
	$(LD) -m elf_i386 -T lib/user.ld -o $@ $(CRT0) $(WINE_PORT_OBJ) $(LIBC) $(LIBGCC)
	strip $@

$(B)/wine-pe/%.obj: tests/wine/%.c
	@mkdir -p $(dir $@)
	clang --target=i686-pc-windows-msvc -O2 -c $< -o $@

$(B)/wine-pe/kernel32.lib: tests/wine/kernel32.def
	@mkdir -p $(dir $@)
	llvm-dlltool -m i386 -k -d $< -l $@

$(B)/wine-pe/user32.lib: tests/wine/user32.def
	@mkdir -p $(dir $@)
	llvm-dlltool -m i386 -k -d $< -l $@

$(B)/wine-pe/gdi32.lib: tests/wine/gdi32.def
	@mkdir -p $(dir $@)
	llvm-dlltool -m i386 -k -d $< -l $@

$(B)/wine-pe/comctl32.lib: tests/wine/comctl32.def
	@mkdir -p $(dir $@)
	llvm-dlltool -m i386 -k -d $< -l $@

$(B)/wine-pe/shell32.lib: tests/wine/shell32.def
	@mkdir -p $(dir $@)
	llvm-dlltool -m i386 -k -d $< -l $@

$(B)/wine-pe/msvcrt.lib: tests/wine/msvcrt.def
	@mkdir -p $(dir $@)
	llvm-dlltool -m i386 -k -d $< -l $@

$(B)/wine-pe/advapi32.lib: tests/wine/advapi32.def
	@mkdir -p $(dir $@)
	llvm-dlltool -m i386 -k -d $< -l $@

$(B)/wine-pe/comdlg32.lib: tests/wine/comdlg32.def
	@mkdir -p $(dir $@)
	llvm-dlltool -m i386 -k -d $< -l $@

$(B)/wine-pe/shlwapi.lib: tests/wine/shlwapi.def
	@mkdir -p $(dir $@)
	llvm-dlltool -m i386 -k -d $< -l $@

$(B)/wine-pe/wine-notepad-main.obj: wine/programs/notepad/main.c
	@mkdir -p $(dir $@)
	clang --target=i686-pc-windows-msvc -O2 -mno-stack-arg-probe -DWIN32_LEAN_AND_MEAN -D_WIN32 -DWIN32 -D'ARRAY_SIZE(a)=(sizeof(a)/sizeof((a)[0]))' -Iwine/include -Iwine/include/msvcrt -Itests/wine/idl_inc -Wno-everything -c $< -o $@

$(B)/wine-pe/wine-notepad-dlg.obj: wine/programs/notepad/dialog.c
	@mkdir -p $(dir $@)
	clang --target=i686-pc-windows-msvc -O2 -mno-stack-arg-probe -DWIN32_LEAN_AND_MEAN -D_WIN32 -DWIN32 -D'ARRAY_SIZE(a)=(sizeof(a)/sizeof((a)[0]))' -Iwine/include -Iwine/include/msvcrt -Itests/wine/idl_inc -Wno-everything -c $< -o $@

$(B)/wine-pe/notepad.exe: $(B)/wine-pe/wine-notepad-main.obj $(B)/wine-pe/wine-notepad-dlg.obj $(B)/wine-pe/crt_winmain.obj $(B)/wine-pe/kernel32.lib $(B)/wine-pe/user32.lib $(B)/wine-pe/gdi32.lib $(B)/wine-pe/comctl32.lib $(B)/wine-pe/shell32.lib $(B)/wine-pe/msvcrt.lib $(B)/wine-pe/advapi32.lib $(B)/wine-pe/comdlg32.lib $(B)/wine-pe/shlwapi.lib
	lld-link /entry:WinMainCRTStartup /subsystem:windows /nodefaultlib \
	    /base:0x10000000 /dynamicbase /out:$@ \
	    $(B)/wine-pe/wine-notepad-main.obj $(B)/wine-pe/wine-notepad-dlg.obj $(B)/wine-pe/crt_winmain.obj \
	    $(B)/wine-pe/kernel32.lib $(B)/wine-pe/user32.lib $(B)/wine-pe/gdi32.lib $(B)/wine-pe/comctl32.lib $(B)/wine-pe/shell32.lib $(B)/wine-pe/msvcrt.lib $(B)/wine-pe/advapi32.lib $(B)/wine-pe/comdlg32.lib $(B)/wine-pe/shlwapi.lib

$(B)/wine-pe/wine-winver.obj: wine/programs/winver/winver.c
	@mkdir -p $(dir $@)
	clang --target=i686-pc-windows-msvc -O2 -DWIN32_LEAN_AND_MEAN -D_WIN32 -DWIN32 -Iwine/include -Iwine/include/msvcrt -Wno-everything -c $< -o $@

$(B)/wine-pe/winver.exe: $(B)/wine-pe/wine-winver.obj $(B)/wine-pe/crt_winmain.obj $(B)/wine-pe/kernel32.lib $(B)/wine-pe/user32.lib $(B)/wine-pe/comctl32.lib $(B)/wine-pe/shell32.lib $(B)/wine-pe/msvcrt.lib
	lld-link /entry:WinMainCRTStartup /subsystem:windows /nodefaultlib \
	    /base:0x10000000 /dynamicbase /out:$@ \
	    $(B)/wine-pe/wine-winver.obj $(B)/wine-pe/crt_winmain.obj \
	    $(B)/wine-pe/kernel32.lib $(B)/wine-pe/user32.lib $(B)/wine-pe/comctl32.lib $(B)/wine-pe/shell32.lib $(B)/wine-pe/msvcrt.lib

$(B)/wine-pe/%.exe: $(B)/wine-pe/%.obj $(B)/wine-pe/kernel32.lib $(B)/wine-pe/user32.lib $(B)/wine-pe/gdi32.lib
	lld-link /entry:mainCRTStartup /subsystem:windows /nodefaultlib \
	    /base:0x10000000 /dynamicbase /out:$@ $< \
	    $(B)/wine-pe/kernel32.lib $(B)/wine-pe/user32.lib $(B)/wine-pe/gdi32.lib

$(B)/root/home/wine/%.exe: $(B)/wine-pe/%.exe
	@mkdir -p $(dir $@)
	cp $< $@

$(B)/root/home/wine/drive_c/windows/system32/%.exe: $(B)/wine-pe/%.exe
	@mkdir -p $(dir $@)
	cp $< $@

# ---- programs ----
# Simple host-built Linux i386 ELF32 tests for automatic compatibility mode.
$(B)/u/linux/%.o: tests/linux/%.S
	@mkdir -p $(dir $@)
	$(AS) --32 -o $@ $<

$(B)/root/home/%: $(B)/u/linux/%.o
	@mkdir -p $(dir $@)
	$(LD) -m elf_i386 -o $@ $<

$(BIN)/%: $(B)/u/programs/%.o $(CRT0) $(LIBC) lib/user.ld programs/%.c
	@mkdir -p $(dir $@)
	$(LD) -m elf_i386 -T lib/user.ld -o $@ $(CRT0) $< $(LIBC) $(LIBGCC)
	strip $@

# C++ programs: one .cpp file = one program
$(BIN)/%: $(B)/u/programs/%.o $(CRT0) $(LIBKXX) $(LIBC) lib/user.ld programs/%.cpp
	@mkdir -p $(dir $@)
	$(LD) -m elf_i386 -T lib/user.ld -o $@ $(CRT0) $< $(LIBKXX) $(LIBC) $(LIBGCC)
	strip $@

define DIR_PROG
$(BIN)/$(1): $(patsubst %.c,$(B)/u/%.o,$(wildcard programs/$(1)/*.c)) \
             $(if $(filter kjs,$(1)),$(QJS_OBJ)) $(CRT0) $(LIBC) lib/user.ld
	@mkdir -p $$(dir $$@)
	$(LD) -m elf_i386 -T lib/user.ld -o $$@ $(CRT0) \
	    $(patsubst %.c,$(B)/u/%.o,$(wildcard programs/$(1)/*.c)) \
	    $(if $(filter kjs,$(1)),$(QJS_OBJ)) $(LIBC) $(LIBGCC)
	strip $$@
endef
$(foreach p,$(sort $(DIR_PROGS)),$(eval $(call DIR_PROG,$(p))))

# JS programs: installed with a #!/bin/kjs line, syntax-checked on the host
$(BIN)/%: programs/%.js $(B)/host/kjs
	@mkdir -p $(dir $@)
	$(B)/host/kjs --check $<
	@(head -1 $< | grep -q '^#!' || echo '#!/bin/kjs'; cat $<) > $@

$(B)/root/lib/js/%.js: jslib/%.js $(B)/host/kjs
	@mkdir -p $(dir $@)
	$(B)/host/kjs --check $<
	cp $< $@

$(B)/root/%: rootfs/%
	@mkdir -p $(dir $@)
	cp $< $@

# ---- TinyCC: the C compiler that runs inside Kiwi ----
# /bin/tcc is TinyCC built against Kiwi's libc; /bin/cc (programs/cc.c) is
# a gcc-style driver for it, also installed as gcc, c99 and ar.  The
# sysroot (headers, crt objects, libc.a, libtcc1.a) goes into the initrd.

$(B)/u/tcc/kiwi_syms.h: $(LIBC) tools/tccsyms.sh
	@mkdir -p $(dir $@)
	sh tools/tccsyms.sh $(LIBC) > $@

$(B)/u/tcc/tcc.o: $(TCC_SRC) $(B)/u/tcc/kiwi_syms.h
	@mkdir -p $(dir $@)
	$(CC) $(UCFLAGS) -w -DONE_SOURCE=1 -I$(B)/u/tcc -c $(TCC_DIR)/tcc.c -o $@

$(BIN)/tcc: $(B)/u/tcc/tcc.o $(CRT0) $(LIBC) lib/user.ld
	@mkdir -p $(dir $@)
	$(LD) -m elf_i386 -T lib/user.ld -o $@ $(CRT0) $< $(LIBC) $(LIBGCC)
	strip $@

$(BIN)/gcc $(BIN)/c99 $(BIN)/ar: $(BIN)/cc
	cp $< $@

$(B)/root/usr/include/%: include/%
	@mkdir -p $(dir $@)
	cp $< $@

$(B)/root/usr/lib/crt1.o: $(CRT0)
	@mkdir -p $(dir $@)
	cp $< $@

$(B)/root/usr/lib/crti.o $(B)/root/usr/lib/crtn.o:
	@mkdir -p $(dir $@)
	$(CC) -m32 -c -x assembler /dev/null -o $@

$(B)/root/usr/lib/libc.a: $(LIBC)
	@mkdir -p $(dir $@)
	cp $< $@
	strip --strip-debug $@

$(B)/root/usr/lib/libm.a:
	@mkdir -p $(dir $@) $(B)/tcc1
	echo 'int __kiwi_libm_is_in_libc;' | $(CC) -m32 -x c -c - -o $(B)/tcc1/libm.o
	rm -f $@ && ar rcs $@ $(B)/tcc1/libm.o

# the compiler's runtime (64-bit division, float conversion, alloca) is
# compiled by the host build of the same TinyCC
$(B)/tcc1/%.o: $(TCC_DIR)/lib/%.c $(B)/host/kiwi-tcc
	@mkdir -p $(dir $@)
	$(B)/host/kiwi-tcc -c $< -o $@

$(B)/tcc1/%.o: $(TCC_DIR)/lib/%.S $(B)/host/kiwi-tcc
	@mkdir -p $(dir $@)
	$(B)/host/kiwi-tcc -c $< -o $@

$(B)/root/lib/tcc/libtcc1.a: $(TCC1_OBJ) $(B)/host/kiwi-tcc
	@mkdir -p $(dir $@)
	rm -f $@ && $(B)/host/kiwi-tcc -ar rcs $@ $(TCC1_OBJ)

# ---- host tools ----
# kiwi-tcc: the same TinyCC as a cross compiler on the host, with
# build/root as its sysroot (used for libtcc1.a and by tools/kiwi-cc)
$(B)/host/kiwi-tcc: $(TCC_SRC)
	@mkdir -p $(dir $@)
	$(HOSTCC) -O2 -w -DONE_SOURCE=1 -DCONFIG_SYSROOT='"$(abspath $(B)/root)"' \
	    -o $@ $(TCC_DIR)/tcc.c -lm

$(B)/host/mkinitrd: tools/mkinitrd.c common/lz.c common/lz.h common/huff.c common/huff.h
	@mkdir -p $(dir $@)
	$(HOSTCC) -O2 -Wall -Icommon -o $@ tools/mkinitrd.c common/lz.c common/huff.c

HOST_QJS := $(addprefix $(QJS_DIR)/,$(QJS_SRC))
$(B)/host/kjs: $(wildcard programs/kjs/*.c) $(HOST_QJS)
	@mkdir -p $(dir $@)
	$(HOSTCC) -O1 -w -DKJS_HOST -DCONFIG_VERSION=\"$(QJS_VERSION)\" -I$(QJS_DIR) \
	    -o $@ $(wildcard programs/kjs/*.c) $(HOST_QJS) -lm -lpthread

# math2.c defines sinf() etc. in terms of sin(): keep gcc from folding back
$(B)/u/lib/math2.o: UCFLAGS += -fno-builtin

# kjs's C sources need the QuickJS headers
$(B)/u/programs/kjs/%.o: UCFLAGS += -I$(QJS_DIR)

$(B)/initrd.img: $(B)/host/mkinitrd $(ALL_BINS)
	$(B)/host/mkinitrd $(B)/root $@

# ---- ISO9660 image ----
iso: all
	sh tools/mkiso.sh $(B)/kiwi.iso

iso64: $(B)/kiwi64.boot $(B)/compat-kjs.bundle
	sh tools/mkiso64.sh $(B)/kiwi64.iso

# ---- running ----
QEMU_FLAGS := -m 128M -kernel $(B)/kiwi.elf -initrd $(B)/initrd.img \
              -device isa-debug-exit,iobase=0xf4,iosize=0x04 -no-reboot -nic user,model=e1000
KVM := $(shell [ -w /dev/kvm ] && echo -enable-kvm)

run: all
	@mkdir -p tmphost
	@python3 tools/hostfs.py tmphost 8000 & FPID=$$!; \
	trap "kill $$FPID 2>/dev/null || true" EXIT; \
	$(QEMU) $(KVM) $(QEMU_FLAGS) -serial stdio -append "$(APPEND)"

run-nox: all
	@mkdir -p tmphost
	@python3 tools/hostfs.py tmphost 8000 & FPID=$$!; \
	trap "kill $$FPID 2>/dev/null || true" EXIT; \
	$(QEMU) $(KVM) $(QEMU_FLAGS) -nographic -append "$(APPEND)"

check: $(B)/host/kjs
	@for f in programs/*.js jslib/*.js jslib/*/*.js; do $(B)/host/kjs --check $$f || exit 1; done
	@echo "all JS files OK"

clean:
	rm -rf $(B)

-include $(shell find $(B) -name '*.d' 2>/dev/null)
