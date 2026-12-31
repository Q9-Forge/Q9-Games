"""Check native VCC in a disposable x86-64 Q9 guest."""
import argparse
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

games = Path(__file__).resolve().parents[1]
os_root = Path(os.environ.get('Q9_OS_ROOT', games.parent / 'Q9-OS')).resolve()
image_tools = os_root / 'tools/image'
sys.path[:0] = [str(os_root / 'packaging'), str(os_root / 'tools'), str(image_tools / 'x86')]
from release import fat
from test_q9_volume import START, prepare
from test_usb import exchange

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('build', type=Path)
game = parser.add_mutually_exclusive_group()
game.add_argument('--joust', type=Path, nargs=3, metavar=('BASIC_ROM','DISK_ROM','DSK'))
game.add_argument('--pacos9', type=Path, nargs=3, metavar=('BASIC_ROM','DISK_ROM','DSK'))
args = parser.parse_args()
build = args.build.resolve()
root = build / 'rootfs/Q9X64'
module = games / 'build/x86-64/DD/CMDS/vcc'
with TemporaryDirectory() as tmp:
    work = Path(tmp)
    files = {path.relative_to(root.parent).as_posix(): path.read_bytes()
             for path in root.rglob('*') if path.is_file()}
    files['Q9X64/CMDS/vcc'] = module.read_bytes()
    media = ['coco3.rom', 'disk11.rom', 'pacos9.dsk' if args.pacos9 else 'joust.dsk']
    image = args.pacos9 or args.joust
    if image:
        for name, path in zip(media, image):
            files['Q9X64/GAMES/' + name] = path.read_bytes()
    partitioned = fat(files, work)
    disk = work / 'disk.img'
    prepare(disk)
    with partitioned.open('rb') as source, disk.open('r+b') as dest:
        source.seek(int.from_bytes(source.read(512)[454:458], 'little') * 512)
        dest.seek(START * 512)
        shutil.copyfileobj(source, dest)
    with subprocess.Popen([
        'qemu-system-x86_64', '-cpu', 'max', '-m', '1024', '-nodefaults',
        '-device', 'VGA', '-usb',
        '-drive', f'file={build / "q9-usb.img"},if=none,id=u,format=raw,snapshot=on',
        '-device', 'usb-storage,drive=u,bootindex=1', '-device', 'ich9-ahci,id=sata',
        '-drive', f'file={disk},if=none,id=d,format=raw',
        '-device', 'ide-hd,drive=d,bus=sata.0',
        '-display', 'none', '-serial', 'stdio', '-monitor', 'none', '-nic', 'none', '-no-reboot',
    ], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as vm:
        try:
            assert b'Q9-OS/x86-64' in exchange(vm, timeout=60)
            reply = exchange(vm, 'vcc --selftest')
            assert b'VCC 6809 diagnostic passed (reset, stack, memory and IRQ)' in reply, reply
            assert b'VCC CoCo 3 I/O diagnostic passed' in reply, reply
            print('PASS native x86-64 VCC CPU and I/O diagnostics in QEMU')
            if image:
                paths = ' '.join('/dd/GAMES/' + name for name in media)
                command = '--dos' if args.pacos9 else 'JOUST'
                reply = exchange(vm, f'vcc --boot-test {paths} {command}', timeout=60)
                report = re.search(rb'VCC boot check: (\d+) sector reads, screen ([0-9a-f]+) -> ([0-9a-f]+)', reply)
                assert report and int(report[1]) >= (380 if args.pacos9 else 500) and report[2] != report[3] and b'GIME graphics active' in reply, reply
                print(report[0].decode())
        finally:
            vm.kill()
