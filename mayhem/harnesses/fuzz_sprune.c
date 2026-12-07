// Fuzz par_sprune: sweep-and-prune broad phase over fuzz-supplied AABBs
// (par_sprune_overlap), an incremental update after moving the boxes
// (par_sprune_update), and culling (par_sprune_cull).
#define PAR_SPRUNE_IMPLEMENTATION
#include "par_sprune.h"
#include "fuzz_reader.h"
#include <stdlib.h>

static void fill_box(fz_reader* r, float* box) {
    float x0 = fz_float(r, -100, 100), x1 = fz_float(r, -100, 100);
    float y0 = fz_float(r, -100, 100), y1 = fz_float(r, -100, 100);
    // AABBs are (minx, miny, maxx, maxy).
    box[0] = x0 < x1 ? x0 : x1; box[2] = x0 < x1 ? x1 : x0;
    box[1] = y0 < y1 ? y0 : y1; box[3] = y0 < y1 ? y1 : y0;
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 2) return -1;
    fz_reader r = { data, size };
    int n = 1 + fz_u8(&r) % 128;
    int moves = fz_u8(&r) % 4;
    float* boxes = (float*) malloc(sizeof(float) * 4 * n);
    for (int i = 0; i < n; i++) fill_box(&r, boxes + 4 * i);
    par_sprune_context* ctx = par_sprune_overlap(boxes, n, 0);
    volatile int sum = 0;
    for (int i = 0; i < ctx->ncollision_pairs * 2; i++) sum += ctx->collision_pairs[i];
    for (int m = 0; m < moves && r.n; m++) {
        int k = fz_u8(&r) % n;
        fill_box(&r, boxes + 4 * k);
        par_sprune_update(ctx);
        for (int i = 0; i < ctx->ncollision_pairs * 2; i++) sum += ctx->collision_pairs[i];
    }
    par_sprune_cull(ctx);
    for (int i = 0; i < ctx->nculled; i++) sum += ctx->culled[i];
    par_sprune_free_context(ctx);
    free(boxes);
    return 0;
}
