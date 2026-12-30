// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef Q9_VCC_MACHINE_INTERNAL_H
#define Q9_VCC_MACHINE_INTERNAL_H
#include "machine.h"
#include "disk.h"

struct vcc_machine {
    uint8_t ram[512*1024];
    const uint8_t *basic, *disk_rom;
    size_t disk_rom_size;
    struct vcc_disk disk;
    uint8_t gime[48], pia[2][4], ddr[2][2], irq, firq;
    unsigned sam, all_ram, timer, frames, joy[2], buttons;
    uint64_t keys;
};

extern __attribute__((visibility("hidden"))) struct vcc_machine vcc;
void vcc_diagnostic_bus(uint8_t *flat_memory);
#endif
