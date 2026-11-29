#!/bin/tcc -run
/* A C "script": compiled in memory each time it runs.
 *     ./script.c 10
 */
#include <stdio.h>
#include <stdlib.h>

static unsigned long long fib(int n)
{
    unsigned long long a = 0, b = 1;
    while (n--) {
        unsigned long long t = a + b;
        a = b;
        b = t;
    }
    return a;
}

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 20;
    for (int i = 0; i <= n; i++)
        printf("fib(%d) = %llu\n", i, fib(i));
    return 0;
}
