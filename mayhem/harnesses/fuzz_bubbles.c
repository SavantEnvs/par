// Fuzz par_bubbles: hierarchical circle packing (hpack_circle / hpack_local)
// from a fuzz-derived tree, flat packing from fuzz radii (pack), and the
// query APIs (cull, pick, maxdepth, depth, children, LCA, enclose_disks).
#define PAR_BUBBLES_IMPLEMENTATION
#include "par_bubbles.h"
#include "fuzz_reader.h"
#include <stdlib.h>

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 2) return -1;
    fz_reader r = { data, size };
    int mode = fz_u8(&r) % 3;
    int n = 1 + fz_u8(&r) % 200;
    if (mode == 2) {
        double* radii = (double*) malloc(sizeof(double) * n);
        for (int i = 0; i < n; i++) radii[i] = 0.01 + fz_u16(&r) / 1000.0;
        par_bubbles_t* b = par_bubbles_pack(radii, n);
        if (b) {
            double disk[3];
            par_bubbles_enclose_disks(b->xyr, b->count, disk);
            par_bubbles_free_result(b);
        }
        free(radii);
        return 0;
    }
    // Tree contract (par_bubbles.h): nodes[0] is the root and each node's
    // parent index is smaller than its own; derive parents to satisfy it.
    int32_t* nodes = (int32_t*) malloc(sizeof(int32_t) * n);
    nodes[0] = 0;
    for (int i = 1; i < n; i++) nodes[i] = fz_u8(&r) % i;
    par_bubbles_t* b = mode == 0
        ? par_bubbles_hpack_circle(nodes, n, 1.0 + fz_u8(&r))
        : par_bubbles_hpack_local(nodes, n);
    if (b) {
        int32_t maxdepth, leaf;
        par_bubbles_get_maxdepth(b, &maxdepth, &leaf);
        int a = fz_u8(&r) % n, c = fz_u8(&r) % n;
        par_bubbles_get_depth(b, a);
        par_bubbles_lowest_common_ancestor(b, a, c);
        int32_t* children; int32_t nchildren;
        par_bubbles_get_children(b, a, &children, &nchildren);
        par_bubbles_get_parent(b, c);
        double x = fz_float(&r, -2, 2), y = fz_float(&r, -2, 2);
        if (mode == 0) {
            par_bubbles_pick(b, x, y);
            double aabb[4] = { x, y, x + fz_float(&r, 0, 3), y + fz_float(&r, 0, 3) };
            par_bubbles_t* culled = par_bubbles_cull(b, aabb, fz_float(&r, 0, 0.1f), 0);
            if (culled) par_bubbles_free_result(culled);
            double box[4];
            par_bubbles_compute_aabb(b, box);
        } else {
            par_bubbles_pick_local(b, x, y, a, fz_float(&r, 0, 0.1f));
        }
        par_bubbles_free_result(b);
    }
    free(nodes);
    return 0;
}
