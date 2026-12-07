// Fuzz par_streamlines: polyline triangulation with joins/miters
// (parsl_mesh_from_lines) and Bezier tessellation of chained cubic/quadratic
// curves (parsl_mesh_from_curves_cubic / _quadratic), with fuzz-chosen config
// flags, u-modes, thickness, miter limit and flatness.
#define PAR_STREAMLINES_IMPLEMENTATION
#include "par_streamlines.h"
#include "fuzz_reader.h"
#include <stdlib.h>

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 8) return -1;
    fz_reader r = { data, size };
    int mode = fz_u8(&r) % 3;
    parsl_config cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.thickness = fz_float(&r, 0.0f, 20.0f);
    cfg.flags = fz_u8(&r) & 0x1f;
    cfg.u_mode = (parsl_u_mode)(fz_u8(&r) % 4);
    cfg.curves_max_flatness = fz_float(&r, 0.05f, 5.0f);
    cfg.miter_limit = fz_float(&r, 0.0f, 10.0f);

    int nspines = 1 + fz_u8(&r) % 8;
    uint16_t lengths[8];
    uint32_t total = 0;
    for (int i = 0; i < nspines; i++) {
        int k = fz_u8(&r) % 8;
        // Vertex counts required per spine (par_streamlines.h): lines need
        // >= 2, cubic 4 + 2(n-1), quadratic 3 + 2(n-1).
        lengths[i] = mode == 0 ? 2 + k : mode == 1 ? 4 + 2 * k : 3 + 2 * k;
        total += lengths[i];
    }
    parsl_position* verts = (parsl_position*) malloc(sizeof(parsl_position) * total);
    for (uint32_t i = 0; i < total; i++) {
        verts[i].x = fz_float(&r, -100.0f, 100.0f);
        verts[i].y = fz_float(&r, -100.0f, 100.0f);
    }
    parsl_spine_list spines;
    spines.num_vertices = total;
    spines.num_spines = (uint16_t) nspines;
    spines.vertices = verts;
    spines.spine_lengths = lengths;
    spines.closed = fz_u8(&r) & 1;

    parsl_context* ctx = parsl_create_context(cfg);
    parsl_mesh* mesh = mode == 0 ? parsl_mesh_from_lines(ctx, spines)
                     : mode == 1 ? parsl_mesh_from_curves_cubic(ctx, spines)
                                 : parsl_mesh_from_curves_quadratic(ctx, spines);
    volatile uint32_t sum = 0;
    if (mesh) {
        uint32_t nidx = mesh->num_triangles * ((cfg.flags & PARSL_FLAG_WIREFRAME) ? 4 : 3);
        for (uint32_t i = 0; i < nidx; i++) sum += mesh->triangle_indices[i];
    }
    parsl_destroy_context(ctx);
    free(verts);
    return 0;
}
