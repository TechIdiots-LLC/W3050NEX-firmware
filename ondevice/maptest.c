/* maptest.c -- standalone offline raster map for the DMH-W3050NEX (Phase 1).
 *
 * Reads 256px PNG tiles by byte range from a PMTiles archive on USB, blits the
 * visible tile grid to /dev/fb0 (800x480, 32bpp BGRA), and pans/zooms from the
 * goodix touchscreen (/dev/input/event3). Defaults to Worcester, MA; a GPS fix
 * will override the start center in Phase 2.
 *
 * Build device (static armhf):
 *   arm-linux-gnueabihf-gcc -O2 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard \
 *       -static -o maptest maptest.c -lm
 * Build host PNG preview (writes one frame and exits):
 *   gcc -O2 -DMAPTEST_HOST -o maptest_host maptest.c -lm
 *   ./maptest_host file.pmtiles out.png [lon lat zoom]
 *
 * Launch on device via the gemn_auto hook (see maptest-kit/gemn_auto.sh).
 */
#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

#ifdef MAPTEST_HOST
  #define STB_IMAGE_WRITE_IMPLEMENTATION
  #include "third_party/stb_image_write.h"
#else
  #include <fcntl.h>
  #include <unistd.h>
  #include <errno.h>
  #include <poll.h>
  #include <time.h>
  #include <signal.h>
  #include <dirent.h>
  #include <sys/types.h>
  #include <sys/mman.h>
  #include <sys/ioctl.h>
  #include <linux/fb.h>
  #include <linux/input.h>
#endif

#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"
#include "pmtiles_reader.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define SW 800
#define SH 480
#define TS 256

/* ------------------------- web mercator ------------------------------- */
static double worldpx_at(int z){ return (double)TS * (double)(1u << z); }
static void lonlat_to_px(double lon, double lat, int z, double *px, double *py){
    double wp = worldpx_at(z);
    double lr = lat * M_PI / 180.0;
    *px = (lon + 180.0) / 360.0 * wp;
    *py = (1.0 - asinh(tan(lr)) / M_PI) / 2.0 * wp;
}
static void px_to_lonlat(double px, double py, int z, double *lon, double *lat){
    double wp = worldpx_at(z);
    *lon = px / wp * 360.0 - 180.0;
    double yn = py / wp;
    *lat = atan(sinh(M_PI * (1.0 - 2.0 * yn))) * 180.0 / M_PI;
}

/* ------------------------- tile cache --------------------------------- */
#define CACHE_N 48
typedef struct { int z, x, y, valid; unsigned lru; unsigned char *rgba; } TCEnt;
typedef struct { TCEnt e[CACHE_N]; unsigned clock; PmtReader *r; } TileCache;

static void cache_init(TileCache *tc, PmtReader *r){ memset(tc,0,sizeof *tc); tc->r = r; }

/* return a 256x256 RGBA buffer for z/x/y, decoding + caching on miss; NULL if absent */
static unsigned char *cache_get(TileCache *tc, int z, int x, int y){
    for (int i = 0; i < CACHE_N; i++)
        if (tc->e[i].valid && tc->e[i].z==z && tc->e[i].x==x && tc->e[i].y==y){
            tc->e[i].lru = ++tc->clock; return tc->e[i].rgba;
        }
    unsigned char *buf = NULL; uint32_t len = 0;
    if (!pmt_get_tile(tc->r, z, x, y, &buf, &len)) return NULL;
    int w=0,h=0,c=0;
    unsigned char *px = stbi_load_from_memory(buf, (int)len, &w, &h, &c, 4);
    free(buf);
    if (!px || w != TS || h != TS){ if (px) stbi_image_free(px); return NULL; }
    /* evict LRU (or take an empty slot) */
    int slot = 0; unsigned best = 0xffffffffu;
    for (int i = 0; i < CACHE_N; i++){
        if (!tc->e[i].valid){ slot = i; break; }
        if (tc->e[i].lru < best){ best = tc->e[i].lru; slot = i; }
    }
    if (tc->e[slot].valid && tc->e[slot].rgba) stbi_image_free(tc->e[slot].rgba);
    tc->e[slot].valid = 1; tc->e[slot].z = z; tc->e[slot].x = x; tc->e[slot].y = y;
    tc->e[slot].rgba = px; tc->e[slot].lru = ++tc->clock;
    return px;
}

