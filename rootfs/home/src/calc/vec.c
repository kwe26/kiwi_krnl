#include <math.h>
#include "vec.h"
vec2 vec_add(vec2 a, vec2 b) { vec2 r = { a.x + b.x, a.y + b.y }; return r; }
double vec_len(vec2 v) { return sqrt(v.x * v.x + v.y * v.y); }
