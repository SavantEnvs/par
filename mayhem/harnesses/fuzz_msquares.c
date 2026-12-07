// Fuzz par_msquares: marching-squares mesh generation from a fuzz-supplied
// image (color, color_multi, grayscale, grayscale_multi), then boundary
// extraction on every returned mesh.
// Header: mode, cellsize, cols, rows, bpp, flags, color(4), threshold(2);
// the rest is the pixel buffer (zero-padded to width*height*bpp).
#define PAR_MSQUARES_IMPLEMENTATION
#include "par_msquares.h"
#include "fuzz_reader.h"
#include <stdlib.h>

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 12) return -1;
    fz_reader r = { data, size };
    int mode = fz_u8(&r) % 4;
    int cellsize = 1 + fz_u8(&r) % 8;
    // width/height are multiples of cellsize, as the API requires.
    int width = cellsize * (1 + fz_u8(&r) % 16);
    int height = cellsize * (1 + fz_u8(&r) % 16);
    int bpp = 1 + fz_u8(&r) % 4;
    int flags = fz_u8(&r);
    uint32_t color = fz_u32(&r);
    float threshold = fz_float(&r, 0.0f, 1.0f);
    // Flag preconditions documented in par_msquares.h.
    if ((flags & PAR_MSQUARES_SNAP) &&
        !((flags & PAR_MSQUARES_HEIGHTS) && (flags & PAR_MSQUARES_DUAL))) return -1;
    if ((flags & PAR_MSQUARES_CONNECT) && !(flags & PAR_MSQUARES_HEIGHTS)) return -1;
    if ((flags & PAR_MSQUARES_CLEAN) && (flags & PAR_MSQUARES_SIMPLIFY)) return -1;
    // HEIGHTS on a color image takes Z from the alpha byte, so it needs bpp 4
    // (asserted in color_height, par_msquares.h:446, and color_multi :1409).
    if (mode < 2 && (flags & PAR_MSQUARES_HEIGHTS) && bpp != 4) return -1;
    // SNAP, INVERT and DUAL are not supported with color_multi (:1412-1417).
    if (mode == 1 &&
        (flags & (PAR_MSQUARES_SNAP | PAR_MSQUARES_INVERT | PAR_MSQUARES_DUAL))) return -1;

    size_t npix = (size_t) width * height;
    par_msquares_meshlist* ml = 0;
    if (mode < 2) {
        par_byte* img = (par_byte*) calloc(npix * bpp, 1);
        size_t take = r.n < npix * bpp ? r.n : npix * bpp;
        memcpy(img, r.p, take);
        if (mode == 0)
            ml = par_msquares_color(img, width, height, cellsize, color, bpp, flags);
        else
            ml = par_msquares_color_multi(img, width, height, cellsize, bpp, flags);
        free(img);
    } else {
        float* img = (float*) calloc(npix, sizeof(float));
        for (size_t i = 0; i < npix && r.n; i++) img[i] = fz_u8(&r) / 255.0f;
        if (mode == 2) {
            ml = par_msquares_grayscale(img, width, height, cellsize, threshold, flags);
        } else {
            float thresholds[4];
            int nt = 1 + (color & 3);
            for (int i = 0; i < nt; i++) thresholds[i] = ((color >> (8 * i)) & 0xff) / 255.0f;
            ml = par_msquares_grayscale_multi(img, width, height, cellsize, thresholds, nt, flags);
        }
        free(img);
    }
    if (!ml) return 0;
    int count = par_msquares_get_count(ml);
    for (int i = 0; i < count; i++) {
        par_msquares_mesh const* mesh = par_msquares_get_mesh(ml, i);
        if (!mesh) continue;
        par_msquares_boundary* b = par_msquares_extract_boundary(mesh);
        if (b) par_msquares_free_boundary(b);
    }
    par_msquares_free(ml);
    return 0;
}
