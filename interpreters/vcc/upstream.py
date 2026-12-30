"""Materialize the 6809 CPU from VCC v2.1.0d, with no ROMs or game assets."""
from hashlib import sha256
from pathlib import Path
import subprocess

REVISION = 'e4627f25614422d1db7434aa13bf449ee2d77861'
SOURCES = {
    'mc6809.c': 'b61906011cdd5f4f1a7bd1d6098eebc1f5691c8954b2adaba27e38c6ebffa621',
    'mc6809.h': 'ae3b2eecfd8e23fbbd1dbcbaa9c7040a1b11aa7a3f16959047edc8edfdc9dcc7',
    'mc6809defs.h': '67dcdc285962385693bdc3bdd9439d472ee7356ed3d3a744f2a8cf2e16a8ffdc',
    'license.txt': '8ceb4b9ee5adedde47b31e975c1d90c73ad27b6b165a1dcd80c7c545eb65b903',
}


def prepare(build, out):
    cache = build / 'vcc-source'
    cache.mkdir(parents=True, exist_ok=True)
    for name, digest in SOURCES.items():
        path = cache / name
        if not path.exists():
            data = subprocess.check_output([
                'curl', '-fsSL', '--max-time', '30', '--retry', '2',
                f'https://raw.githubusercontent.com/VCCE/VCC/{REVISION}/{name}',
            ])
            if sha256(data).hexdigest() != digest:
                raise ValueError(f'Unexpected VCC source digest for {name}')
            path.write_bytes(data)
        elif sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f'Unexpected VCC source digest for {path}')
    source = (cache / 'mc6809.c').read_bytes()
    source = source.replace(b'#include "windows.h"', b'').replace(b'#include "stdio.h"', b'')
    source = source.replace(b'#include "tcc1014mmu.h"', b'#include "diagnostic_bus.h"')
    source = source.replace(b'_inline unsigned short CalculateEA', b'static inline unsigned short CalculateEA')
    adapted = out / 'q9_mc6809.c'
    adapted.write_bytes(source)
    return cache, adapted
