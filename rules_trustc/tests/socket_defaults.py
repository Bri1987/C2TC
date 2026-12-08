"""Compile and run Safe initializers extracted from the socket/IP type rules."""
from target_rules import load_rules
from pathlib import Path
import sys

lines = ['#include "socket/socket.th"', '_Safe int socket_defaults(void) {']
cases = [
    ('socket', 't1', 'sa_family', 'sa_data', 14),
    ('socket', 't2', 'ss_family', '__pad', 126),
    ('socket', 't3', 'sun_family', 'sun_path', 108),
    ('ip', 't1', 'sin_family', 'sin_zero', 8),
    ('ip', 't3', 'sin6_family', 'sin6_addr.s6_addr_bytes', 16),
]
for module, key, field, array, size in cases:
    row = load_rules(module, 'refcount')[key]
    name = f'{module}_{key}'
    lines.append(f'{row["type"]} {name} = {row["init"]};')
    lines.append(f'if ({name}.{field} != 0 || {name}.{array}.length() != {size}) return 1;')
    lines.append(f'for (size_t i = 0; i < {size}; ++i) if (*{name}.{array}.get(i) != 0) return 2;')
lines.append('return 0; }')
Path(sys.argv[1]).write_text('\n'.join(lines) + '\n')
