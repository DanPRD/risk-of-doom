#pragma once

// maths utility
#define max(a, b) ({ __typeof__(a) _a = (a), _b = (b); _a > _b ? _a : _b; })
#define min(a, b) ({ __typeof__(a) _a = (a), _b = (b); _a < _b ? _a : _b; })
#define clamp(x, a, b) (((x) < (a)) ? (a) : (((x) > (b)) ? (b) : (x)))
#define inrange(x, lo, hi) (((x) <= (hi)) && ((x) >= (lo)))
#define vxs(x0,y0, x1,y1) ((x0)*(y1) - (x1)*(y0))
#define PointSide(px,py, x0,y0, x1,y1) vxs((x1)-(x0), (y1)-(y0), (px)-(x0), (py)-(y0))
#define ifnan(_x, _alt) ({ __typeof__(_x) __x = (_x); isnan(__x) ? (_alt) : __x; })
#define PI SDL_PI_F
#define TAU (PI*2.0f)
