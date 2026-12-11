/* pmt_hosttest.c -- host-side validation of pmtiles_reader.h.
 * Opens a .pmtiles, prints the header, extracts the requested z/x/y tiles,
 * decodes each PNG with stb_image, and writes the raw tile bytes to <outdir>
 * so they can be md5-compared against the Python pmtiles reader.
 *
 *   gcc -O2 -o pmt_hosttest pmt_hosttest.c -lm
 *   ./pmt_hosttest file.pmtiles outdir 5/9/11 7/38/47 9/154/189 ...
 */
#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdlib.h>
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"
#include "pmtiles_reader.h"

int main(int argc, char **argv){
    if (argc < 3){ fprintf(stderr, "usage: %s file.pmtiles outdir z/x/y...\n", argv[0]); return 2; }
    PmtReader *r = pmt_open(argv[1]);
    if (!r){ fprintf(stderr, "pmt_open failed\n"); return 1; }
    printf("header: zoom %d-%d  tile_type=%d tile_comp=%d int_comp=%d  root_n=%d  tile_data_off=%llu\n",
           r->min_zoom, r->max_zoom, r->tile_type, r->tile_compression, r->internal_compression,
           r->root_n, (unsigned long long)r->tile_data_offset);
    printf("bounds e7: lon[%d..%d] lat[%d..%d]  center z%d %d,%d\n",
           r->min_lon_e7, r->max_lon_e7, r->min_lat_e7, r->max_lat_e7,
           r->center_zoom, r->center_lon_e7, r->center_lat_e7);

    int fails = 0;
    for (int i = 3; i < argc; i++){
        int z, x, y;
        if (sscanf(argv[i], "%d/%d/%d", &z, &x, &y) != 3){ printf("bad arg %s\n", argv[i]); continue; }
        uint64_t tid = pmt_zxy_to_tileid(z, x, y);
        unsigned char *buf = NULL; uint32_t len = 0;
        if (!pmt_get_tile(r, z, x, y, &buf, &len)){
            printf("z%d/%d/%d tid=%llu : MISSING\n", z, x, y, (unsigned long long)tid); fails++; continue;
        }
        int w = 0, h = 0, c = 0;
        unsigned char *px = stbi_load_from_memory(buf, (int)len, &w, &h, &c, 4);
        printf("z%d/%d/%d tid=%llu : %u bytes  decode=%s %dx%d (src c%d)\n",
               z, x, y, (unsigned long long)tid, len, px ? "OK" : "FAIL", w, h, c);
        if (!px) fails++;
        char op[600]; snprintf(op, sizeof op, "%s/h_%d_%d_%d.png", argv[2], z, x, y);
        FILE *o = fopen(op, "wb"); if (o){ fwrite(buf, 1, len, o); fclose(o); }
        if (px) stbi_image_free(px);
        free(buf);
    }
    /* a tile well outside the New England bbox should be absent */
    unsigned char *b; uint32_t l;
    printf("out-of-area z9/0/0: %s\n", pmt_get_tile(r, 9, 0, 0, &b, &l) ? "FOUND(unexpected)" : "correctly MISSING");

    pmt_close(r);
    printf(fails ? "RESULT: %d failure(s)\n" : "RESULT: all requested tiles OK\n", fails);
    return fails ? 1 : 0;
}
