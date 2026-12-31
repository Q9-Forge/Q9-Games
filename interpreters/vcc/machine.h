// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef Q9_VCC_MACHINE_H
#define Q9_VCC_MACHINE_H
#include <stddef.h>
#include <stdint.h>

enum { VCC_WIDTH = 640, VCC_HEIGHT = 240, VCC_BASIC_SIZE = 32768, VCC_DISK_ROM_MAX = 16384,
       VCC_SECTORS = 18, VCC_SECTOR_BYTES = 256, VCC_TRACK_BYTES = VCC_SECTORS * VCC_SECTOR_BYTES };

enum { VCC_KEY_CLEAR = 256, VCC_KEY_UP, VCC_KEY_DOWN, VCC_KEY_RIGHT, VCC_KEY_LEFT };

void vcc_reset(const uint8_t *basic, const uint8_t *disk_rom, size_t rom_size,
               const uint8_t *disk, size_t disk_size);
void vcc_enable_scratch_disk(uint8_t *disk);
void vcc_frame(void);
void vcc_keyboard(uint64_t matrix);
void vcc_joystick(unsigned x, unsigned y, unsigned buttons);
void vcc_render(uint8_t *pixels, unsigned width);
uint64_t vcc_key(unsigned ch);
unsigned vcc_disk_reads(void);
int vcc_gime_graphics(void);
#endif
