"""Native C strftime vectors; the fixture compares the same tm and format bytes."""
from pathlib import Path
import sys


def literal(value):
    data = value if isinstance(value, bytes) else value.encode('utf-8')
    return '"' + ''.join(chr(c) if 32 <= c < 127 and c not in (34, 92) else f'\\{c:03o}' for c in data) + '"'


rows = []
patterns = [
    '%c|%x|%X|%r', '%R|%T|%F|%D', '%A|%a|%B|%b|%h',
    '%p|%P|%#p|%^p', '%Y|%y|%C|%G|%g|%V|%U|%W',
    '%H|%I|%k|%l|%M|%S|%e', '%j|%w|%u', '%z|%Z|%s',
    '%EY|%Od', '%d|%0d|%-d|%_d', '%06Y|%_6Y|%-6Y|%255Y',
    '%#B|%^B|%10B|%^a', '%%:%n:%t', '', '你好 %Y 日', b'bad\xff-%Y',
]
for pattern in patterns:
    rows.append((2024, 7, 14, 17, 31, 59, pattern))
for year in [-9999, -2025, -25, -1, 0, 1, 4, 100, 400, 1900, 1999, 2000, 2015, 2016, 2020, 2021, 2024, 2025, 9999]:
    for month, day in [(1, 1), (1, 5), (2, 28), (3, 1), (12, 29), (12, 31)]:
        rows.append((year, month, day, 17, 31, 59, '%F|%Y|%G|%g|%V|%j|%w|%u|%U|%W'))
for hour in [0, 8, 23]:
    rows.append((2024, 7, 9, hour, 31, 59, '%H|%I|%k|%l|%r'))
rows.append((2024, 7, 14, 17, 31, 59, 'x' * 5000 + '%Y'))
parts = ['#include "strftime_fixture.th"', '_Safe int strftime_cases(void) { _Unsafe {']
for index, row in enumerate(rows):
    year, month, day, hour, minute, second, pattern = row
    parts.append(f'if (!strftime_expect({index}, {year}, {month}, {day}, {hour}, {minute}, {second}, {literal(pattern)})) return 1;')
parts += ['} return 0; }']
Path(sys.argv[1]).write_text('\n'.join(parts) + '\n')
print(f'strftime native vectors generated: {len(rows)}')
