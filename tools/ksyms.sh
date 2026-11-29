#!/bin/sh
# Emit an assembly file with the kernel's function symbols, sorted by
# address, for symbolized stack traces on the blue screen (kernel/panic.c).
# usage: ksyms.sh kiwi0.elf > ksyms.S
nm -n "$1" | awk 'BEGIN { n = 0 }
$2 ~ /^[Tt]$/ && $3 !~ /^\./ { addr[n] = $1; name[n] = $3; n++ }
END {
    print "    .section .ksyms, \"a\""
    print "    .balign 4"
    print "    .global ksym_count, ksym_addr, ksym_name_off, ksym_names"
    print "ksym_count: .long " n
    print "ksym_addr:"
    for (i = 0; i < n; i++) print "    .long 0x" addr[i]
    print "ksym_name_off:"
    off = 0
    for (i = 0; i < n; i++) { print "    .long " off; off += length(name[i]) + 1 }
    print "ksym_names:"
    for (i = 0; i < n; i++) print "    .asciz \"" name[i] "\""
}'
