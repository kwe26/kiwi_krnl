#!/bin/sh
# Build a BIOS-bootable GRUB multiboot ISO for Kiwi.
# A bare grub-mkrescue executable is insufficient: its i386-pc modules
# must exist too. Validate the final El Torito record, not just exit status.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=${1:-"$ROOT/build/kiwi.iso"}
STAGE="$ROOT/build/iso-root"
GRUB_DIR=${GRUB_I386_PC_DIR:-}

die() { printf '%s\n' "mkiso: error: $*" >&2; exit 1; }

command -v xorriso >/dev/null 2>&1 || die "xorriso is required"
command -v grub-file >/dev/null 2>&1 || die "grub-file is required to validate the Multiboot kernel"
grub-file --is-x86-multiboot "$ROOT/build/kiwi.elf" || die "build/kiwi.elf is not a valid x86 Multiboot kernel"
if command -v grub-mkrescue >/dev/null 2>&1; then
    GRUB_MKRESCUE=grub-mkrescue
elif command -v grub2-mkrescue >/dev/null 2>&1; then
    GRUB_MKRESCUE=grub2-mkrescue
else
    die "grub-mkrescue is required (install GRUB BIOS support, e.g. grub-pc-bin)"
fi

if [ -z "$GRUB_DIR" ]; then
    for d in /usr/lib/grub/i386-pc /usr/lib/grub2/i386-pc /usr/local/lib/grub/i386-pc; do
        if [ -f "$d/cdboot.img" ] && [ -f "$d/biosdisk.mod" ]; then GRUB_DIR=$d; break; fi
    done
fi
[ -n "$GRUB_DIR" ] && [ -f "$GRUB_DIR/cdboot.img" ] && [ -f "$GRUB_DIR/biosdisk.mod" ] ||
    die "GRUB BIOS modules are missing. Install grub-pc-bin or set GRUB_I386_PC_DIR to a valid i386-pc module directory."

mkdir -p "$STAGE/boot/grub" "$(dirname "$OUT")"
cp "$ROOT/build/kiwi.elf" "$STAGE/KIWI.ELF"
cp "$ROOT/build/initrd.img" "$STAGE/INITRD.IMG"
cat > "$STAGE/boot/grub/grub.cfg" <<'EOF'
set timeout=2
set default=0

menuentry "Kiwi" {
    multiboot /KIWI.ELF
    module /INITRD.IMG
    boot
}
EOF

TMP_OUT="$OUT.tmp"
rm -f "$TMP_OUT"
trap 'rm -f "$TMP_OUT"' EXIT HUP INT TERM
"$GRUB_MKRESCUE" --directory "$GRUB_DIR" --output "$TMP_OUT" --volid KIWI "$STAGE"
REPORT=$(xorriso -indev "$TMP_OUT" -report_el_torito plain 2>&1) || die "could not inspect generated ISO"
printf '%s\n' "$REPORT" | grep -q 'El Torito boot img.*BIOS' || die "GRUB produced an ISO without a BIOS El Torito boot image"
mv -f "$TMP_OUT" "$OUT"
trap - EXIT HUP INT TERM
printf 'iso: %s (GRUB BIOS: %s)\n' "$OUT" "$GRUB_DIR"
