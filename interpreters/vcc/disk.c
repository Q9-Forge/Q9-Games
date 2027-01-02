// SPDX-License-Identifier: GPL-3.0-or-later
/* FD-502 register and scanline timing, based on VCC Plus's Fd502Device. */
#include "disk.h"
#include "machine.h"
#include "mc6809.h"
#include <string.h>

enum { BUSY=1, DRQ=2, TRACK_ZERO=4, LOST_DATA=4, NOT_FOUND=16, PROTECTED=64, IDLE=16 };

static int selected(const struct vcc_disk *d)
{
    return (d->control & 7) == 1 && d->size;
}

unsigned vcc_fdc_sides(const uint8_t *image, size_t size)
{
    if (size < VCC_SECTOR_BYTES) return 1;
    /* RBF disk descriptor: DD.TOT, DD.TKS, DD.FMT and DD.SPT.
       Require consistent geometry before interpreting a flat DSK as sided. */
    unsigned sectors = ((unsigned)image[0] << 16) | ((unsigned)image[1] << 8) | image[2];
    if ((image[16] & 1) && image[3] == VCC_SECTORS && image[17] == 0 &&
        image[18] == VCC_SECTORS && sectors * VCC_SECTOR_BYTES == size &&
        size % (2 * VCC_TRACK_BYTES) == 0) return 2;
    return 1;
}

static void finish(struct vcc_disk *d, unsigned result)
{
    d->status = result;
    d->command = IDLE;
    d->transfer = NULL;
    d->write_target = NULL;
    if (d->control & 0x20) MC6809AssertInterupt(3,0);
}

static void prepare(struct vcc_disk *d)
{
    unsigned side = (d->control >> 6) & 1;
    size_t offset = (d->head * d->sides + side) * VCC_TRACK_BYTES;
    if (!selected(d) || side >= d->sides || offset >= d->size || d->head != d->track) {
        finish(d, NOT_FOUND);
        return;
    }
    if (d->command == 12) {
        d->address[0] = d->track;
        d->address[1] = side;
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
        offset += (d->sector-1) * VCC_SECTOR_BYTES;
        if (d->command == 10 || d->command == 11) {
            d->write_target = d->scratch + offset;
            d->transfer = d->write_buffer;
        } else {
            d->transfer = d->image + offset;
            ++d->reads;
        }
        d->length = VCC_SECTOR_BYTES;
    } else {
        finish(d,NOT_FOUND);
        return;
    }
    d->status = BUSY | DRQ;
    d->cursor = 0;
    d->quiet_lines = 0;
}

static void write_sector_byte(struct vcc_disk *d, uint8_t value)
{
    if (!(d->control & 8)) return;
    if (!d->transfer) prepare(d);
    if (!d->write_target) return;
    d->quiet_lines = 0;
    if (d->cursor == d->length) {
        if (d->control & 0x80) finish(d,0);
        return;
    }
    d->write_buffer[d->cursor++] = value;
    if (d->cursor != d->length) return;
    memcpy(d->write_target,d->write_buffer,d->length);
    if (d->command == 11) {
        ++d->sector;
        prepare(d);
    } else d->status = BUSY;
}

uint8_t vcc_fdc_read(struct vcc_disk *d, unsigned port)
{
    switch (port) {
    case 0x48: return d->status;
    case 0x49: return d->track;
    case 0x4a: return d->sector;
    case 0x4b:
        if (!(d->control & 8) || (d->command != 8 && d->command != 9 && d->command != 12))
            return d->data;
        if (!d->transfer) prepare(d);
        if (!d->transfer) return d->data;
        if (d->cursor == d->length) {
            /* A HALT-driven guest has stored the last byte and attempted its
               next read. Signal NMI before it can store a duplicate byte. */
            if (d->control & 0x80) finish(d, 0);
            return d->data;
        }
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
        /* NitrOS-9 selects the head after starting a read. Once bytes have
           moved, a selection change aborts the in-progress transfer. */
        if (d->transfer && ((value ^ d->control) & 0x47)) finish(d, NOT_FOUND);
        d->control = value;
        break;
    case 0x49: if (d->command == IDLE) d->track = value; break;
    case 0x4a: if (d->command == IDLE) d->sector = value; break;
    case 0x4b:
        if (d->command == 10 || d->command == 11) write_sector_byte(d,value);
        else if (d->command == IDLE) d->data = value;
        break;
    case 0x48: {
        unsigned command = value >> 4;
        if (command == 13) {
            d->command = IDLE;
            d->status = 0;
            d->transfer = NULL;
            d->write_target = NULL;
            d->index_status = 1;
            if (value & 15) MC6809AssertInterupt(3,0);
        } else if (d->command == IDLE) {
            d->command = command;
            d->index_status = command < 8;
            d->status = BUSY;
            d->quiet_lines = 0;
            if (command == 8 || command == 9 || command == 12 ||
                (d->scratch && (command == 10 || command == 11))) d->status |= DRQ;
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
        finish(d, (d->head ? 0 : TRACK_ZERO) | (selected(d) && !d->scratch ? PROTECTED : 0));
    } else finish(d, d->transfer && d->cursor == d->length ? 0 : LOST_DATA);
}
