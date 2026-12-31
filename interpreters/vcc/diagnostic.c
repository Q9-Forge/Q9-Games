// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "diagnostic_bus.h"
#include "machine_internal.h"
#include "mc6809.h"

enum {
    RESET_ENTRY = 0x2000,
    IRQ_ENTRY = 0x2100,
    RESET_VECTOR = 0xfffe,
    IRQ_VECTOR = 0xfff8,
    RESULT = 0x0400
};
static uint8_t memory[65536];

static int cpu_diagnostic(void)
{
    static const uint8_t program[] = {
        0x10, 0xce, 0x7f, 0x00, /* LDS #$7f00 */
        0x1c, 0xef,             /* ANDCC #$ef: enable IRQ */
        0x8e, 0x04, 0x00,       /* LDX #RESULT */
        0x86, 0x2a,             /* LDA #$2a */
        0x8d, 0x05,             /* BSR increment */
        0xa7, 0x84,             /* STA ,X */
        0x13,                   /* again: SYNC */
        0x20, 0xfd,             /* BRA again */
        0x4c, 0x39              /* increment: INCA; RTS */
    };
    static const uint8_t interrupt[] = {
        0x86, 0x5a,             /* LDA #$5a */
        0xb7, 0x04, 0x01,       /* STA RESULT+1 */
        0x3b                    /* RTI */
    };
    vcc_diagnostic_bus(memory);
    memcpy(memory + RESET_ENTRY, program, sizeof program);
    memcpy(memory + IRQ_ENTRY, interrupt, sizeof interrupt);
    MemWrite16(RESET_ENTRY, RESET_VECTOR);
    MemWrite16(IRQ_ENTRY, IRQ_VECTOR);
    MC6809Init();
    MC6809Reset();
    MC6809Exec(128);
    if (memory[RESULT] != 0x2b || memory[RESULT + 1] != 0) {
        puts("VCC 6809 reset or subroutine diagnostic failed");
        return 1;
    }
    MC6809AssertInterupt(1, 0);
    MC6809Exec(128);
    MC6809DeAssertInterupt(1);
    if (memory[RESULT + 1] != 0x5a) {
        puts("VCC 6809 IRQ diagnostic failed");
        return 1;
    }
    puts("VCC 6809 diagnostic passed (reset, stack, memory and IRQ)");
    return 0;
}


/* Use original fixture bytes to exercise hardware without requiring ROMs. */
static int io_diagnostic(void)
{
    static const uint8_t basic[VCC_BASIC_SIZE];
    static const uint8_t disk_rom[8192];
    static const uint8_t track[VCC_TRACK_BYTES] = {0x31,0x72};
    vcc_reset(basic,disk_rom,sizeof disk_rom,track,sizeof track);
    MemWrite8(4,0xff01);
    MemWrite8(4,0xff03);
    MemWrite8(0xfd,0xff02); /* Scan column 1. */
    vcc_keyboard(vcc_key('A'));
    if (MemRead8(0xff00)&1) return 1;
    vcc_keyboard(0);
    if (!(MemRead8(0xff00)&1)) return 1;
    vcc_keyboard(vcc_key(' '));
    MemWrite8(0x7f,0xff02); /* Keyboard scan sees Space and no extra row. */
    if ((MemRead8(0xff00)&0x7f)!=0x77) return 1;
    MemWrite8(0xff,0xff02); /* Space leaves the joystick buttons released. */
    if ((MemRead8(0xff00)&0x7f)!=0x7f) return 1;
    vcc_keyboard(0);
    static const unsigned keys[] = {VCC_KEY_CLEAR, VCC_KEY_UP, VCC_KEY_DOWN, VCC_KEY_RIGHT, VCC_KEY_LEFT};
    static const uint8_t columns[] = {1,3,4,6,5};
    for (unsigned i=0;i<sizeof keys/sizeof keys[0];++i) {
        vcc_keyboard(vcc_key(keys[i]));
        MemWrite8((uint8_t)~(1u<<columns[i]),0xff02);
        if ((MemRead8(0xff00)&0x7f)!=(i ? 0x77 : 0x3f)) return 1;
    }
    vcc_keyboard(0);
    MemWrite8(0xff,0xff02);
    MemWrite8(4,0xff21);
    MemWrite8(32<<2,0xff20);
    vcc_joystick(63,0,1);
    if ((MemRead8(0xff00)&0x81)!=0x80) return 1;
    MemWrite8(12,0xff01); /* Select joystick Y. */
    if (MemRead8(0xff00)&0x80) return 1;
    MemWrite8(9,0xff40);
    MemWrite8(1,0xff4a);
    MemWrite8(0x80,0xff48);
    if ((MemRead8(0xff48)&3)!=3 || MemRead8(0xff4b)!=0x31 || MemRead8(0xff4b)!=0x72) return 1;
    for (unsigned i=2;i<VCC_SECTOR_BYTES;++i) if (MemRead8(0xff4b)!=0) return 1;
    for (unsigned i=0;i<6;++i) vcc_fdc_tick(&vcc.disk);
    MemWrite8(0xa0,0xff48);
    if (!(MemRead8(0xff48)&64) || vcc_disk_reads()!=1) return 1;

    static uint8_t rbf[2*VCC_TRACK_BYTES] = {
        [2]=2*VCC_SECTORS, [3]=VCC_SECTORS, [16]=3, [18]=VCC_SECTORS,
        [VCC_TRACK_BYTES]=0x5a
    };
    vcc_reset(basic,disk_rom,sizeof disk_rom,rbf,sizeof rbf);
    vcc_enable_scratch_disk(rbf);
    MemWrite8(9,0xff40);
    MemWrite8(1,0xff4a);
    MemWrite8(0x80,0xff48);
    MemWrite8(0x49,0xff40); /* NitrOS-9 changes the head after issuing READ. */
    if (MemRead8(0xff4b)!=0x5a) return 1;
    MemWrite8(0xd0,0xff48);
    MemWrite8(0xa0,0xff48);
    for (unsigned i=0;i<VCC_SECTOR_BYTES;++i) MemWrite8(i,0xff4b);
    for (unsigned i=0;i<6;++i) vcc_fdc_tick(&vcc.disk);
    if (MemRead8(0xff48) || rbf[0] || rbf[VCC_TRACK_BYTES+255]!=255) return 1;
    return 0;
}

int vcc_diagnostic(void)
{
    if (cpu_diagnostic()) return 1;
    if (io_diagnostic()) {
        puts("VCC CoCo 3 I/O diagnostic failed");
        return 1;
    }
    puts("VCC CoCo 3 I/O diagnostic passed (keyboard, joystick, read-only floppy)");
    return 0;
}
