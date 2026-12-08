"""Compile actual stat/passwd initializer fragments without the converter."""
from target_rules import load_rules
from pathlib import Path
import sys
parts = ['#include "stat/stat.th"', '#include "pwd/pwd.th"', '_Safe int records_defaults(void) { _Unsafe {']
for module in ['stat', 'pwd']:
    row = load_rules(module, 'refcount')['t1']; label = f'{module}_refcount'
    parts.append(f'{row["type"]} {label} = {row["init"]};')
    if module == 'stat': parts.append(f'if ({label}.st_size || {label}.st_mode) return 1;')
    else: parts.append(f'if ({label}.pw_uid || {label}.pw_gid || !{label}.pw_name.is_null()) return 2;')
parts += ['} return 0; }'];Path(sys.argv[1]).write_text('\n'.join(parts)+'\n')
