"""Stage native x86-64 commands and reference the shared, validated game data."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

from game_package import package

root = Path(__file__).resolve().parent
dest = root/'build/x86-64/DD'


def stage(sierra=False):
    commands = ('agi','zmachine','kalah','solitaire','walk','cgfx','q9demo')
    for name in commands:
        option = {'zmachine': [], 'agi': ['--agi','--games'], 'q9demo': ['--demo']}
        subprocess.run([sys.executable, root/'build.py', '--x86-64',
                        *option.get(name, ['--'+name])], check=True)
    entries = list(package([*commands,'play'], include_sierra=sierra))
    # Never carry an earlier private selection into a smaller package.
    directory = dest/'GAMES'
    directory.mkdir(exist_ok=True)
    for old in directory.iterdir():
        if not old.is_symlink():
            raise ValueError('Unexpected file in staging directory: '+str(old))
        old.unlink()
    for name, content in entries:
        path = dest/name
        path.parent.mkdir(exist_ok=True, parents=True)
        if isinstance(content, bytes):
            path.write_bytes(content)
        else:
            path.symlink_to(os.path.relpath(content, path.parent))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sierra', action='store_true', help='include locally staged personal games')
    stage(parser.parse_args().sierra)
