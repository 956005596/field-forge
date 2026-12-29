#ifndef FF_BOUNDS_H
#define FF_BOUNDS_H
#include "ff_types.h"
typedef struct { float lo[3], hi[3]; } FFBounds;
int ff_bounds(const FFOp* ops, int count, FFBounds* out);
static inline float ff_span(const FFBounds* b) {
    return fmaxf(b->hi[0]-b->lo[0], fmaxf(b->hi[1]-b->lo[1], b->hi[2]-b->lo[2]));
}
#endif
