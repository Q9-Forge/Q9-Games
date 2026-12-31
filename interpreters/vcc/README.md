# VCC CoCo 3 on Q9

VCC runs a 6809 CoCo 3 with 512 KiB of RAM, GIME graphics and text, the CoCo keyboard matrix, joystick input, and an FD-502 drive. The machine core is shared by the Q9 ARM64 and x86-64 commands. It uses the standard Q9 graphics and input interfaces. On current Q9 builds, VCC submits the full 640×240 CoCo frame so that 80-column glyphs retain their individual pixels. Older Q9 builds use the 320×200 canvas.

Build from Q9-Games with the active Q9 checkout selected:

```sh
Q9_OS_ROOT=../Q9-OS-macpro11 python3 build.py --vcc
Q9_OS_ROOT=../Q9-OS-macpro11 python3 build.py --x86-64 --vcc
```

Provide your own 32 KiB CoCo 3 ROM, an 8 or 16 KiB Disk BASIC ROM, and a raw DSK image. VCC supports 35-, 40-, and 80-track images and reads side information from a NitrOS-9 RBF disk descriptor. The build contains no ROMs or game images. At the Q9 prompt, run:

```text
vcc /dd/GAMES/coco3.rom /dd/GAMES/disk11.rom /dd/GAMES/joust.dsk JOUST
```

Omit `JOUST` to start at the Disk BASIC prompt. Supply an optional BASIC program name to run it at startup. Keyboard input goes to the CoCo matrix. Point inside the canvas to move the emulated joystick and click to fire, or use the arrow keys and Tab. Space types a space by default. Home sends CoCo CLEAR, and Esc sends CoCo BREAK. The arrow keys reach the
CoCo keyboard and move the emulated joystick. In the Pac-OS9 launcher's
graphics mode, the arrows steer with the joystick alone. Press Ctrl-] to exit VCC. Joust keyboard controls include `5` to insert a coin, `1` to start, `A`/`S` to move, and `C` to flap. Disk images are read-only, so in-game scores cannot be saved to the mounted image. Audio output and physical USB gamepad input are outside this build.

For Pac-OS9, use an existing NitrOS-9 Level 2 disk with `pacos9` in `CMDS`.
Its startup procedure should load the standard graphics fonts before launching
the game:

```text
link shell
load utilpak1
merge /dd/sys/stdfonts
pacos9</1
```

Use `--dos` in place of the BASIC program name to boot the disk. DOS mode
keeps floppy writes in memory so Pac-OS9 can create its score file and continue
into the maze. The source DSK is unchanged. The `pacos9` launcher adds `--space-fire` so
Space selects the right joystick and confirms the player count in graphics
mode. Space returns to typing when the guest switches to text mode. Tab also
works as Fire. Use `--dos` by itself to keep Space available for typing in
guest graphics modes too. Steer with the arrow keys.

`vcc --selftest` checks CPU execution, interrupts, keyboard scanning, joystick input, sector readback and write protection with original test data. To verify loading a local Joust image in QEMU, use:

```sh
Q9_OS_ROOT=../Q9-OS-macpro11 python3 tests/vcc_qemu.py \
    ../Q9-OS-macpro11/build/desktop-tabs-qemu \
    --joust /path/to/coco3.rom /path/to/disk11.rom /path/to/joust.dsk
```

The build verifies the pinned VCC v2.1.0d CPU source from Joseph Forgione's VCC project. `cc2font.h` and `cc3font.h` retain VCC's copyright and GPL notices. The hardware adapter follows VCC's CoCo 3 register models and VCC Plus's FD-502 behavior. The corresponding source and build adapter are required when distributing the combined program under GPL-3.0-or-later. See the [VCC license](https://github.com/VCCE/VCC/blob/e4627f25614422d1db7434aa13bf449ee2d77861/license.txt).

## Installing the same layout on each machine

[The VCC package manifest](manifest.json) defines the command, launcher, media directory and installed manifest. The installer validates the native module ABI and media sizes, then uses Q9 SSH with hash readback. The only architecture-dependent file is `CMDS/vcc`. From Q9-Games, for example:

```sh
Q9_OS_ROOT=../Q9-OS-macpro11 python3 -m interpreters.vcc.install arm64 \
    --basic /path/to/coco3.rom --disk-rom /path/to/disk11.rom --joust /path/to/joust.dsk \
    --address 192.0.2.10 --identity ~/.ssh/q9-pi400
```

Use the target’s actual address. Select `x86-64` for the Mac Pro and Dell. Use `--stage path/to/DD` in place of `--address` and `--identity` to prepare the same layout for an offline image. Add `--pacos9 /path/to/pacos9.dsk` to include the NitrOS-9 game and its launcher. The native package targets are ARM64 and x86-64. At the Q9 prompt, `joust` and `pacos9` open the corresponding game in its own window.
