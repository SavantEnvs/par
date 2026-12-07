// Fuzz par_string_blocks: parsb_add_blocks parses a "--- name" delimited text
// buffer into named blocks; then the blocks are enumerated, looked up by a
// fuzz-supplied space-separated name list, and written back out.
// Input layout: [names_len byte][names...][block text...]
#define PAR_STRING_BLOCKS_IMPLEMENTATION
#include "par_string_blocks.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void sink(const char* line, void* user) {
    size_t* total = (size_t*) user;
    *total += strlen(line);
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) return -1;
    size_t nlen = data[0];
    if (nlen > size - 1) nlen = size - 1;
    char* names = (char*) malloc(nlen + 1);
    memcpy(names, data + 1, nlen);
    names[nlen] = 0;
    const char* text = (const char*) data + 1 + nlen;
    int tlen = (int)(size - 1 - nlen);

    parsb_options opts = { (nlen & 1) != 0 };
    parsb_context* ctx = parsb_create_context(opts);
    parsb_add_blocks(ctx, text, tlen);
    int n = parsb_get_num_blocks(ctx);
    size_t total = 0;
    for (int i = 0; i < n; i++) {
        const char* name; const char* body;
        parsb_get_block(ctx, i, &name, &body);
        total += strlen(name) + strlen(body);
    }
    const char* joined = parsb_get_blocks(ctx, names);
    if (joined) total += strlen(joined);
    parsb_write_blocks(ctx, sink, &total);
    parsb_destroy_context(ctx);
    free(names);
    return 0;
}
