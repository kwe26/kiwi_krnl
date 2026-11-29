#!/bin/sh
# Build a Kiwi ISO. Prefer a real BIOS bootable multiboot ISO when GRUB exists.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=${1:-"$ROOT/build/kiwi.iso"}
TMP="$ROOT/build/iso-root"
mkdir -p "$TMP/grub" "$(dirname "$OUT")"
cp "$ROOT/build/kiwi.elf" "$TMP/KIWI.ELF"
cp "$ROOT/build/initrd.img" "$TMP/INITRD.IMG"
cat > "$TMP/grub/grub.cfg" <<'EOF'
set timeout=2
menuentry "Kiwi modern Windows 11-style" {
    multiboot /KIWI.ELF
    module /INITRD.IMG
    boot
}
EOF
if command -v grub-mkrescue >/dev/null 2>&1; then
    grub-mkrescue -o "$OUT" "$TMP"
elif command -v grub2-mkrescue >/dev/null 2>&1; then
    grub2-mkrescue -o "$OUT" "$TMP"
else
    # Readable ISO9660 fallback; BIOS bootability requires grub-mkrescue.
    python3 "$ROOT/tools/mkiso.py" --kernel "$ROOT/build/kiwi.elf" --initrd "$ROOT/build/initrd.img" --output "$OUT"
fi
printf 'iso: %s\n' "$OUT"
