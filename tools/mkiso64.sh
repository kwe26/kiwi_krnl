#!/bin/sh
# Build a BIOS + x86_64 UEFI GRUB Multiboot ISO for the x64 compatibility kernel.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=${1:-"$ROOT/build/kiwi64.iso"}
STAGE="$ROOT/build/iso64-root"
die() { printf "%s\\n" "mkiso64: error: $*" >&2; exit 1; }

command -v xorriso >/dev/null 2>&1 || die "xorriso is required"
command -v grub-mkrescue >/dev/null 2>&1 || die "grub-mkrescue is required"
command -v mformat >/dev/null 2>&1 || die "mformat is required for the EFI FAT image (install mtools)"
[ -d /usr/lib/grub/i386-pc ] || die "GRUB BIOS modules are missing"
[ -d /usr/lib/grub/x86_64-efi ] || die "GRUB x86_64-EFI modules are missing (install grub-efi-amd64-bin)"
grub-file --is-x86-multiboot "$ROOT/build/kiwi64.boot" || die "build/kiwi64.boot is not Multiboot compatible"

rm -rf "$STAGE"
mkdir -p "$STAGE/boot/grub" "$(dirname "$OUT")"
cp "$ROOT/build/kiwi64.boot" "$STAGE/KIWI64.BOOT"
cp "$ROOT/build/compat-kjs.bundle" "$STAGE/COMPAT.K64B"
cat > "$STAGE/boot/grub/grub.cfg" <<'EOF'
set timeout=2
set default=0
serial --unit=0 --speed=115200
terminal_output --append serial
set gfxmode=1024x768x32,auto
set gfxpayload=keep
echo "Loading KIWI64 kernel and compatibility bundle..."
menuentry "KIWI64" {
    echo "Loading kernel......."
    multiboot /KIWI64.BOOT
    echo "Loading compatibility bundle......."
    module /COMPAT.K64B
    boot
}
EOF
grub-mkrescue -o "$OUT.tmp" "$STAGE"
REPORT=$(xorriso -indev "$OUT.tmp" -report_el_torito plain 2>&1) || die "cannot inspect ISO"
printf "%s\\n" "$REPORT" | grep -q BIOS || die "missing BIOS El Torito image"
printf "%s\\n" "$REPORT" | grep -q UEFI || die "missing UEFI El Torito image"
mv "$OUT.tmp" "$OUT"
printf "iso64: %s (BIOS + x86_64 UEFI)\\n" "$OUT"