/* ------------------------- compose a frame ---------------------------- */
static void put_px(unsigned char *out, int x, int y, int r, int g, int b){
    if (x<0||x>=SW||y<0||y>=SH) return;
    unsigned char *p = out + ((y*SW)+x)*4;
    p[0]=(unsigned char)r; p[1]=(unsigned char)g; p[2]=(unsigned char)b; p[3]=255;
}
static void fill_rect(unsigned char *out, int x0,int y0,int w,int h, int r,int g,int b){
    for (int y=y0; y<y0+h; y++) for (int x=x0; x<x0+w; x++) put_px(out,x,y,r,g,b);
}

/* button geometry */
#define MAP_BX 730
#define PLUS_Y 350
#define MINUS_Y 415
#define BTN_W 60
#define BTN_H 55
#define QUIT_W 70
#define QUIT_H 60

static void draw_ui(unsigned char *out){
    /* + button */
    fill_rect(out, MAP_BX, PLUS_Y, BTN_W, BTN_H, 20,20,20);
    fill_rect(out, MAP_BX+2, PLUS_Y+2, BTN_W-4, BTN_H-4, 235,235,235);
    fill_rect(out, MAP_BX+BTN_W/2-12, PLUS_Y+BTN_H/2-3, 24, 6, 20,20,20);
    fill_rect(out, MAP_BX+BTN_W/2-3, PLUS_Y+BTN_H/2-12, 6, 24, 20,20,20);
    /* - button */
    fill_rect(out, MAP_BX, MINUS_Y, BTN_W, BTN_H, 20,20,20);
    fill_rect(out, MAP_BX+2, MINUS_Y+2, BTN_W-4, BTN_H-4, 235,235,235);
    fill_rect(out, MAP_BX+BTN_W/2-12, MINUS_Y+BTN_H/2-3, 24, 6, 20,20,20);
    /* quit box top-left */
    fill_rect(out, 0, 0, QUIT_W, QUIT_H, 20,20,20);
    fill_rect(out, 2, 2, QUIT_W-4, QUIT_H-4, 200,60,60);
    for (int i=0;i<22;i++){ put_px(out,18+i,16+i,255,255,255); put_px(out,18+i,38-i,255,255,255);
                            put_px(out,19+i,16+i,255,255,255); put_px(out,19+i,38-i,255,255,255); }
}
static void draw_marker(unsigned char *out, int cx, int cy){
    /* crosshair + dot where GPS "you are here" will go */
    for (int d=-10; d<=10; d++){ put_px(out,cx+d,cy,230,30,30); put_px(out,cx,cy+d,230,30,30); }
    fill_rect(out, cx-3, cy-3, 6, 6, 230,30,30);
}

