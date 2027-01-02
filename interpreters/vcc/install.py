"""Stage or publish the same VCC package layout for each supported Q9 target."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


root = Path(__file__).resolve().parents[2]
os_root = Path(os.environ.get('Q9_OS_ROOT', root.parent / 'Q9-OS')).resolve()
sys.path[:0] = [str(os_root / 'tools'), str(os_root / 'tools/image/common')]
from q9build.module_format import MODULE_SYNC, X86_64_MODULE_SYNC, check_command

manifest = Path(__file__).with_name('manifest.json')
layout = json.loads(manifest.read_text())


def plan(target, media):
    command = root / layout['targets'][target]
    sync = {'arm64': MODULE_SYNC, 'x86-64': X86_64_MODULE_SYNC}[target]
    check_command(target, 'vcc', command.read_bytes(), sync)
    paths = layout['media']
    sizes = {'basic': {32768}, 'disk_rom': {8192, 16384},
             'joust': {tracks * 18 * 256 for tracks in (35, 40, 80)},
             'pacos9': {tracks * 18 * 256 for tracks in (35, 40, 70, 80, 160)}}
    for role, path in media.items():
        if path.stat().st_size not in sizes[role]:
            raise ValueError(f'Unexpected size for {role}: {media[role]}')
    roms = ' '.join('/dd/' + paths[role] for role in ('basic', 'disk_rom'))
    files = {layout['command']: command, **{paths[role]: path for role, path in media.items()},
             layout['manifest']: manifest}
    files[layout['launcher']] = f'vcc <>>>/w {roms} /dd/{paths["joust"]} JOUST &\r'.encode('ascii')
    if 'pacos9' in media:
        files[layout['pacos9_launcher']] = (
            f'vcc <>>>/w {roms} /dd/{paths["pacos9"]} --dos --space-fire &\r'.encode('ascii'))
    return files


def directories(files):
    parents = {parent for path in files for parent in Path(path).parents if parent.parts}
    return ['/dd/' + path.as_posix() for path in sorted(parents, key=lambda p: (len(p.parts), p.parts))]


def publish(address, identity, files):
    client = [sys.executable, str(os_root/'tools/image/q9ssh.py'), '--address', address,
              '--identity', str(identity)]
    for name in directories(files):
        if subprocess.run([*client, '--exec', 'dir ' + name], stdout=subprocess.DEVNULL).returncode:
            subprocess.run([*client, '--exec', 'makdir ' + name], check=True)
    with tempfile.TemporaryDirectory(prefix='q9-vcc-install-') as folder:
        batch = []
        for name, source in files.items():
            if isinstance(source, bytes):
                path = Path(folder) / Path(name).name
                path.write_bytes(source)
            else:
                path = source
            top, rest = name.split('/', 1)
            batch.extend(('--sync', str(path), f'/dd/{top.lower()}/{rest}'))
        subprocess.run([*client, *batch], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('target', choices=layout['targets'])
    parser.add_argument('--basic', required=True, type=Path)
    parser.add_argument('--disk-rom', required=True, type=Path)
    parser.add_argument('--joust', required=True, type=Path)
    parser.add_argument('--pacos9', type=Path, help='include a local bootable Pac-OS9 disk')
    output = parser.add_mutually_exclusive_group(required=True)
    output.add_argument('--stage', type=Path, help='assemble the package under this Q9 /dd tree')
    output.add_argument('--address', help='publish to an enrolled Q9 machine over SSH')
    parser.add_argument('--identity', type=Path)
    args = parser.parse_args()
    if args.address and not args.identity:
        parser.error('--address requires the machine’s enrolled --identity')
    media = {'basic': args.basic, 'disk_rom': args.disk_rom, 'joust': args.joust}
    if args.pacos9:
        media['pacos9'] = args.pacos9
    files = plan(args.target, media)
    if args.stage:
        from distribution import stage
        stage(args.stage, files, index_name='vcc-files.json')
        print('Staged', len(files), 'VCC files in', args.stage)
    else:
        publish(args.address, args.identity, files)


if __name__ == '__main__':
    main()
