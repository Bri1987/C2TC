"""Compile the remaining refcount termios/winsize default fragments."""
from target_rules import load_rules
from pathlib import Path
import sys
lines = ['#include "termios/termios.th"', '_Safe int attributes_defaults(void) { _Unsafe {']
rows = load_rules('termios', 'refcount')
for key in ('t1', 't2'):
    row = rows[key]; name = f'refcount_{key}'
    lines.append(f'{row["type"]} {name} = {row["init"]};')
    if key == 't1':
        lines.append(f'if ({name}.c_iflag || {name}.c_ospeed || *{name}.c_cc.get(0)) return 1;')
    else: lines.append(f'if ({name}.ws_row || {name}.ws_col) return 2;')
lines.append('} return 0; }')
Path(sys.argv[1]).write_text('\n'.join(lines) + '\n')
