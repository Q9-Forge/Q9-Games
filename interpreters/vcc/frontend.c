// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "machine.h"

#if defined(__Q9_ARM64__) || defined(__Q9_NATIVE64__)
#include <cgfx/extended.h>
#include <programs/user.h>
#define VCC_NATIVE 1
#endif

int vcc_diagnostic(void);
static uint8_t basic[VCC_BASIC_SIZE], disk_rom[VCC_DISK_ROM_MAX];
static uint8_t disk[80*VCC_TRACK_BYTES];
static uint8_t screen[320*VCC_HEIGHT];

static size_t load(const char *path, uint8_t *bytes, size_t capacity)
{
    FILE *file = fopen(path,"rb");
    if (!file) { fprintf(stderr,"Cannot open %s\n",path); return 0; }
    size_t n = fread(bytes,1,capacity,file);
    int bad = ferror(file) || fgetc(file) != EOF;
    fclose(file);
    if (bad) { fprintf(stderr,"Cannot read %s or it exceeds the supported size\n",path); return 0; }
    return n;
}

static void advance(unsigned frames)
{
    while (frames--) vcc_frame();
}

static void type_command(const char *text)
{
    for (;;) {
        unsigned ch = (unsigned char)*text;
        vcc_keyboard(vcc_key(ch ? ch : '\r'));
        advance(6);
        vcc_keyboard(0);
        advance(6);
        if (!ch) break;
        ++text;
    }
}

static unsigned screen_digest(void)
{
    vcc_render(screen,320);
    unsigned hash = 2166136261u;
    for (unsigned i=0;i<sizeof screen;++i) hash = (hash ^ screen[i])*16777619u;
    return hash;
}

static int boot_test(const char *command)
{
    advance(240);
    unsigned first = screen_digest(), previous_reads = vcc_disk_reads();
    type_command(command);
    for (unsigned frame=0;frame<3600 && !vcc_gime_graphics();++frame) vcc_frame();
    advance(120);
    unsigned second = screen_digest(), reads = vcc_disk_reads()-previous_reads;
    printf("VCC boot check: %u sector reads, screen %08x -> %08x, GIME graphics %s\n",
           reads,first,second,vcc_gime_graphics() ? "active" : "inactive");
    return reads && first != second && vcc_gime_graphics() ? 0 : 1;
}

#ifdef VCC_NATIVE
static int display(void)
{
    static uint8_t previous[320*200];
    static int presented;
    vcc_render(screen,320);
    /* Retain the full visible range, including the 225-line GIME mode. */
    for (unsigned y=0;y<200;++y)
        memmove(screen+y*320,screen+(y*VCC_HEIGHT/200)*320,320);
    unsigned first = 0, last = 200;
    if (presented) {
        while (first<last && !memcmp(previous+320*first,screen+320*first,320)) ++first;
        while (last>first && !memcmp(previous+320*(last-1),screen+320*(last-1),320)) --last;
    }
    if (last == first) return 0;
    unsigned size = (last-first)*320;
    int result = CGfxBlit(1,0,first,320,last-first,-1,screen+320*first,size);
    if (result) return result;
    memcpy(previous+320*first,screen+320*first,size);
    presented = 1;
    return CGfxPresent(1);
}

static int read_key(void)
{
    unsigned char key;
    u_int32 count = 1;
    if (call(Q9A_I_GETSTT,0,Q9A_SS_READY).value <= 0) return -1;
    if (_os_read(0,&key,&count) || !count) return -1;
    return key;
}

static int run_console(const char *command)
{
    int error = CGfxMode(1,CGFX_G2);
    for (unsigned i=0;!error && i<64;++i)
        error = PaletteRGB(1,i,85*((i>>4&2)|(i>>2&1)),85*((i>>3&2)|(i>>1&1)),85*((i>>2&2)|(i&1)));
    if (!error && command) {
        advance(180);
        type_command(command);
        /* Let Disk BASIC finish loading before normal frame pacing begins. */
        for (unsigned frame=0;frame<3600 && !vcc_gime_graphics();++frame) {
            vcc_frame();
            if (!(frame%120) && (error = display())) break;
            if (!(frame&31) && call(Q9A_SLEEP,1,0).value < 0) break;
        }
    }
    uint64_t held = 0;
    unsigned key_frames = 0, joy_frames = 0, joy_x = 32, joy_y = 32, joy_buttons = 0;
    for (unsigned frame=0;!error;++frame) {
        int input = read_key();
        if (input == 29) break;
        if (input == 27) {
            int code = read_key();
            if (code == '[' && (code = read_key()) >= 'A' && code <= 'D') {
                joy_x = code=='C' ? 63 : code=='D' ? 0 : 32;
                joy_y = code=='B' ? 63 : code=='A' ? 0 : 32;
                joy_frames = 8;
            } else { held = vcc_key(27); key_frames = 4; }
        } else if (input >= 0) {
            held |= vcc_key((unsigned char)input);
            key_frames = 4;
            if (input==' ') { joy_buttons = 1; joy_frames = 8; }
        }
        cgfx_canvas_mouse mouse;
        if (!CGfxCanvasMouse(1,&mouse) && mouse.inside)
            vcc_joystick(joy_frames ? joy_x : 63*mouse.x/319,
                         joy_frames ? joy_y : 63*mouse.y/199,mouse.buttons ? 1 : joy_buttons);
        else vcc_joystick(joy_x,joy_y,joy_buttons);
        vcc_keyboard(held);
        vcc_frame();
        if (key_frames && !--key_frames) held = 0;
        if (joy_frames && !--joy_frames) { joy_x = joy_y = 32; joy_buttons = 0; }
        if (!(frame&1)) error = display();
        if (call(Q9A_SLEEP,2,0).value < 0) break;
    }
    int restore = CGfxMode(1,CGFX_TEXT);
    return error ? error : restore;
}
#endif

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1],"--selftest")) return vcc_diagnostic();
    int test = argc == 6 && !strcmp(argv[1],"--boot-test");
    if (!test && argc != 4 && argc != 5) {
        fputs("Usage: vcc basic.rom disk.rom image.dsk [program]\n"
              "       vcc --boot-test basic.rom disk.rom image.dsk program\n",stderr);
        return 1;
    }
    if (test) { ++argv; --argc; }
    if (load(argv[1],basic,sizeof basic) != sizeof basic) return 1;
    size_t rom_size = load(argv[2],disk_rom,sizeof disk_rom);
    size_t disk_size = load(argv[3],disk,sizeof disk);
    if ((rom_size != 8192 && rom_size != 16384) ||
        (disk_size != 35*VCC_TRACK_BYTES && disk_size != 40*VCC_TRACK_BYTES && disk_size != 80*VCC_TRACK_BYTES)) {
        fputs("Expected an 8 or 16 KiB Disk BASIC ROM and a 35, 40 or 80-track single-sided DSK image\n",stderr);
        return 1;
    }
    char command[14] = "RUN\"";
    if (argc == 5) {
        size_t len = strlen(argv[4]);
        if (!len || len > 8) return 1;
        for (size_t i=0;i<len;++i) {
            unsigned ch = (unsigned char)argv[4][i];
            if (ch >= 'a' && ch <= 'z') ch -= 'a'-'A';
            if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))) return 1;
            command[4+i] = ch;
        }
        command[4+len] = '"';
    }
    vcc_reset(basic,disk_rom,rom_size,disk,disk_size);
    if (test) return boot_test(command);
#ifdef VCC_NATIVE
    return run_console(argc == 5 ? command : NULL);
#else
    fputs("Use --boot-test for a host-side boot check\n",stderr);
    return 1;
#endif
}