static void render_view(TileCache *tc, double lon, double lat, int z, unsigned char *out){
    double cx, cy; lonlat_to_px(lon, lat, z, &cx, &cy);
    double ox = cx - SW/2.0, oy = cy - SH/2.0;
    for (int i=0;i<SW*SH;i++){ out[i*4]=42; out[i*4+1]=45; out[i*4+2]=48; out[i*4+3]=255; }
    int maxt = (1 << z) - 1;
    int tx0 = (int)floor(ox/TS), ty0 = (int)floor(oy/TS);
    int tx1 = (int)floor((ox+SW)/TS), ty1 = (int)floor((oy+SH)/TS);
    for (int ty=ty0; ty<=ty1; ty++) for (int tx=tx0; tx<=tx1; tx++){
        if (tx<0||ty<0||tx>maxt||ty>maxt) continue;
        unsigned char *tile = cache_get(tc, z, tx, ty);
        if (!tile) continue;
        int sx = (int)lround((double)tx*TS - ox);
        int sy = (int)lround((double)ty*TS - oy);
        int x0 = sx<0?0:sx,   y0 = sy<0?0:sy;
        int x1 = sx+TS>SW?SW:sx+TS, y1 = sy+TS>SH?SH:sy+TS;
        for (int y=y0; y<y1; y++){
            unsigned char *drow = out + ((y*SW)+x0)*4;
            unsigned char *srow = tile + (((y-sy)*TS)+(x0-sx))*4;
            memcpy(drow, srow, (size_t)(x1-x0)*4);
        }
    }
    draw_marker(out, SW/2, SH/2);
    draw_ui(out);
}

#ifdef MAPTEST_HOST
/* ------------------------- host PNG preview --------------------------- */
int main(int argc, char **argv){
    if (argc < 3){ fprintf(stderr,"usage: %s file.pmtiles out.png [lon lat zoom]\n",argv[0]); return 2; }
    double lon = -71.8023, lat = 42.2626; int z = 12;   /* Worcester, MA */
    if (argc >= 6){ lon=atof(argv[3]); lat=atof(argv[4]); z=atoi(argv[5]); }
    PmtReader *r = pmt_open(argv[1]);
    if (!r){ fprintf(stderr,"pmt_open failed\n"); return 1; }
    if (z < r->min_zoom) z = r->min_zoom; if (z > r->max_zoom) z = r->max_zoom;
    TileCache tc; cache_init(&tc, r);
    unsigned char *out = malloc(SW*SH*4);
    render_view(&tc, lon, lat, z, out);
    if (!stbi_write_png(argv[2], SW, SH, 4, out, SW*4)){ fprintf(stderr,"write failed\n"); return 1; }
    printf("wrote %s  center %.5f,%.5f z%d  (zoom range %d-%d)\n", argv[2], lon, lat, z, r->min_zoom, r->max_zoom);
    free(out); pmt_close(r); return 0;
}

#else
/* ------------------------- device fb + touch -------------------------- */
static unsigned char *g_fb; static struct fb_var_screeninfo g_vi; static struct fb_fix_screeninfo g_fi;
static int g_rshift, g_gshift, g_bshift, g_ashift, g_bpp;

static void fb_present(unsigned char *rgba){
    int pages = (g_fi.smem_len >= (unsigned)(2*g_vi.yres*g_fi.line_length)) ? 2 : 1;
    for (int pg=0; pg<pages; pg++){
        int rowbase = pg * g_vi.yres;
        for (int y=0; y<SH && y<(int)g_vi.yres; y++){
            unsigned char *d = g_fb + (size_t)(rowbase+y)*g_fi.line_length;
            unsigned char *s = rgba + (size_t)y*SW*4;
            for (int x=0; x<SW && x<(int)g_vi.xres; x++){
                unsigned r=s[x*4], g=s[x*4+1], b=s[x*4+2];
                uint32_t v = (r<<g_rshift)|(g<<g_gshift)|(b<<g_bshift)|((uint32_t)0xff<<g_ashift);
                memcpy(d + x*(g_bpp/8), &v, g_bpp/8);
            }
        }
    }
}

static long now_ms(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000L + t.tv_nsec/1000000L; }

static int absmax(int fd, int code, int fallback){
    struct input_absinfo ai;
    if (ioctl(fd, EVIOCGABS(code), &ai)==0 && ai.maximum>0) return ai.maximum;
    return fallback;
}

