// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "machine.h"

#if defined(__Q9_ARM64__) || defined(__Q9_NATIVE64__)
#include <cgfx/extended.h>
#include <programs/user.h>
/* Allow builds with older SDK headers. The running kernel confirms the size. */
#ifndef Q9A_SS_CANVAS_SIZE
#define Q9A_SS_CANVAS_SIZE 0x435aU
#endif
#define VCC_NATIVE 1
#endif

int vcc_diagnostic(void);
static uint8_t basic[VCC_BASIC_SIZE], disk_rom[VCC_DISK_ROM_MAX];
static uint8_t disk[160*VCC_TRACK_BYTES];
static uint8_t screen[VCC_WIDTH*VCC_HEIGHT];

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
    vcc_render(screen,VCC_WIDTH);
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
static int display(unsigned width, unsigned height)
{
    static uint8_t previous[VCC_WIDTH*VCC_HEIGHT];
    static int presented;
    vcc_render(screen,width);
    /* Older Q9 builds only offer the original 320×200 canvas. */
    if (height != VCC_HEIGHT)
        for (unsigned y=0;y<height;++y)
            memmove(screen+y*width,screen+(y*VCC_HEIGHT/height)*width,width);
    unsigned first = 0, last = height;
    if (presented) {
        while (first<last && !memcmp(previous+width*first,screen+width*first,width)) ++first;
        while (last>first && !memcmp(previous+width*(last-1),screen+width*(last-1),width)) --last;
    }
    if (last == first) return 0;
    unsigned size = (last-first)*width;
    const uint8_t block[] = {27,0x79,0,0,first,width>>8,width&255,last-first};
    int result = CGfxWrite(1,block,sizeof block);
    if (!result) result = CGfxWrite(1,screen+width*first,size);
    if (result) return result;
    memcpy(previous+width*first,screen+width*first,size);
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

enum terminal_prefix { KEY_PLAIN, KEY_ESCAPE, KEY_CURSOR, KEY_PARAMETERS };
struct terminal_input {
    enum terminal_prefix prefix;
    unsigned idle_frames;
};

/* Q9 delivers cursor keys as escape sequences. Keep partial sequences
 * across polls and give a bare Escape time to resolve to CoCo BREAK. */
static int console_key(struct terminal_input *input)
{
    int key;
    while ((key = read_key()) >= 0) {
        input->idle_frames = 0;
        if (input->prefix == KEY_PLAIN) {
            if (key != 27) return key;
            input->prefix = KEY_ESCAPE;
        } else if (input->prefix == KEY_ESCAPE) {
            if (key == '[' || key == 'O') input->prefix = KEY_CURSOR;
            else {
                input->prefix = KEY_PLAIN;
                return key;
            }
        } else if (key >= 0x40 && key <= 0x7e) {
            enum terminal_prefix prefix = input->prefix;
            input->prefix = KEY_PLAIN;
            if (prefix == KEY_CURSOR && key >= 'A' && key <= 'D')
                return VCC_KEY_UP + key - 'A';
            if (prefix == KEY_CURSOR && key == 'H')
                return VCC_KEY_CLEAR;
        } else {
            input->prefix = KEY_PARAMETERS;
        }
    }
    if (input->prefix != KEY_PLAIN && ++input->idle_frames == 4) {
        enum terminal_prefix prefix = input->prefix;
        input->prefix = KEY_PLAIN;
        if (prefix == KEY_ESCAPE) return 27;
    }
    return -1;
}

static int run_console(const char *command, int space_fire)
{
    const uint8_t wide_mode[] = {27,0x71,3};
    unsigned width = VCC_WIDTH, height = VCC_HEIGHT;
    uint32_t size = 0;
    int error = CGfxWrite(1,wide_mode,sizeof wide_mode);
    if (!error && (call4(Q9A_I_GETSTT,1,Q9A_SS_CANVAS_SIZE,(uintptr_t)&size,sizeof size).value ||
                   size != (VCC_WIDTH | (VCC_HEIGHT << 16)))) {
        width = 320;
        height = 200;
        error = CGfxMode(1,CGFX_G2);
    }
    for (unsigned i=0;!error && i<64;++i)
        error = PaletteRGB(1,i,85*((i>>4&2)|(i>>2&1)),85*((i>>3&2)|(i>>1&1)),85*((i>>2&2)|(i&1)));
    if (!error && command) {
        advance(180);
        type_command(command);
        /* Let Disk BASIC finish loading before normal frame pacing begins. */
        for (unsigned frame=0;frame<3600 && !vcc_gime_graphics();++frame) {
            vcc_frame();
            if (!(frame%120) && (error = display(width,height))) break;
            if (!(frame&31) && call(Q9A_SLEEP,1,0).value < 0) break;
        }
    }
    uint64_t held = 0;
    struct terminal_input terminal = {0};
    unsigned key_frames = 0, joy_frames = 0, fire_frames = 0, joy_x = 32, joy_y = 32;
    /* The game launcher can keep running after returning to NitrOS-9.
     * Route Space back to the keyboard when the guest returns to text. */
    for (unsigned frame=0;!error;++frame) {
        int input = console_key(&terminal);
        if (input == 29) break;
        int arrow = input >= VCC_KEY_UP && input <= VCC_KEY_LEFT;
        if (arrow) {
            joy_x = input == VCC_KEY_RIGHT ? 63 : input == VCC_KEY_LEFT ? 0 : 32;
            joy_y = input == VCC_KEY_DOWN ? 63 : input == VCC_KEY_UP ? 0 : 32;
            joy_frames = 8;
        }
        int game_controls = space_fire && vcc_gime_graphics();
        if (input == '\t' || (game_controls && input == ' ')) {
            fire_frames = 8;
        } else if (input >= 0 && !(arrow && game_controls)) {
            uint64_t key = vcc_key((unsigned)input);
            if (key) {
                held = key;
                key_frames = 4;
            }
        }
        cgfx_canvas_mouse mouse;
        if (!CGfxCanvasMouse(1,&mouse) && mouse.inside)
            vcc_joystick(joy_frames ? joy_x : 63*mouse.x/(width-1),
                         joy_frames ? joy_y : 63*mouse.y/(height-1),mouse.buttons || fire_frames ? 1 : 0);
        else vcc_joystick(joy_x,joy_y,!!fire_frames);
        vcc_keyboard(held);
        vcc_frame();
        if (key_frames && !--key_frames) held = 0;
        if (joy_frames && !--joy_frames) joy_x = joy_y = 32;
        if (fire_frames) --fire_frames;
        if (!(frame&1)) error = display(width,height);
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
    int space_fire = !test && argc >= 5 && !strcmp(argv[argc-1],"--space-fire");
    if (space_fire) --argc;
    if (!test && argc != 4 && argc != 5) {
        fputs("Usage: vcc basic.rom disk.rom image.dsk [program | --dos] [--space-fire]\n"
              "       vcc --boot-test basic.rom disk.rom image.dsk program | --dos\n",stderr);
        return 1;
    }
    if (test) { ++argv; --argc; }
    if (load(argv[1],basic,sizeof basic) != sizeof basic) return 1;
    size_t rom_size = load(argv[2],disk_rom,sizeof disk_rom);
    size_t disk_size = load(argv[3],disk,sizeof disk);
    if ((rom_size != 8192 && rom_size != 16384) ||
        (disk_size != 35*VCC_TRACK_BYTES && disk_size != 40*VCC_TRACK_BYTES &&
         disk_size != 70*VCC_TRACK_BYTES && disk_size != 80*VCC_TRACK_BYTES && disk_size != 160*VCC_TRACK_BYTES)) {
        fputs("Expected an 8 or 16 KiB Disk BASIC ROM and a 35, 40 or 80-track raw DSK image\n",stderr);
        return 1;
    }
    char command[14] = "RUN\"";
    if (argc == 5 && !strcmp(argv[4],"--dos")) {
        memcpy(command,"DOS",4);
    } else if (argc == 5) {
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
    if (!strcmp(command,"DOS")) vcc_enable_scratch_disk(disk);
    if (test) return boot_test(command);
#ifdef VCC_NATIVE
    return run_console(argc == 5 ? command : NULL, space_fire);
#else
    fputs("Use --boot-test for a host-side boot check\n",stderr);
    return 1;
#endif
}
