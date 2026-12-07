// Fuzz the par_shapes generators (parametric surfaces, platonic solids, disk,
// rock, subdivided sphere) with fuzz-chosen tessellation levels, including
// out-of-range ones, followed by a fuzz-chosen sequence of mesh operations.
#define PAR_SHAPES_IMPLEMENTATION
#include "par_shapes.h"
#include "fuzz_reader.h"
#include <stdlib.h>

static par_shapes_mesh* make_shape(fz_reader* r) {
    int kind = fz_u8(r) % 18;
    // Small signed tessellation levels: -2..40 (out-of-range values must be
    // rejected by the generators themselves).
    int slices = (int)(fz_u8(r) % 43) - 2;
    int stacks = (int)(fz_u8(r) % 43) - 2;
    float radius = fz_float(r, -2.0f, 2.0f);
    float center[3], normal[3];
    for (int i = 0; i < 3; i++) center[i] = fz_float(r, -10.0f, 10.0f);
    for (int i = 0; i < 3; i++) normal[i] = fz_float(r, -1.0f, 1.0f);
    switch (kind) {
    case 0: return par_shapes_create_cylinder(slices, stacks);
    case 1: return par_shapes_create_cone(slices, stacks);
    case 2: return par_shapes_create_parametric_disk(slices, stacks);
    // Torus radius must lie in [0.1, 1.0] (asserted at par_shapes.h:399-400).
    case 3: return par_shapes_create_torus(slices, stacks, 0.1f + (radius + 2.0f) / 4.0f * 0.9f);
    case 4: return par_shapes_create_parametric_sphere(slices, stacks);
    case 5: return par_shapes_create_subdivided_sphere(slices % 4 < 0 ? 0 : slices % 4);
    case 6: return par_shapes_create_klein_bottle(slices, stacks);
    // Trefoil radius must lie in [0.5, 3.0] (asserted at par_shapes.h:431-432).
    case 7: return par_shapes_create_trefoil_knot(slices, stacks, 0.5f + (radius + 2.0f) / 4.0f * 2.5f);
    case 8: return par_shapes_create_hemisphere(slices, stacks);
    case 9: return par_shapes_create_plane(slices, stacks);
    case 10: return par_shapes_create_icosahedron();
    case 11: return par_shapes_create_dodecahedron();
    case 12: return par_shapes_create_octahedron();
    case 13: return par_shapes_create_tetrahedron();
    case 14: return par_shapes_create_cube();
    case 15: return par_shapes_create_disk(radius, slices, center, normal);
    case 16: return par_shapes_create_rock(slices, stacks % 4 < 0 ? 0 : stacks % 4);
    default: return par_shapes_create_empty();
    }
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fz_reader r = { data, size };
    srand(1);
    par_shapes_mesh* m = make_shape(&r);
    if (!m) return 0;
    for (int step = 0; step < 6 && r.n; step++) {
        int op = fz_u8(&r) % 10;
        switch (op) {
        case 0: {
            // weld computes the mesh's AABB unconditionally (par_shapes.h:1824),
            // which needs at least one point, like par_shapes_compute_aabb.
            if (m->npoints == 0) break;
            par_shapes_mesh* w = par_shapes_weld(m, fz_float(&r, 0.0f, 0.5f), 0);
            par_shapes_free_mesh(m);
            m = w;
            break;
        }
        case 1:
            par_shapes_unweld(m, fz_u8(&r) & 1);
            break;
        case 2:
            par_shapes_compute_normals(m);
            break;
        case 3: {
            if (m->ntriangles > 0) {
                int start = fz_u16(&r) % m->ntriangles;
                // nfaces == 0 means "all faces" (par_shapes.h:891), which is
                // only in range from face 0; use an explicit count of 1..rest.
                int count = 1 + fz_u16(&r) % (m->ntriangles - start);
                par_shapes_invert(m, start, count);
            }
            break;
        }
        case 4: {
            par_shapes_mesh* c = par_shapes_clone(m, 0);
            par_shapes_translate(c, fz_float(&r, -5, 5), fz_float(&r, -5, 5), fz_float(&r, -5, 5));
            par_shapes_merge_and_free(m, c);
            break;
        }
        case 5:
            par_shapes_remove_degenerate(m, fz_float(&r, 0.0f, 0.1f));
            break;
        case 6: {
            float axis[3] = { fz_float(&r, -1, 1), fz_float(&r, -1, 1), fz_float(&r, -1, 1) };
            par_shapes_rotate(m, fz_float(&r, -7, 7), axis);
            break;
        }
        case 7:
            par_shapes_scale(m, fz_float(&r, -3, 3), fz_float(&r, -3, 3), fz_float(&r, -3, 3));
            break;
        case 8: {
            par_shapes_mesh* o = make_shape(&r);
            if (o) par_shapes_merge_and_free(m, o);
            break;
        }
        default: {
            float aabb[6];
            if (m->npoints > 0) par_shapes_compute_aabb(m, aabb);
            break;
        }
        }
        if (!m) return 0;
    }
    par_shapes_free_mesh(m);
    return 0;
}
