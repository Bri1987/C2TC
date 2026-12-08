"""Compile the remaining refcount directory type initializer fragments."""
from target_rules import load_rules
from pathlib import Path
import sys

lines = ['#include "dirent/dirent.th"', '_Safe int directory_defaults(void) { _Unsafe {']
rows = load_rules('dirent', 'refcount')
for key in ('t1', 't2'):
    row = rows[key]
    name = f'refcount_{key}'
    lines.append(f'{row["type"]} {name} = {row["init"]};')
    if key == 't1': lines.append(f'if (!{name}.is_null()) return 1;')
    else: lines.append(f'if ({name}.d_ino || {name}.d_type || {name}.d_name[0]) return 2;')
lines.append('} return 0; }')
Path(sys.argv[1]).write_text('\n'.join(lines) + '\n')
