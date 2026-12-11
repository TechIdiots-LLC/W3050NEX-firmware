/* pmtiles_reader.h -- minimal PMTiles v3 reader for the DMH-W3050NEX map.
 *
 * Byte-range reader: keeps the archive on disk (FILE*) and reads only the
 * header, the directory, and the specific tiles requested -- so a big .pmtiles
 * on USB costs almost no RAM. Matches protomaps/PMTiles spec v3 exactly
 * (header @ offset 0, Hilbert tile ids, gzip'd varint directories).
 *
 * Dependency: stb_image.h must be included (for declarations) BEFORE this
 * header; the single translation unit that compiles the program must define
 * STB_IMAGE_IMPLEMENTATION once. We use stbi_zlib_decode_noheader_buffer() to
 * inflate the (gzip) directory -- no zlib/miniz needed.
 *
 * Tiles in our archives are tile_type=PNG, tile_compression=NONE (raw PNG
 * bytes), internal_compression=GZIP (directory). pmt_get_tile() returns the
 * raw tile bytes; the caller decodes with stbi_load_from_memory().
 */
#ifndef PMTILES_READER_H
#define PMTILES_READER_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* Raw-DEFLATE inflate, provided by stb_image.h. We only forward-declare it so
 * this header never re-includes (and re-compiles) the stb implementation. The
 * TU that compiles the program must include third_party/stb_image.h and define
 * STB_IMAGE_IMPLEMENTATION in exactly one TU. (Multiple identical extern
 * declarations are legal, so this is compatible with stb's own prototype.) */
extern int stbi_zlib_decode_noheader_buffer(char *obuffer, int olen,
                                            const char *ibuffer, int ilen);

typedef struct { uint64_t tile_id, offset; uint32_t length, run_length; } PmtEntry;

typedef struct {
    FILE *f;
    /* header fields we use */
    uint64_t root_offset, root_length;
    uint64_t leaf_dir_offset, leaf_dir_length;
    uint64_t tile_data_offset;
    uint8_t  internal_compression;   /* 1=NONE 2=GZIP */
    uint8_t  tile_compression;       /* 1=NONE */
    uint8_t  tile_type;              /* 2=PNG */
    uint8_t  min_zoom, max_zoom;
    int32_t  min_lon_e7, min_lat_e7, max_lon_e7, max_lat_e7;
    uint8_t  center_zoom; int32_t center_lon_e7, center_lat_e7;
    /* loaded + inflated root directory */
    PmtEntry *root; int root_n;
} PmtReader;

/* ---- little helpers -------------------------------------------------- */

static uint64_t pmt__u64(const unsigned char *b){
    uint64_t v = 0; for (int i = 7; i >= 0; i--) v = (v << 8) | b[i]; return v;
}
static int32_t pmt__i32(const unsigned char *b){
    uint32_t v = (uint32_t)b[0] | ((uint32_t)b[1]<<8) | ((uint32_t)b[2]<<16) | ((uint32_t)b[3]<<24);
    return (int32_t)v;
}
static uint64_t pmt__varint(const unsigned char *b, size_t len, size_t *p){
    uint64_t r = 0; int shift = 0;
    while (*p < len){ unsigned char c = b[(*p)++]; r |= (uint64_t)(c & 0x7f) << shift;
        if (!(c & 0x80)) break; shift += 7; }
    return r;
}

/* gunzip a buffer using stb's raw inflate. gz layout: 10-byte header (+opt
 * fields) + deflate + 8-byte trailer whose last 4 bytes are the LE size. */
static unsigned char *pmt__gunzip(const unsigned char *gz, size_t n, size_t *outlen){
    if (n < 18 || gz[0]!=0x1f || gz[1]!=0x8b || gz[2]!=0x08) return NULL;
    unsigned flg = gz[3]; size_t h = 10;
    if (flg & 4){ if (h+2>n) return NULL; unsigned xl = gz[h] | (gz[h+1]<<8); h += 2 + xl; }
    if (flg & 8){ while (h<n && gz[h]) h++; h++; }          /* FNAME */
    if (flg & 16){ while (h<n && gz[h]) h++; h++; }         /* FCOMMENT */
    if (flg & 2) h += 2;                                    /* FHCRC */
    if (h + 8 > n) return NULL;
    size_t isize = (size_t)gz[n-4] | ((size_t)gz[n-3]<<8) | ((size_t)gz[n-2]<<16) | ((size_t)gz[n-1]<<24);
    if (isize == 0) isize = 1;
    unsigned char *out = (unsigned char*)malloc(isize);
    if (!out) return NULL;
    int got = stbi_zlib_decode_noheader_buffer((char*)out, (int)isize,
                                               (const char*)(gz + h), (int)(n - h - 8));
    if (got < 0){ free(out); return NULL; }
    *outlen = (size_t)got; return out;
}

/* read `len` bytes at absolute `off` into a fresh malloc buffer */
static unsigned char *pmt__read(PmtReader *r, uint64_t off, uint32_t len){
    if (fseeko(r->f, (off_t)off, SEEK_SET) != 0) return NULL;
    unsigned char *b = (unsigned char*)malloc(len ? len : 1);
    if (!b) return NULL;
    if (fread(b, 1, len, r->f) != len){ free(b); return NULL; }
    return b;
}

/* parse an (already-inflated) directory buffer into entries */
static PmtEntry *pmt__parse_dir(const unsigned char *b, size_t len, int *count){
    size_t p = 0;
    uint64_t n = pmt__varint(b, len, &p);
    if (n == 0 || n > 50000000){ *count = 0; return NULL; }
    PmtEntry *e = (PmtEntry*)calloc((size_t)n, sizeof(PmtEntry));
    if (!e){ *count = 0; return NULL; }
    uint64_t last = 0;
    for (uint64_t i = 0; i < n; i++){ last += pmt__varint(b, len, &p); e[i].tile_id = last; }
    for (uint64_t i = 0; i < n; i++) e[i].run_length = (uint32_t)pmt__varint(b, len, &p);
    for (uint64_t i = 0; i < n; i++) e[i].length     = (uint32_t)pmt__varint(b, len, &p);
    for (uint64_t i = 0; i < n; i++){
        uint64_t v = pmt__varint(b, len, &p);
        if (i > 0 && v == 0) e[i].offset = e[i-1].offset + e[i-1].length;
        else                 e[i].offset = v - 1;
    }
    *count = (int)n; return e;
}

/* Hilbert tile id -- replicates pmtiles.tile.zxy_to_tileid EXACTLY */
static void pmt__rotate(int64_t nsz, int64_t *x, int64_t *y, int64_t rx, int64_t ry){
    if (ry == 0){ if (rx != 0){ *x = nsz-1-*x; *y = nsz-1-*y; } int64_t t=*x; *x=*y; *y=t; }
}
static uint64_t pmt_zxy_to_tileid(int z, int64_t x, int64_t y){
    uint64_t acc = (((uint64_t)1 << (z*2)) - 1) / 3;
    for (int a = z - 1; a >= 0; a--){
        int64_t s = (int64_t)1 << a;
        int64_t rx = s & x, ry = s & y;
        acc += (uint64_t)((3*rx) ^ ry) << a;
        pmt__rotate(s, &x, &y, rx, ry);
    }
    return acc;
}

/* binary search a directory; mirrors pmtiles.tile.find_tile (returns index) */
static int pmt__find(const PmtEntry *e, int n, uint64_t tid){
    int m = 0, hi = n - 1;
    while (m <= hi){
        int k = (hi + m) >> 1;
        if (tid > e[k].tile_id) m = k + 1;
        else if (tid < e[k].tile_id) hi = k - 1;
        else return k;
    }
    if (hi >= 0){
        if (e[hi].run_length == 0) return hi;                 /* leaf pointer */
        if (tid - e[hi].tile_id < e[hi].run_length) return hi;/* inside a run  */
    }
    return -1;
}

/* ---- public API ------------------------------------------------------ */

static PmtReader *pmt_open(const char *path){
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    unsigned char hdr[127];
    if (fread(hdr, 1, 127, f) != 127){ fclose(f); return NULL; }
    if (memcmp(hdr, "PMTiles", 7) != 0 || hdr[7] != 0x03){ fclose(f); return NULL; }
    PmtReader *r = (PmtReader*)calloc(1, sizeof(PmtReader));
    if (!r){ fclose(f); return NULL; }
    r->f = f;
    r->root_offset      = pmt__u64(hdr + 8);
    r->root_length      = pmt__u64(hdr + 16);
    r->leaf_dir_offset  = pmt__u64(hdr + 40);
    r->leaf_dir_length  = pmt__u64(hdr + 48);
    r->tile_data_offset = pmt__u64(hdr + 56);
    r->internal_compression = hdr[97];
    r->tile_compression     = hdr[98];
    r->tile_type            = hdr[99];
    r->min_zoom = hdr[100]; r->max_zoom = hdr[101];
    r->min_lon_e7 = pmt__i32(hdr + 102); r->min_lat_e7 = pmt__i32(hdr + 106);
    r->max_lon_e7 = pmt__i32(hdr + 110); r->max_lat_e7 = pmt__i32(hdr + 114);
    r->center_zoom = hdr[118];
    r->center_lon_e7 = pmt__i32(hdr + 119); r->center_lat_e7 = pmt__i32(hdr + 123);

    unsigned char *raw = pmt__read(r, r->root_offset, (uint32_t)r->root_length);
    if (!raw){ fclose(f); free(r); return NULL; }
    unsigned char *dir; size_t dirlen;
    if (r->internal_compression == 2){ dir = pmt__gunzip(raw, r->root_length, &dirlen); free(raw); }
    else { dir = raw; dirlen = r->root_length; }
    if (!dir){ fclose(f); free(r); return NULL; }
    r->root = pmt__parse_dir(dir, dirlen, &r->root_n);
    free(dir);
    if (!r->root){ fclose(f); free(r); return NULL; }
    return r;
}

/* get the raw bytes of tile z/x/y. returns 1 and sets *out (caller frees) +
 * *outlen on success; 0 if the tile is absent. Follows leaf directories. */
static int pmt_get_tile(PmtReader *r, int z, int x, int y,
                        unsigned char **out, uint32_t *outlen){
    uint64_t tid = pmt_zxy_to_tileid(z, (int64_t)x, (int64_t)y);
    PmtEntry *dir = r->root; int dn = r->root_n; PmtEntry *owned = NULL;
    for (int depth = 0; depth < 4; depth++){
        int idx = pmt__find(dir, dn, tid);
        if (idx < 0){ free(owned); return 0; }
        PmtEntry e = dir[idx];
        if (e.run_length == 0){                     /* descend into a leaf dir */
            unsigned char *lraw = pmt__read(r, r->leaf_dir_offset + e.offset, e.length);
            if (!lraw){ free(owned); return 0; }
            unsigned char *ld; size_t ll;
            if (r->internal_compression == 2){ ld = pmt__gunzip(lraw, e.length, &ll); free(lraw); }
            else { ld = lraw; ll = e.length; }
            if (!ld){ free(owned); return 0; }
            int cnt; PmtEntry *nd = pmt__parse_dir(ld, ll, &cnt); free(ld);
            free(owned); owned = nd; dir = nd; dn = cnt;
            if (!nd) return 0;
            continue;
        }
        unsigned char *td = pmt__read(r, r->tile_data_offset + e.offset, e.length);
        free(owned);
        if (!td) return 0;
        *out = td; *outlen = e.length; return 1;
    }
    free(owned); return 0;
}

static void pmt_close(PmtReader *r){
    if (!r) return;
    if (r->f) fclose(r->f);
    free(r->root); free(r);
}

#endif /* PMTILES_READER_H */
