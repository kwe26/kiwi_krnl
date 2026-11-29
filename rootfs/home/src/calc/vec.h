#ifndef VEC_H
#define VEC_H
typedef struct { double x, y; } vec2;
vec2   vec_add(vec2 a, vec2 b);
double vec_len(vec2 v);
#endif
