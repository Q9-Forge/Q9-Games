// SPDX-License-Identifier: GPL-3.0-or-later
/* CoCo 3 memory and I/O around the VCC 6809. Register layout follows
 * VCC's tcc1014mmu, tcc1014registers, mc6821 and keyboard devices. */
#include <string.h>
#include "diagnostic_bus.h"
#include "machine.h"
#include "machine_internal.h"
#include "mc6809.h"

struct vcc_machine vcc;
static uint8_t *diagnostic;

void vcc_diagnostic_bus(uint8_t *flat_memory)
{
    diagnostic = flat_memory;
}

static void interrupts(void)
{
    unsigned pia_irq = (vcc.pia[0][1] & 0x81) == 0x81 || (vcc.pia[0][3] & 0x81) == 0x81;
    if (vcc.irq || pia_irq) MC6809AssertInterupt(1,0);
    else MC6809DeAssertInterupt(1);
    if (vcc.firq) MC6809AssertInterupt(2,0);
    else MC6809DeAssertInterupt(2);
}

static void gime_event(unsigned event)
{
    if ((vcc.gime[0] & 0x10) && (vcc.gime[3] & event)) vcc.firq |= event;
    else if ((vcc.gime[0] & 0x20) && (vcc.gime[2] & event)) vcc.irq |= event;
}

static unsigned page_for(uint16_t address)
{
    if (address >= 0xfe00 && (vcc.gime[0] & 8)) return 63;
    unsigned slot = address >> 13;
    return (vcc.gime[0] & 0x40) ? vcc.gime[16 + (vcc.gime[1] & 1) * 8 + slot] & 63 : 56 + slot;
}

static uint8_t pia_read(unsigned unit, unsigned reg)
{
    uint8_t *pia = vcc.pia[unit];
    if (reg & 1) return pia[reg];
    if (!(pia[reg+1] & 4)) return vcc.ddr[unit][reg/2];
    pia[reg+1] &= 0x3f;
    interrupts();
    if (unit || reg) return pia[reg];
    unsigned pins = 127;
    for (unsigned col=0;col<8;++col)
        if (!(pia[2] & (1u<<col))) pins &= ~(uint8_t)(vcc.keys >> (col * 8));
    unsigned mux = (pia[1] >> 3 & 1) | (pia[3] >> 2 & 2);
    unsigned axis = vcc.joy[mux & 1];
    if (axis && axis >= (vcc.pia[1][0] >> 2)) pins |= 0x80;
    return pins & ~vcc.buttons;
}

static void pia_write(unsigned unit, unsigned reg, uint8_t value)
{
    uint8_t *pia = vcc.pia[unit];
    if (reg & 1) pia[reg] = (pia[reg] & 0xc0) | (value & 0x3f);
    else if (pia[reg+1] & 4) pia[reg] = value;
    else vcc.ddr[unit][reg/2] = value;
}

unsigned char MemRead8(unsigned short address)
{
    if (diagnostic) return diagnostic[address];
    if (address >= 0xff00) {
        unsigned reg = address & 255;
        if (reg < 4 || (reg >= 0x20 && reg < 0x24)) return pia_read(reg >> 5, reg & 3);
        if (reg >= 0xf0) return vcc.basic[0x3f00 + reg];
        if (reg >= 0x90 && reg <= 0xbf) {
            if (reg == 0x92 || reg == 0x93) {
                uint8_t *status = reg == 0x92 ? &vcc.irq : &vcc.firq;
                unsigned old = *status;
                *status = 0;
                interrupts();
                return old;
            }
            if (reg == 0x94 || reg == 0x95) return 0x7e;
            return vcc.gime[reg-0x90];
        }
        return vcc_fdc_read(&vcc.disk,reg);
    }
    unsigned page = page_for(address), offset = address & 8191;
    if (vcc.all_ram || page < 60 || (address >= 0xfe00 && (vcc.gime[0] & 8)))
        return vcc.ram[page*8192 + offset];
    unsigned mode = vcc.gime[0] & 3;
    if (mode == 2 || (mode < 2 && page < 62)) return vcc.basic[(page-60)*8192 + offset];
    return vcc.disk_rom[((page-62u)*8192 + offset) & (vcc.disk_rom_size-1)];
}

void MemWrite8(unsigned char value, unsigned short address)
{
    if (diagnostic) { diagnostic[address] = value; return; }
    if (address < 0xff00) {
        unsigned page = page_for(address);
        if (vcc.all_ram || page < 60 || (address >= 0xfe00 && (vcc.gime[0] & 8)))
            vcc.ram[page*8192 + (address & 8191)] = value;
        return;
    }
    unsigned reg = address & 255;
    if (reg < 4 || (reg >= 0x20 && reg < 0x24)) pia_write(reg >> 5,reg & 3,value);
    else if (reg >= 0x90 && reg <= 0xbf) {
        vcc.gime[reg-0x90] = value;
        if (reg == 0x94) vcc.timer = 0;
    } else if (reg >= 0xc0 && reg <= 0xdf) {
        unsigned bit = 1u << ((reg-0xc0)/2);
        vcc.sam = (vcc.sam & ~bit) | ((reg & 1) ? bit : 0);
        vcc.all_ram = (vcc.sam >> 15) & 1;
    } else vcc_fdc_write(&vcc.disk,reg,value);
}

