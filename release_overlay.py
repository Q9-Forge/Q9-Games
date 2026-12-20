"""Stage installed Pi 400 game selections for Q9-OS packaging/release.py."""
import argparse
import hashlib
import json
from pathlib import Path

from game_package import FREE_AGI, agi_file, story_files
from game_scripts import allgames, gamestack, menu
from wildbits import themes
from games import sierra
from games.walk.upstream import HASHES
from install import CRC_RESIDUE, crc24, root


def stage(dest, personal):
    dd = root/'build/DD'
    stories = {p.stem: p for p in story_files()}
    games = [stories['beacon'], *(agi_file(n) for n in FREE_AGI)]
    commands = ['agi', 'zmachine']
    assets = {}
    if personal:
        assets.update(themes())
        games.extend([stories['raakatu'], *(agi_file(n) for n in sierra.GAMES)])
        commands.extend(['kalah', 'solitaire', 'walk', 'cgfx', 'q9demo'])
        icons = dd/'SYS/walk.ike'
        if hashlib.sha256(icons.read_bytes()).hexdigest() != HASHES['sys/walk.ike']:
            raise ValueError('Unexpected Walk icon data')
        assets['SYS/walk.ike'] = icons
    entries = [('GAMES/'+p.name, p) for p in sorted(games)]
    assets.update(entries)
    for name in commands:
        path = dd/'CMDS'/name
        if crc24(path.read_bytes()) != CRC_RESIDUE:
            raise ValueError('Invalid game module '+name)
        assets['CMDS/'+name] = path
    assets['SCRIPTS/games'] = menu(set(commands) | {'play'}, entries)
    assets['SCRIPTS/allgames'] = allgames(entries)
    assets['SCRIPTS/gamestack'] = gamestack(len(entries))
    notices = ['THIRD_PARTY.md', 'LICENSE', 'games/dept/LICENSE',
               'interpreters/zmachine/vendor/LICENSE.txt', 'interpreters/agi/COPYING']
    notice = '\n\n'.join((root/p).read_text() for p in notices).encode()
    if not personal:
        guide = ['Adding your own games', '',
                 'Copy a Z-machine V3 story to /dd/GAMES/name.z3 and run zmachine name.',
                 'For a supported Sierra CoCo title, use Q9-Games on your computer:',
                 'python3 agipack.py --coco NAME /path/to/your/game/files',
                 'Copy build/DD/GAMES/NAME.agi to /dd/GAMES and run agi NAME.',
                 'Use the short name at left for your source directory at right.', '']
        guide.extend(f'{name}  {game["path"]}' for name, game in sierra.GAMES.items())
        assets['GAMES/addgames.txt'] = ('\r'.join(guide)+'\r').encode('ascii')
    dest.mkdir(parents=True, exist_ok=False)
    hashes = {}
    folder = dest/'pi400'
    for name, src in assets.items():
        path = folder/name
        path.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(src, Path):
            path.symlink_to(src)
        else:
            path.write_bytes(src)
        hashes[name] = hashlib.sha256(path.read_bytes()).hexdigest()
    (folder/'NOTICE.txt').write_bytes(notice)
    policy = {'pi400': {'files': hashes, 'notice': hashlib.sha256(notice).hexdigest()}}
    (dest/'approved.json').write_text(json.dumps(policy, indent=2)+'\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dest', type=Path)
    parser.add_argument('--personal', action='store_true', help='include the private demo collection')
    args = parser.parse_args()
    stage(args.dest, args.personal)
