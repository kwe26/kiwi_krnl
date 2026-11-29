/* A multi-file build with a static library:
 *     cc -c vec.c && ar rcs libvec.a vec.o
 *     cc -o vecdemo main.c -L. -lvec -lm && ./vecdemo
 */
#include <stdio.h>
#include "vec.h"
int main(void)
{
    vec2 a = { 3, 0 }, b = { 0, 4 };
    vec2 c = vec_add(a, b);
    printf("|(%g, %g)| = %g\n", c.x, c.y, vec_len(c));
    return 0;
}
