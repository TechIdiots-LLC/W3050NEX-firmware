/* fbtest.c  --  Phase 0c graphics/recon probe for DMH-W3050NEX (Sunplus Gemini)
 *
 * Opens the Linux framebuffer, PRINTS its parameters (resolution/bpp/format --
 * valuable recon for the map work), then draws vertical colour bars for ~8 s,
 * redrawing at ~10 fps to try to beat the DirectFB compositor.
 *
 * NOTE: the running app owns the display via DirectFB, so the bars may be
 * overwritten (or on a non-visible page). That's fine -- the printed fb params
 * are the real prize; the on-screen bars are a best-effort "did anything draw".
 *
 * Build (static, so it runs regardless of the device glibc version):
 *   arm-linux-gnueabihf-gcc -O2 -static -o fbtest fbtest.c
 */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <linux/fb.h>
#include <time.h>

int main(int argc, char **argv)
{
    const char *dev = (argc > 1) ? argv[1] : "/dev/fb0";
    int secs = (argc > 2) ? atoi(argv[2]) : 8;

    int fd = open(dev, O_RDWR);
    if (fd < 0) { fprintf(stderr, "open %s: %s\n", dev, strerror(errno)); return 1; }

    struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
    memset(&v, 0, sizeof v); memset(&f, 0, sizeof f);
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) < 0) fprintf(stderr, "VSCREENINFO: %s\n", strerror(errno));
    if (ioctl(fd, FBIOGET_FSCREENINFO, &f) < 0) fprintf(stderr, "FSCREENINFO: %s\n", strerror(errno));

    printf("FB %s  id=%s\n", dev, f.id);
    printf("  res=%ux%u  virtual=%ux%u  offset=%u,%u  bpp=%u\n",
           v.xres, v.yres, v.xres_virtual, v.yres_virtual, v.xoffset, v.yoffset, v.bits_per_pixel);
    printf("  line_length=%u  smem_len=%u  type=%u  visual=%u\n",
           f.line_length, f.smem_len, f.type, f.visual);
    printf("  R[off %u len %u] G[off %u len %u] B[off %u len %u] A[off %u len %u]\n",
           v.red.offset, v.red.length, v.green.offset, v.green.length,
           v.blue.offset, v.blue.length, v.transp.offset, v.transp.length);
    fflush(stdout);

    if (v.bits_per_pixel == 0 || f.line_length == 0) {
        fprintf(stderr, "no usable fb geometry; skipping draw\n");
        close(fd); return 3;
    }

    long maplen = f.smem_len ? (long)f.smem_len : (long)f.line_length * v.yres_virtual;
    unsigned char *fb = mmap(0, maplen, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { fprintf(stderr, "mmap: %s\n", strerror(errno)); close(fd); return 2; }

    int bytpp = (v.bits_per_pixel + 7) / 8;
    time_t t0 = time(0); int frames = 0;
    while (time(0) - t0 < secs) {
        for (unsigned y = 0; y < v.yres; y++) {
            unsigned char *row = fb + (long)(y + v.yoffset) * f.line_length + (long)v.xoffset * bytpp;
            for (unsigned x = 0; x < v.xres; x++) {
                unsigned char r, g, b;
                int bar = (int)((long)x * 6 / (v.xres ? v.xres : 1));
                switch (bar) {
                    case 0: r=255; g=0;   b=0;   break;  /* red    */
                    case 1: r=0;   g=255; b=0;   break;  /* green  */
                    case 2: r=0;   g=0;   b=255; break;  /* blue   */
                    case 3: r=255; g=255; b=0;   break;  /* yellow */
                    case 4: r=255; g=0;   b=255; break;  /* magenta*/
                    default:r=255; g=255; b=255;         /* white  */
                }
                unsigned char *px = row + (long)x * bytpp;
                if (v.bits_per_pixel == 32 || v.bits_per_pixel == 24) {
                    px[v.red.offset/8]   = r;
                    px[v.green.offset/8] = g;
                    px[v.blue.offset/8]  = b;
                    if (bytpp == 4) px[v.transp.length ? v.transp.offset/8 : 3] = 0xff;
                } else if (v.bits_per_pixel == 16) {
                    unsigned short c = (unsigned short)(((r>>3)<<11) | ((g>>2)<<5) | (b>>3));
                    *(unsigned short *)px = c;
                }
            }
        }
        frames++;
        usleep(100000);
    }
    printf("drew %d frames over %d s\n", frames, secs);
    fflush(stdout);
    munmap(fb, maplen);
    close(fd);
    return 0;
}
