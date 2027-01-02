// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef Q9_VCC_DISK_H
#define Q9_VCC_DISK_H
#include <stddef.h>
#include <stdint.h>

struct vcc_disk {
    const uint8_t *image, *transfer;
    uint8_t *scratch, *write_target;
    size_t size;
    unsigned sides, head, length, cursor, quiet_lines, reads, index;
    int stepping;
    uint8_t track, sector, data, control, status, command, address[6];
    uint8_t write_buffer[256];
    unsigned index_status;
};

uint8_t vcc_fdc_read(struct vcc_disk *disk, unsigned port);
unsigned vcc_fdc_sides(const uint8_t *image, size_t size);
void vcc_fdc_write(struct vcc_disk *disk, unsigned port, uint8_t value);
void vcc_fdc_tick(struct vcc_disk *disk);
#endif
