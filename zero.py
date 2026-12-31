"""Stage the selected games for an ARM32 Q9 /dd volume."""
import argparse
import os
import sys
from pathlib import Path

from game_package import package, GAME_COMMANDS
from paramblock_games import commands, osroot, root

sys.path.insert(0, str(osroot/'kernel/ports/arm32'))
sys.path.insert(0, str(osroot/'tools/image/common'))
from program_builder import ProgramBuilder
from distribution import manifest, stage
from verify_distribution import read_stage, verify_collection


def assemble(base, games, destination):
    entries = dict(read_stage(base))
    prefix = 'ZERO/' if 'ZERO/startup' in entries else ''
    loader = entries.pop('q9zero.img')
    if any(not path.startswith(prefix) for path in entries):
        raise ValueError('Unexpected file outside the Pi Zero /dd directory')
    core = {path[len(prefix):]: data for path, data in entries.items()}
    boot = [('q9boot', core.pop('q9boot')), ('q9zero.img', loader)]
    # Generate the Games menu using the commands in this complete image.
    files = {path: source for path, source in games.items() if path.startswith('CMDS/')}
    commands = {Path(path).name for path in (*core, *files) if path.startswith('CMDS/')}
    files.update(package(commands))
    result = manifest(core.items(), files.items(), boot=boot)
    verify_collection('pizero', [(path, source.read_bytes() if isinstance(source, Path) else source)
                                 for path, source in result.items()], files.items())
    stage(destination, {prefix + path if path != 'q9zero.img' else path: source
                        for path, source in result.items()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--os-build', type=Path, help='assemble a complete SD tree from this ARM32 build')
    args = parser.parse_args()
    out = root/'build/zero'
    tools = Path(os.getenv('Q9_TOOLS_ROOT', osroot.parent/'Q9-Tools')).resolve()
    builder = ProgramBuilder(out, tools)
    files = dict(package(GAME_COMMANDS))

    def compile_game(name, sources, extra=()):
        # The pinned engines predate GCC's signedness and unused checks.
        flags = ['-fwrapv', '-Wno-sign-compare', '-Wno-unused-parameter']
        if name == 'kalah':
            flags.extend(['-Wno-char-subscripts', '-Wno-unused-variable'])
        if name == 'agi':
            flags.extend(['-Wno-implicit-fallthrough', '-Wno-type-limits',
                          '-Wno-unused-but-set-variable', '-Wno-unused-variable'])
        files['CMDS/'+name] = builder.build(name, sources, [*extra, *flags])

    commands(out, compile_game)
    stage(out/'DD', files, link=True)
    print('Staged', len(files), 'files in', out/'DD')
    if args.os_build:
        assemble(args.os_build/'rootfs/DD', files, out/'system/DD')
        print('Verified complete Pi Zero distribution in', out/'system/DD')


if __name__ == '__main__':
    main()
