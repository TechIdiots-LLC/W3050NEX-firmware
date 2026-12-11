/* inprobe.c -- dump what the touchscreen actually sends, so maptest can decode
 * it correctly. Lists /dev/input/event*, auto-picks the touch device (goodix),
 * prints its ABS axes + ranges, then logs ~30 s of events in readable form.
 *
 *   arm-linux-gnueabihf-gcc -O2 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard \
 *       -static -o inprobe inprobe.c
 * Run via the gemn_auto hook; touch the screen (corners, the +/- area, a drag),
 * then read INPROBE.txt off the USB.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <ctype.h>
#include <sys/ioctl.h>
#include <linux/input.h>

static const char *abs_name(int c){
    switch(c){
    case ABS_X: return "ABS_X"; case ABS_Y: return "ABS_Y"; case ABS_PRESSURE: return "ABS_PRESSURE";
    case ABS_MT_SLOT: return "ABS_MT_SLOT"; case ABS_MT_TOUCH_MAJOR: return "ABS_MT_TOUCH_MAJOR";
    case ABS_MT_WIDTH_MAJOR: return "ABS_MT_WIDTH_MAJOR"; case ABS_MT_POSITION_X: return "ABS_MT_POSITION_X";
    case ABS_MT_POSITION_Y: return "ABS_MT_POSITION_Y"; case ABS_MT_TRACKING_ID: return "ABS_MT_TRACKING_ID";
    case ABS_MT_PRESSURE: return "ABS_MT_PRESSURE"; default: return "ABS_?";
    }
}
static int has_bit(const unsigned long *a, int bit){ return (a[bit/(8*sizeof(long))] >> (bit%(8*sizeof(long)))) & 1; }

int main(int argc, char **argv){
    char pick[64] = ""; char pickname[128] = "";
    printf("== /dev/input devices ==\n");
    for (int i = 0; i < 12; i++){
        char p[32]; snprintf(p, sizeof p, "/dev/input/event%d", i);
        int fd = open(p, O_RDONLY); if (fd < 0) continue;
        char nm[128] = "?"; ioctl(fd, EVIOCGNAME(sizeof nm), nm);
        unsigned long absbits[ (ABS_MAX/(8*sizeof(long)))+1 ]; memset(absbits,0,sizeof absbits);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absbits), absbits);
        int is_ts = has_bit(absbits, ABS_MT_POSITION_X) || has_bit(absbits, ABS_X);
        printf("  %s = \"%s\"%s\n", p, nm, is_ts ? "  [has ABS -> touch?]" : "");
        char low[128]; int k=0; for (; nm[k] && k<127; k++) low[k]=tolower((unsigned char)nm[k]); low[k]=0;
        if (!pick[0] && (strstr(low,"goodix")||strstr(low,"touch")||strstr(low,"-ts")|| (is_ts && !strstr(low,"mouse")&&!strstr(low,"kb")) )){
            strcpy(pick, p); strncpy(pickname, nm, sizeof pickname-1);
        }
        close(fd);
    }
    const char *dev = (argc > 1) ? argv[1] : (pick[0] ? pick : "/dev/input/event3");
    printf("\n== probing %s \"%s\" ==\n", dev, (argc>1)?"(forced)":pickname);
    int fd = open(dev, O_RDONLY);
    if (fd < 0){ printf("open %s failed: %s\n", dev, strerror(errno)); return 1; }
    for (int c = 0; c <= ABS_MAX; c++){
        struct input_absinfo ai;
        if (ioctl(fd, EVIOCGABS(c), &ai) == 0 && (ai.minimum || ai.maximum))
            printf("  axis %-20s(0x%02x): min=%d max=%d val=%d\n", abs_name(c), c, ai.minimum, ai.maximum, ai.value);
    }
    printf("\n== events for 30s -- TOUCH NOW (corners, the +/- area bottom-right, and a drag) ==\n");
    fflush(stdout);
    struct input_event ev; time_t t0 = time(0); long seen = 0;
    while (time(0) - t0 < 30){
        int n = read(fd, &ev, sizeof ev);
        if (n != (int)sizeof ev) continue;
        seen++;
        if (ev.type == EV_ABS)      printf("ABS %-20s = %d\n", abs_name(ev.code), ev.value);
        else if (ev.type == EV_KEY) printf("KEY code=0x%x val=%d%s\n", ev.code, ev.value, ev.code==BTN_TOUCH?"  (BTN_TOUCH)":"");
        else if (ev.type == EV_SYN) printf("--- SYN(%d) ---\n", ev.code);
        else                        printf("type=%d code=0x%x val=%d\n", ev.type, ev.code, ev.value);
        fflush(stdout);
    }
    printf("== done, %ld events ==\n", seen);
    close(fd); return 0;
}
