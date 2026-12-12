/* compat.c -- let a gcc-13 / glibc-2.3x build run on the device's glibc 2.30.
 * The static libstdc++/libgcc we link pull in two symbols newer than 2.30;
 * define them here so libmap.so imports nothing above GLIBC_2.30.
 *   - __libc_single_threaded : glibc 2.32 global (0 = assume multithreaded, safe)
 *   - __isoc23_strtoul       : glibc 2.38 C23 strtoul; alias to classic strtoul@GLIBC_2.4
 */
char __libc_single_threaded = 0;

extern unsigned long __real_strtoul(const char *, char **, int);
__asm__(".symver __real_strtoul, strtoul@GLIBC_2.4");

unsigned long __isoc23_strtoul(const char *nptr, char **endptr, int base)
{
    return __real_strtoul(nptr, endptr, base);
}