/* find a running process by (truncated) comm name, e.g. "appman" */
static pid_t find_pid(const char *name){
    DIR *d = opendir("/proc"); if (!d) return 0;
    struct dirent *e; pid_t found = 0; char path[280], buf[64];
    while ((e = readdir(d))){
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
        FILE *f = fopen(path, "r"); if (!f) continue;
        if (fgets(buf, sizeof buf, f)){ char *nl = strchr(buf,'\n'); if (nl) *nl = 0;
            if (!strcmp(buf, name)) found = (pid_t)atoi(e->d_name); }
        fclose(f); if (found) break;
    }
    closedir(d); return found;
}
/* --pause-app: SIGSTOP the stereo app so it stops fighting us for the fb.
 * RISKY: appman pets the MCU, so a long pause may make the MCU reset the unit.
 * We SIGCONT it on every clean exit path; the launcher also CONTs as a net. */
static volatile pid_t g_stopped_app = 0;
static void cont_app(void){ if (g_stopped_app > 0){ kill(g_stopped_app, SIGCONT); g_stopped_app = 0; } }
static void on_sig(int s){ (void)s; cont_app(); _exit(0); }

int main(int argc, char **argv){
    const char *pmpath=NULL, *fbdev="/dev/fb0", *evdev="/dev/input/event3";
    int pause_app = 0, grab = 1, pos = 0;
    for (int i = 1; i < argc; i++){
        if      (!strcmp(argv[i],"--pause-app")) pause_app = 1;
        else if (!strcmp(argv[i],"--no-grab"))   grab = 0;
        else if (pos==0){ pmpath=argv[i]; pos++; }
        else if (pos==1){ fbdev=argv[i]; pos++; }
        else if (pos==2){ evdev=argv[i]; pos++; }
    }
    if (!pmpath){ fprintf(stderr,"usage: %s file.pmtiles [fbdev] [eventdev] [--pause-app] [--no-grab]\n",argv[0]); return 2; }

    PmtReader *r = pmt_open(pmpath);
    if (!r){ fprintf(stderr,"pmt_open %s failed\n", pmpath); return 1; }
    int minz = r->min_zoom, maxz = r->max_zoom;

    int fbfd = open(fbdev, O_RDWR);
    if (fbfd<0){ perror("open fb"); return 1; }
    ioctl(fbfd, FBIOGET_VSCREENINFO, &g_vi);
    ioctl(fbfd, FBIOGET_FSCREENINFO, &g_fi);
    g_bpp = g_vi.bits_per_pixel;
    g_rshift=g_vi.red.offset; g_gshift=g_vi.green.offset; g_bshift=g_vi.blue.offset;
    g_ashift=g_vi.transp.length?g_vi.transp.offset:24;
    g_fb = mmap(0, g_fi.smem_len, PROT_READ|PROT_WRITE, MAP_SHARED, fbfd, 0);
    if (g_fb==MAP_FAILED){ perror("mmap fb"); return 1; }

    int tfd = open(evdev, O_RDONLY);
    if (tfd<0) fprintf(stderr,"warn: open %s: %s (no touch)\n", evdev, strerror(errno));
    int rangeX = SW-1, rangeY = SH-1;
    if (tfd>=0){
        rangeX = absmax(tfd, ABS_MT_POSITION_X, absmax(tfd, ABS_X, SW-1));
        rangeY = absmax(tfd, ABS_MT_POSITION_Y, absmax(tfd, ABS_Y, SH-1));
    }
    /* grab the touchscreen exclusively so our pans don't also drive the stereo UI
     * (that app navigation was half of the on-screen "fighting"). */
    if (tfd>=0 && grab && ioctl(tfd, EVIOCGRAB, (void*)1)!=0)
        fprintf(stderr,"warn: EVIOCGRAB failed (%s); the app may still see touches\n", strerror(errno));

    if (pause_app){
        pid_t ap = find_pid("appman");
        if (ap>0){
            g_stopped_app = ap; atexit(cont_app);
            signal(SIGTERM,on_sig); signal(SIGINT,on_sig); signal(SIGHUP,on_sig);
            kill(ap, SIGSTOP);
            fprintf(stderr,"paused appman pid %d (will SIGCONT on exit)\n",(int)ap);
        } else fprintf(stderr,"warn: appman not found; not pausing\n");
    }

    double lon=-71.8023, lat=42.2626; int z=12;       /* Worcester, MA (GPS later) */
    if (z<minz) z=minz; if (z>maxz) z=maxz;
    TileCache tc; cache_init(&tc, r);
    unsigned char *frame = malloc(SW*SH*4);

    render_view(&tc, lon, lat, z, frame); fb_present(frame);
    long last = now_ms(), start = last;

    int down=0, was=0, moved=0, pending=0, rawx=0, rawy=0, sx=0, sy=0, startx=0, starty=0;
    double start_cx=0, start_cy=0;
    int quit=0;

    while (!quit){
        struct pollfd pfd = { tfd, POLLIN, 0 };
        int pr = (tfd>=0)? poll(&pfd, 1, 120) : (usleep(200000),0);
        if (pr>0 && (pfd.revents&POLLIN)){
            struct input_event ev; int dirty=0;
            while (read(tfd, &ev, sizeof ev) == (int)sizeof ev){
                if (ev.type==EV_ABS){
                    if (ev.code==ABS_X||ev.code==ABS_MT_POSITION_X) rawx=ev.value;
                    else if (ev.code==ABS_Y||ev.code==ABS_MT_POSITION_Y) rawy=ev.value;
                    else if (ev.code==ABS_MT_TRACKING_ID) down = (ev.value>=0);
                } else if (ev.type==EV_KEY && ev.code==BTN_TOUCH){
                    down = ev.value;
                } else if (ev.type==EV_SYN && ev.code==SYN_REPORT){
                    sx = (int)((long)rawx*(SW-1)/(rangeX?rangeX:(SW-1)));
                    sy = (int)((long)rawy*(SH-1)/(rangeY?rangeY:(SH-1)));
                    if (sx<0)sx=0; if (sx>=SW)sx=SW-1; if (sy<0)sy=0; if (sy>=SH)sy=SH-1;
                    if (down && !was){                 /* begin */
                        was=1; moved=0; startx=sx; starty=sy;
                        lonlat_to_px(lon,lat,z,&start_cx,&start_cy);
                        pending = 0;
                        if (sx<QUIT_W && sy<QUIT_H) pending='q';
                        else if (sx>=MAP_BX&&sx<MAP_BX+BTN_W&&sy>=PLUS_Y&&sy<PLUS_Y+BTN_H) pending='+';
                        else if (sx>=MAP_BX&&sx<MAP_BX+BTN_W&&sy>=MINUS_Y&&sy<MINUS_Y+BTN_H) pending='-';
                    } else if (down && was){           /* move */
                        if (abs(sx-startx)>8 || abs(sy-starty)>8) moved=1;
                        if (!pending && moved){
                            px_to_lonlat(start_cx-(sx-startx), start_cy-(sy-starty), z, &lon, &lat);
                            dirty=1;
                        }
                    } else if (!down && was){          /* end */
                        was=0;
                        if (pending && !moved){
                            if (pending=='q') quit=1;
                            else if (pending=='+' && z<maxz){ z++; dirty=1; }
                            else if (pending=='-' && z>minz){ z--; dirty=1; }
                        }
                        pending=0;
                    }
                }
            }
            if (dirty){ render_view(&tc,lon,lat,z,frame); fb_present(frame); last=now_ms(); }
        } else {
            /* idle: re-assert our frame over the app's compositor periodically */
            fb_present(frame); last=now_ms();
        }
        if (now_ms()-start > 900000) quit=1;   /* 15 min safety auto-exit */
    }

    cont_app();                                   /* resume the stereo app if we paused it */
    if (tfd>=0){ ioctl(tfd, EVIOCGRAB, (void*)0); close(tfd); }
    munmap(g_fb, g_fi.smem_len); close(fbfd);
    free(frame); pmt_close(r);
    return 0;
}
#endif
