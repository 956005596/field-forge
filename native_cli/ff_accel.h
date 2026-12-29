#ifndef FF_ACCEL_H
#define FF_ACCEL_H
#include "ff_types.h"

// A leaf runs the unmodified interpreter on [first,first+count). Interiors
// have count=0; their left child follows immediately, first indexes the right.
typedef struct {
    float center[3], half[3], inv_growth[3];
    int first, count;
} FFDistanceNode;

// One read-only spatial index per compiled pose. NULL means use the full
// interpreter (small scenes, unsupported bounds or allocation failure).
// The output program aliases ops or memory owned by the returned allocation.
FFDistanceNode* ff_distance_tree(const FFOp* ops, int n_ops, const FFOp** program);
void ff_distance_tree_stats(const FFDistanceNode* tree, int* out_nodes, int* out_ops_end);
#endif
