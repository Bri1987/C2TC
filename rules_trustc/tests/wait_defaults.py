"""Compile actual poll/select type initializer fragments, without the converter."""
from target_rules import load_rules
from pathlib import Path
import sys

parts = ['#include "poll/poll.th"', '#include "select/select.th"', '_Safe int wait_defaults(void) { _Unsafe {']
for model in ['unsafe', 'refcount']:
    for module in ['poll', 'select']:
        entries = load_rules(module, 'unsafe')
        if model == 'refcount':
            entries.update(load_rules(module, 'refcount'))
        for name, row in entries.items():
            if not name.startswith('t'):
                continue
            label = f'{module}_{model}_{name}'
            parts.append(f'{row["type"]} {label} = {row["init"]};')
            if name == 't2':
                parts.append(f'if ({label} != 0) return 1;')
            elif module == 'poll':
                parts.append(f'if ({label}.fd || {label}.events || {label}.revents) return 2;')
            else:
                parts.append(f'if (FD_ISSET(0, &{label})) return 4;')
parts += ['} return 0; }']
Path(sys.argv[1]).write_text('\n'.join(parts) + '\n')
