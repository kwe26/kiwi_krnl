/* hello.c - build and run inside Kiwi:
 *     cc -o hello hello.c && ./hello
 */
#include <stdio.h>
#include <sys/utsname.h>

int main(int argc, char **argv)
{
    struct utsname u;
    uname(&u);
    printf("Hello from C on %s %s (%s)!\n", u.sysname, u.release, u.machine);
    for (int i = 1; i < argc; i++)
        printf("  argv[%d] = %s\n", i, argv[i]);
    return 0;
}
