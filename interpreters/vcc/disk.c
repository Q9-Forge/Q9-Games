// SPDX-License-Identifier: GPL-3.0-or-later
/* FD-502 register and scanline timing, based on VCC Plus's Fd502Device. */
#include "disk.h"
#include "machine.h"
#include "mc6809.h"

enum { BUSY=1, DRQ=2, TRACK_ZERO=4, LOST_DATA=4, NOT_FOUND=16, PROTECTED=64, IDLE=16 };

static int selected(const struct vcc_disk *d)
{
    return (d->control & 0x47) == 1 && d->size;
}

static void finish(struct vcc_disk *d, unsigned result)
{
    d->status = result;
    d->command = IDLE;
    d->transfer = NULL;
    if (d->control & 0x20) MC6809AssertInterupt(3,0);
}

static void prepare(struct vcc_disk *d)
{
    size_t offset = d->head * VCC_TRACK_BYTES;
    if (!selected(d) || offset >= d->size || d->head != d->track) {
        finish(d, NOT_FOUND);
        return;
    }
    if (d->command == 12) {
        d->address[0] = d->track;
        d->address[1] = 0;
        d->address[2] = d->index / 176 % VCC_SECTORS + 1;
        d->address[3] = 1;
        unsigned crc = 0xffff;
        const uint8_t mark[] = {0xa1,0xa1,0xa1,0xfe};
        for (unsigned i=0;i<8;++i) {
            crc ^= (unsigned)(i<4 ? mark[i] : d->address[i-4]) << 8;
            for (unsigned bit=0;bit<8;++bit)
                crc = (crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0);
        }
        d->address[4] = crc >> 8;
        d->address[5] = crc;
        d->transfer = d->address;
        d->length = sizeof d->address;
    } else if (d->sector && d->sector <= VCC_SECTORS) {
        d->transfer = d->image + offset + (d->sector-1) * VCC_SECTOR_BYTES;
        d->length = VCC_SECTOR_BYTES;
        ++d->reads;
    } else {
        finish(d,NOT_FOUND);
        return;
    }
    d->status = BUSY | DRQ;
    d->cursor = 0;
    d->quiet_lines = 0;
}

uint8_t vcc_fdc_read(struct vcc_disk *d, unsigned port)
{
    switch (port) {
    case 0x48: return d->status;
    case 0x49: return d->track;
    case 0x4a: return d->sector;
    case 0x4b:
        if (!d->transfer || !(d->control & 8) || d->cursor == d->length) return d->data;
        d->data = d->transfer[d->cursor++];
        d->quiet_lines = 0;
        if (d->cursor == d->length) {
            if (d->command == 9) {
                ++d->sector;
                prepare(d);
            } else d->status = BUSY;
        }
        return d->data;
    default: return 0;
    }
}

void vcc_fdc_write(struct vcc_disk *d, unsigned port, uint8_t value)
{
    switch (port) {
    case 0x40:
        if (d->command != IDLE && ((value ^ d->control) & 0x47)) finish(d, NOT_FOUND);
        d->control = value;
        break;
    case 0x49: if (d->command == IDLE) d->track = value; break;
    case 0x4a: if (d->command == IDLE) d->sector = value; break;
    case 0x4b: if (d->command == IDLE) d->data = value; break;
    case 0x48: {
        unsigned command = value >> 4;
        if (command == 13) {
            d->command = IDLE;
            d->status = 0;
            d->transfer = NULL;
            d->index_status = 1;
            if (value & 15) MC6809AssertInterupt(3,0);
        } else if (d->command == IDLE) {
            d->command = command;
            d->index_status = command < 8;
            d->status = BUSY;
            d->quiet_lines = 0;
            if (command == 8 || command == 9 || command == 12) prepare(d);
            else if (command >= 8)
                finish(d, (command == 10 || command == 11 || command == 15) ? PROTECTED : NOT_FOUND);
        }
        break;
    }
    }
}

void vcc_fdc_tick(struct vcc_disk *d)
{
    if (!(d->control & 8)) return;
    d->index = (d->index+1) % 3144;
    if (d->index_status && selected(d))
        d->status = (d->status & ~DRQ) | (d->index > 3114 ? DRQ : 0);
    if (d->command == IDLE) return;
    if (++d->quiet_lines <= 5) return;
    if (d->command < 8) {
        if (d->command < 2) {
            unsigned target = d->command ? d->data : 0;
            d->stepping = d->head > target ? -1 : 1;
            d->head = d->track = target;
        } else {
            if (d->command >= 4) d->stepping = d->command < 6 ? 1 : -1;
            if ((d->stepping > 0 && d->head < 255) || (d->stepping < 0 && d->head))
                d->head += d->stepping;
            if (d->command & 1) d->track = d->head;
        }
        finish(d, (d->head ? 0 : TRACK_ZERO) | (selected(d) ? PROTECTED : 0));
    } else finish(d, d->cursor == d->length ? 0 : LOST_DATA);
}
