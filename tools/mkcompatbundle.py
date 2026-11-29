#!/usr/bin/env python3
"""Build the raw x64 compatibility module.

K64B layout: magic, ELF length, file count, ELF32 KJS, then raw path/data
entries.  It intentionally avoids the production initrd's compression so the
early x64 compatibility loader can consume it without importing the i386
ramfs/compression stack.
"""
import os, struct, sys

def files(root):
    for base, dirs, names in os.walk(root):
        dirs.sort()
        for name in sorted(names):
            host = os.path.join(base, name)
            path = "/" + os.path.relpath(host, root).replace(os.sep, "/")
            with open(host, "rb") as f:
                yield path.encode(), f.read()

def main():
    if len(sys.argv) != 4:
        raise SystemExit("usage: mkcompatbundle.py <kjs-elf> <root> <output>")
    elf = open(sys.argv[1], "rb").read()
    entries = list(files(sys.argv[2]))
    with open(sys.argv[3], "wb") as out:
        out.write(b"K64B")
        out.write(struct.pack("<II", len(elf), len(entries)))
        out.write(elf)
        for path, data in entries:
            if len(path) > 65535:
                raise SystemExit("path too long")
            out.write(struct.pack("<HI", len(path), len(data)))
            out.write(path)
            out.write(data)
    print(f"mkcompatbundle: {len(entries)} files, {len(elf) // 1024} KB ELF, "
          f"{os.path.getsize(sys.argv[3]) // 1024} KB raw")

if __name__ == "__main__":
    main()
