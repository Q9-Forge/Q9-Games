// SPDX-License-Identifier: GPL-3.0-or-later
/* Indexed RGB output from the VCC GIME and compatibility-mode tables. */
#include <string.h>
#include "machine_internal.h"
#include "cc2font.h"
#include "cc3font.h"

static uint8_t ram(unsigned address)
{
    return vcc.ram[address & (sizeof vcc.ram-1)];
}

void vcc_render(uint8_t *pixels, unsigned width)
{
    static const unsigned scan_height[] = {192,200,210,225};
    static const unsigned gfx_bytes[] = {16,20,32,40,64,80,128,160};
    static const unsigned text_columns[] = {32,40,32,40,64,80,64,80};
    static const unsigned char row_height[] = {1,1,2,8,9,10,11,0};
    static const unsigned char legacy_row[] = {12,3,3,2,2,1,1,1};
    static const unsigned char legacy_bytes[] = {16,16,32,16,32,16,32,32};
    static const unsigned char legacy_colors[] = {8,0,10,4};
    unsigned mode = vcc.gime[8], res = vcc.gime[9], compatibility = vcc.gime[0] & 128;
    unsigned p1b = vcc.pia[1][2], legacy_mode = (p1b >> 4) & 7;
    unsigned graphics = compatibility ? p1b & 128 : mode & 128;
    unsigned lines = compatibility ? 192 : scan_height[(res>>5)&3];
    unsigned vertical = (vcc.gime[13] << 8) | vcc.gime[14];
    unsigned start = compatibility ? ((vcc.sam>>3)&127)*512 + (vertical & 0xe0ff)*8 : vertical*8;
    unsigned horizontal = compatibility ? 0 : (vcc.gime[15] & 127)*2;
    unsigned variant = (res>>2)&7, attributes = !compatibility && !graphics && (res&1);
    unsigned bits = compatibility ? (legacy_mode&1 ? 1 : 2) : 1u << ((res&3) > 2 ? 2 : (res&3));
    unsigned columns = compatibility ? 32 : text_columns[variant];
    unsigned bytes = graphics ? (compatibility ? legacy_bytes[legacy_mode] : gfx_bytes[variant]) : columns*(1+attributes);
    unsigned pitch = !compatibility && (vcc.gime[15]&128) ? 256 : bytes;
    unsigned repeat = compatibility ? (graphics ? legacy_row[vcc.sam&7] : 12) : row_height[mode&7];
    if (!repeat) repeat = lines;
    unsigned source_width = graphics ? bytes*8/bits : columns*8;
    unsigned active = source_width % 40 ? width*4/5 : width;
    if (compatibility) active = width*4/5;
    unsigned margin = (width-active)/2, top = (VCC_HEIGHT-lines)/2;
    unsigned border = compatibility ? (graphics ? (p1b&8 ? 63 : 18) : 0) : vcc.gime[10]&63;
    memset(pixels,border,width*VCC_HEIGHT);
    for (unsigned y=0;y<lines;++y) {
        unsigned base = start + (y/repeat)*pitch;
        uint8_t *row = pixels + (y+top)*width + margin;
        for (unsigned x=0;x<active;++x) {
            unsigned sx = x*source_width/active, index;
            if (graphics) {
                unsigned packed = ram(base + ((horizontal + sx*bits/8)&255));
                index = (packed >> (8-bits-((sx*bits)&7))) & ((1u<<bits)-1);
                if (compatibility) index += legacy_colors[((p1b&8)?2:0)+(bits==2)];
            } else {
                unsigned offset = (horizontal + (sx/8)*(1+attributes))&255;
                unsigned ch = ram(base+offset), attr = attributes ? ram(base+((offset+1)&255)) : 0;
                unsigned line = y%repeat;
                if (compatibility) {
                    if (ch & 128) {
                        unsigned quadrant = (line >= 6 ? 2 : 0) + ((sx&7)>=4);
                        index = (ch & (8u>>quadrant)) ? (ch>>4)&7 : 0;
                    } else {
                        unsigned glyph = ntsc_round_fontdata8x12[(ch&63)*12+line];
                        unsigned white = ((glyph>>(7-(sx&7))) ^ (ch>>6) ^ 1) & 1;
                        index = (p1b&8 ? 14 : 12) + white;
                    }
                } else {
                    unsigned glyph = line < 12 ? cc3Fontdata8x12[(ch&127)*12+line] : 0;
                    if ((attr & 64) && line+1 == repeat) glyph = 255;
                    if ((attr & 128) && (vcc.frames/30 & 1)) glyph = 0;
                    index = (glyph & (128u>>(sx&7))) ? 8+((attr>>3)&7) : attr&7;
                }
            }
            row[x] = vcc.gime[32+index]&63;
        }
    }
}
