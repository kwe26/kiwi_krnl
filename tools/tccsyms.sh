#!/bin/sh
# List every global symbol libc.a defines, as TCCSYM(name) lines, so that
# programs run with "tcc -run" link against tcc's own libc in memory.
# usage: tccsyms.sh libc.a > kiwi_syms.h
nm -g --defined-only "$1" 2>/dev/null |
    awk 'NF == 3 && $2 ~ /^[TDBRCV]$/ && $3 !~ /^(__x86|_start$|__libc_main$)/ { print $3 }' |
    sort -u | sed 's/.*/TCCSYM(&)/'