unsigned short MemRead16(unsigned short address)
{
    unsigned hi = MemRead8(address);
    return (hi << 8) | MemRead8(address+1);
}

void MemWrite16(unsigned short value, unsigned short address)
{
    MemWrite8(value >> 8,address);
    MemWrite8(value,address+1);
}

void SetMapType(unsigned char type)
{
    vcc.all_ram = type != 0;
}

void vcc_reset(const uint8_t *basic, const uint8_t *disk_rom, size_t rom_size,
               const uint8_t *disk, size_t disk_size)
{
    diagnostic = NULL;
    memset(&vcc,0,sizeof vcc);
    for (size_t i=0;i<sizeof vcc.ram;i+=2) vcc.ram[i] = 255;
    vcc.basic = basic;
    vcc.disk_rom = disk_rom;
    vcc.disk_rom_size = rom_size;
    vcc.disk = (struct vcc_disk){.image=disk,.size=disk_size,.sides=vcc_fdc_sides(disk,disk_size),
                                 .command=16,.stepping=1,.index_status=1};
    vcc_joystick(32,32,0);
    MC6809Init();
    MC6809Reset();
}

void vcc_frame(void)
{
    ++vcc.frames;
    for (unsigned line=0;line<262;++line) {
        vcc_fdc_tick(&vcc.disk);
        vcc.pia[0][1] |= 0x80;
        gime_event(16);
        if (line == 240) {
            vcc.pia[0][3] |= 0x80;
            gime_event(8);
        }
        unsigned period = ((vcc.gime[4] & 15) << 8) | vcc.gime[5];
        if (period) {
            vcc.timer += (vcc.gime[1] & 0x20) ? 228 : 1;
            if (vcc.timer >= period+2) {
                vcc.timer %= period+2;
                gime_event(32);
            }
        }
        interrupts();
        MC6809Exec((vcc.sam & 0x1800) || (vcc.gime[6] & 1) ? 114 : 57);
    }
}

void vcc_enable_scratch_disk(uint8_t *disk)
{
    if (disk == vcc.disk.image) vcc.disk.scratch = disk;
}

void vcc_keyboard(uint64_t matrix)
{
    if (matrix != vcc.keys) gime_event(2);
    vcc.keys = matrix;
}

void vcc_joystick(unsigned x, unsigned y, unsigned buttons)
{
    vcc.joy[0] = x > 63 ? 63 : x;
    vcc.joy[1] = y > 63 ? 63 : y;
    vcc.buttons = buttons & 15;
}

uint64_t vcc_key(unsigned ch)
{
    if (ch >= 'a' && ch <= 'z') ch -= 'a'-'A';
    const uint64_t shift = UINT64_C(1) << 62;
    if (ch >= '@' && ch <= 'Z') return UINT64_C(1) << ((ch-'@')%8*8 + (ch-'@')/8);
    if (ch >= '0' && ch <= '9') return UINT64_C(1) << ((ch-'0')%8*8 + 4 + (ch-'0')/8);
    if (ch == ':' || ch == ';') return UINT64_C(1) << ((ch-'0')%8*8 + 5);
    switch (ch) {
    case ' ': return UINT64_C(1) << 59;
    case '\r': case '\n': return UINT64_C(1) << 6;
    case VCC_KEY_CLEAR: return UINT64_C(1) << 14;
    case VCC_KEY_UP: return UINT64_C(1) << 27;
    case VCC_KEY_DOWN: return UINT64_C(1) << 35;
    case VCC_KEY_RIGHT: return UINT64_C(1) << 51;
    case VCC_KEY_LEFT: case 8: case 127: return UINT64_C(1) << 43;
    case 27: return UINT64_C(1) << 22;
    case '"': return shift | vcc_key('2');
    case '!': return shift | vcc_key('1');
    case '#': return shift | vcc_key('3');
    case '$': return shift | vcc_key('4');
    case '%': return shift | vcc_key('5');
    case '&': return shift | vcc_key('6');
    case '\'': return shift | vcc_key('7');
    case '(': return shift | vcc_key('8');
    case ')': return shift | vcc_key('9');
    case '*': return shift | vcc_key(':');
    case '+': return shift | vcc_key(';');
    case '<': return shift | vcc_key(',');
    case '>': return shift | vcc_key('.');
    case '?': return shift | vcc_key('/');
    case '=': return shift | vcc_key('-');
    case ',': return UINT64_C(1) << 37;
    case '-': return UINT64_C(1) << 45;
    case '.': return UINT64_C(1) << 53;
    case '/': return UINT64_C(1) << 61;
    default: return 0;
    }
}

unsigned vcc_disk_reads(void)
{
    return vcc.disk.reads;
}

int vcc_gime_graphics(void)
{
    return !(vcc.gime[0] & 128) && (vcc.gime[8] & 128);
}
