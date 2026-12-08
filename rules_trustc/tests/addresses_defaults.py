"""Compile current address defaults; native aliases/constants have no target IR."""
from target_rules import load_rules
from pathlib import Path
import sys
lines = ['#include "ip/ip.th"', '_Safe int addresses_defaults(void) {']
rows = load_rules('ip', 'refcount')
for i in range(1, 5):
    row = rows[f't{i}']; name = f'refcount_t{i}'
    lines.append(f'{row["type"]} {name} = {row["init"]};')
    fields = {1: f'{name}.sin_family', 2: f'{name}.s_addr', 3: f'{name}.sin6_family',
              4: f'*{name}.s6_addr_bytes.get(0)'}
    lines.append(f'if ({fields[i]}) return 1;')
lines.append('return 0; }')
Path(sys.argv[1]).write_text('\n'.join(lines) + '\n')
