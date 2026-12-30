"""Build the host runner or an ARM64 Q9 command using the sibling Q9 trees."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from stories import DEFAULT, catalog, stage

root = Path(__file__).resolve().parent
os.chdir(root)
args = argparse.ArgumentParser()
target = args.add_mutually_exclusive_group()
target.add_argument('--kalah', action='store_true', help='build Kalah and Dead-Pan')
target.add_argument('--solitaire', action='store_true', help='build Pyramid Solitaire from the pinned local sources')
target.add_argument('--walk', action='store_true', help='build Walk 1.2 with its original icons')
target.add_argument('--cgfx', action='store_true', help='build the indexed CGFX landscape demo')
target.add_argument('--demo', action='store_true', help='build the Pi window demo launcher')
target.add_argument('--vcc', action='store_true', help='build the shared VCC CoCo 3 command')
target.add_argument('--agi', action='store_true', help='build the AGI v2 interpreter and free games')
args.add_argument('--x86-64', action='store_true', help='build a native x86-64 command')
args.add_argument('--host', action='store_true')
args.add_argument('--sanitize', action='store_true')
args.add_argument('--games', nargs='*', metavar='NAME',
                  help='select titles, all (AGI), or none for just the interpreter')
args.add_argument('--list', action='store_true', help='list available titles')
opts = args.parse_args()
if opts.agi:
    from games import sierra
    from game_package import FREE_AGI
    titles = [*FREE_AGI, *sierra.GAMES]
    if opts.list:
        print(*titles, sep='\n')
        sys.exit(0)
    selected = list(FREE_AGI) if opts.games is None else list(dict.fromkeys(opts.games))
    if selected == ['all']:
        selected = titles
    if set(selected) - set(titles):
        args.error('unknown AGI game, see --agi --list')
if opts.list:
    print(*DEFAULT, sep='\n')
    for name, (_, version, serial) in catalog().items():
        print(f'{name:20} release {version}, serial {serial.decode()}')
    sys.exit(0)
if opts.x86_64 and opts.host:
    args.error('select one target')
out = root / 'build' / ('x86-64' if opts.x86_64 else '')
out.mkdir(exist_ok=True,parents=True)
names = opts.games if opts.games is not None else DEFAULT
kernel = Path(os.getenv('Q9_OS_ROOT','../Q9-OS')).resolve()/'kernel/ports'/('x86_64' if opts.x86_64 else 'arm64')
command = 'agi' if opts.agi else 'zmachine'
sources = ['interpreters/zmachine/zmachine.c']
extra = []
if opts.kalah:
    from games.kalah.upstream import prepare
    command = 'kalah'
    sources = ['games/kalah/q9.c']
    extra = prepare(out, host=opts.host) + ([] if opts.host else ['-DKALAH_Q9'])
elif opts.solitaire:
    if opts.host or opts.games is not None:
        args.error('--solitaire builds the native Q9 command only')
    from games.solitaire.upstream import prepare
    command = 'solitaire'
    sources = ['games/solitaire/q9.c']
    extra = ['-I'+str(prepare(out))]
elif opts.walk:
    if opts.host or opts.games is not None:
        args.error('--walk builds the native Q9 command only')
    from games.walk.upstream import prepare
    command = 'walk'
    sources = ['games/walk/q9.c']
    extra = ['-I'+str(prepare(out))]
elif opts.cgfx:
    if opts.host or opts.games is not None:
        args.error('--cgfx builds the Q9 graphics demo only')
    command = 'cgfx'
    sources = ['demo/landscape.c']
elif opts.demo:
    if opts.host or opts.games is not None:
        args.error('--demo builds the Q9 launcher only')
    command = 'q9demo'
    sources = ['demo/q9demo.c']
elif opts.vcc:
    if opts.games is not None:
        args.error('--vcc takes ROM and disk paths at runtime')
    from interpreters.vcc.upstream import prepare
    source_dir, cpu_source = prepare(root / 'build', out)
    command = 'vcc'
    sources = ['interpreters/vcc/' + name + '.c' for name in ('frontend', 'diagnostic', 'machine', 'disk', 'video')] + [cpu_source]
    extra = ['-I' + str(source_dir), '-I' + str(root / 'interpreters/vcc')]
elif opts.agi:
    from agipack import stage as stage_agi
    from games.bayou.demo import resources
    from games.dept.game import resources as department
    from interpreters.agi.upstream import prepare
    if 'bayou' in selected:
        stage_agi('bayou', resources())
    if 'dept' in selected:
        stage_agi('dept', department(out))
    pinned = [name for name in selected if name in sierra.GAMES]
    if pinned:
        sierra.stage(pinned)
    src, sources = prepare(root/'build')
    sources += ['interpreters/agi/platform.c', 'interpreters/agi/resources.c', 'interpreters/agi/synth.c']
    extra = ['-I'+str(src), '-I'+str(kernel.parents[2]/'driver/video/common'), '-I'+str(kernel.parents[2]/'driver/video/pi400'),
             '-include','interpreters/agi/compat.h','-Wno-deprecated-non-prototype']

flags = ['-std=gnu11','-O2','-fwrapv']
def run(*cmd):
    subprocess.run(cmd, check=True)

if opts.host:
    if opts.sanitize:
        flags += ['-g','-fsanitize=address,undefined']
    run(os.getenv('CC','cc'), *flags, *extra, *sources, '-o', out/(command+'-host'))
    sys.exit(0)

tools = Path(os.getenv('Q9_TOOLS_ROOT','../Q9-Tools')).resolve()/'ports'
sys.path.insert(0,str(kernel))
if opts.x86_64:
    sys.path.insert(0,str(kernel.parents[2]/'tools'))
    from build_ssh import private_program
    from q9build.module_format import X86_64_MODULE_SYNC
else:
    from shared_module import build_shared
cc = os.getenv('Q9A_CC','clang')
ld = os.getenv('Q9A_LD','ld.lld')
nm = os.getenv('LLVM_NM') or shutil.which('llvm-nm') or '/opt/homebrew/opt/llvm/bin/llvm-nm'
cpu = (['--target=x86_64-none-elf','-mno-red-zone','-D__Q9_NATIVE64__=1','-DQ9_NATIVE_DATA_SIZE=4088']
       if opts.x86_64 else ['--target=aarch64-none-elf','-mcpu=cortex-a72','-mstrict-align','-ffixed-x28','-D__Q9_ARM64__=1'])
flags += [*cpu,'-ffreestanding','-fno-builtin','-mgeneral-regs-only',
          '-fno-stack-protector','-fpie','-fvisibility=hidden','-fno-jump-tables',
          f'-DQ9A_TOOL_NAME="{command}"',
          '-I'+str(tools/'common/include'),'-I'+str(kernel),
          '-I'+str(kernel.parents[2]/'include'),'-I'+str(kernel.parents[1]/'native'),'-I'+str(kernel.parents[2]/'lib/q9rt/native')]
libraries = []
if opts.cgfx or opts.walk or opts.solitaire or opts.vcc:
    from demo.cgfx import build
    cgfx = build(out, kernel, tools, cc, cpu if opts.x86_64 else None)
    extra += ['-I'+str(cgfx/'include'), '-Wall', '-Wextra', '-Werror']
    libraries.append(cgfx/'libcgfx.a')
name = out/(command+'-name.S')
name.write_text(f'.section .rodata.module_name,"a"\n.global q9a_module_name\nq9a_module_name:\n.asciz "{command}"\n')
objects = []
for i, path in enumerate([kernel/('program_start.S' if opts.x86_64 else 'programs/start.S'), *sources, tools/'common/native_start.c',
                          tools/'common/native_runtime.c', name]):
    obj = out/f'{command}-part{i}.o'
    warnings = ['-Wno-char-subscripts', '-Wno-unused-variable', '-Wno-misleading-indentation'] if opts.vcc and path == cpu_source else []
    run(cc,*flags,*(extra if path in sources else []),*warnings,'-c',path,'-o',obj)
    objects.append(obj)
elf = out/(command+'.elf')
if opts.x86_64:
    module = private_program(elf, [*objects,*libraries], X86_64_MODULE_SYNC)
else:
    run(ld,'-m','aarch64elf','-static','--emit-relocs','--no-relax','-T',
        kernel/'programs/shared_program.ld','-o',elf,*objects,*libraries)
    symbols = subprocess.check_output([nm,'-n',elf],text=True).splitlines()
    offset = next(int(row.split()[0],16) for row in symbols if row.endswith(' q9a_module_name'))
    module = build_shared(elf.read_bytes(),offset,stack_size=65536 if opts.agi else 32768)
dest = out/'DD/CMDS'/command
dest.parent.mkdir(parents=True,exist_ok=True)
dest.write_bytes(module)
dest.chmod(0o755)
if not opts.x86_64 and not opts.kalah and not opts.agi and not opts.demo and not opts.cgfx and not opts.walk and not opts.solitaire and not opts.vcc:
    stage(names)
if opts.agi:
    (out/'agi.json').write_text(json.dumps(selected, indent=2)+'\n')
print(f'{dest}: {len(module)} bytes')
