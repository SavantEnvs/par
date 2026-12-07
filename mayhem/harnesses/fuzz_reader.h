// Tiny byte reader shared by the par harnesses: consumes fuzz bytes in order,
// returning zero once the input is exhausted.
#ifndef PAR_FUZZ_READER_H
#define PAR_FUZZ_READER_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

typedef struct { const uint8_t* p; size_t n; } fz_reader;

static uint8_t fz_u8(fz_reader* r) {
    if (!r->n) return 0;
    r->n--; return *r->p++;
}
static uint16_t fz_u16(fz_reader* r) { uint16_t v = fz_u8(r); return (uint16_t)(v | (fz_u8(r) << 8)); }
static uint32_t fz_u32(fz_reader* r) { uint32_t v = fz_u16(r); return v | ((uint32_t)fz_u16(r) << 16); }
// A finite float in [lo, hi], derived from 16 bits.
static float fz_float(fz_reader* r, float lo, float hi) {
    return lo + (hi - lo) * ((float)fz_u16(r) / 65535.0f);
}
#endif
