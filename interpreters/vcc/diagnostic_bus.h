// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef VCC_DIAGNOSTIC_BUS_H
#define VCC_DIAGNOSTIC_BUS_H

/* The VCC CPU supplies big-endian 6809 bus addresses and values. */
unsigned char MemRead8(unsigned short address);
unsigned short MemRead16(unsigned short address);
void MemWrite8(unsigned char value, unsigned short address);
void MemWrite16(unsigned short value, unsigned short address);
void SetMapType(unsigned char type);

#endif
