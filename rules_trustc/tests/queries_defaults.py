"""Compile actual ifaddrs/addrinfo initializers from refcount rules."""
from target_rules import load_rules
from pathlib import Path
import sys
lines = ['#include "ifaddrs/ifaddrs.th"', '#include "netdb/netdb.th"', '_Safe int queries_defaults(void) {']
for module, field in [('ifaddrs', 'ifa_name'), ('netdb', 'ai_addr')]:
    row = load_rules(module, 'refcount')['t1']; name = module + '_refcount'
    lines.append(f'{row["type"]} {name} = {row["init"]};')
    lines.append(f'if (!{name}.{field}.is_null()) return 1;')
lines.append('return 0; }')
Path(sys.argv[1]).write_text('\n'.join(lines) + '\n')
