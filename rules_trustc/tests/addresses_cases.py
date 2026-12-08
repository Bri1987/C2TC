"""IP parser vectors with the current platform's native inet_ntop spelling."""
import ipaddress
import json
from pathlib import Path
import random
import socket
import sys

cases = [
    '0.0.0.0', '127.0.0.1', '192.0.2.1', '255.255.255.255',
    '::', '::1', '::2', '::192.0.2.1', '::ffff:192.0.2.1',
    '::ffff:0:192.0.2.1', '::ffff:0.0.0.0', '2001:DB8::1',
    '2001:0:0:1:0:0:1:1', '1:2:3:0:5:6:7:8', '1:2:3:4:5:6:0:0',
    '0:0:1:2:3:4:0:0', 'ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff',
]
randomizer = random.Random(1729)
cases += [str(ipaddress.IPv6Address(randomizer.getrandbits(128))) for _ in range(12)]
lines = ['#include "arpa_inet/arpa_inet.th"',
         '_Unsafe int address_vector(int family, const char *input, const char *expected);',
         '_Unsafe int address_vectors(void) { int result;']
for text in cases:
    ip = ipaddress.ip_address(text)
    native_family = socket.AF_INET if ip.version == 4 else socket.AF_INET6
    expected = socket.inet_ntop(native_family, socket.inet_pton(native_family, text))
    family = 'AF_INET' if ip.version == 4 else 'AF_INET6'
    lines.append(f'result = address_vector({family}, {json.dumps(text)}, {json.dumps(expected)}); if (result) return result;')
lines.append('return 0; }')
Path(sys.argv[1]).write_text('\n'.join(lines) + '\n')
print(f'IP parse/display reference vectors: {len(cases)}')
