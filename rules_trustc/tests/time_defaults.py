"""Compile actual time type/initializer fragments without the converter."""
from target_rules import load_rules
from pathlib import Path
import sys
parts = ['#include "time/time.th"', '_Safe int time_defaults(void) { _Unsafe {']
for name, row in load_rules('time', 'refcount').items():
    if not name.startswith('t'):
        continue
    label = f'time_refcount_{name}'
    parts.append(f'{row["type"]} {label} = {row["init"]};')
    fields = {'t1': ['tm_year', 'tm_mday', 'tm_gmtoff'], 't2': ['tv_sec', 'tv_usec'], 't3': ['tv_sec', 'tv_nsec']}[name]
    for field in fields:
        parts.append(f'if ({label}.{field} != 0) return 1;')
    if name == 't1':
        parts.append(f'if (!{label}.tm_zone.is_null()) return 2;')
parts += ['} return 0; }']
Path(sys.argv[1]).write_text('\n'.join(parts) + '\n')
