// Fuzz par_shapes_create_lsystem: the L-system program parser (two strtok
// passes over "command argument" pairs, rule/weight parsing) and the turtle
// interpreter that instances tubes, connects them, merges and welds.
// byte0 -> slices, byte1 -> maxdepth, rest -> NUL-terminated program text.
#define PAR_SHAPES_IMPLEMENTATION
#include "par_shapes.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 2) return -1;
    // The template tube is par_shapes_create_cylinder(slices, 1), which by its
    // own contract (par_shapes.h: "if (slices < 3 || stacks < 1) return 0")
    // only produces a mesh for slices >= 3; map the byte into that range.
    int slices = 3 + data[0] % 30;
    int maxdepth = 1 + data[1] % 8;
    size_t len = size - 2;
    if (len > 4096) return -1;
    char* program = (char*) malloc(len + 1);
    memcpy(program, data + 2, len);
    program[len] = 0;
    // Weighted rule choice uses rand(): reseed so each input is deterministic.
    srand(1);
    par_shapes_mesh* mesh = par_shapes_create_lsystem(program, slices, maxdepth);
    if (mesh) {
        float aabb[6];
        if (mesh->npoints > 0) par_shapes_compute_aabb(mesh, aabb);
        par_shapes_free_mesh(mesh);
    }
    free(program);
    return 0;
}
