"""Compile current type/initializer fragments as target syntax, without translating C AST."""
from target_rules import load_rules
from pathlib import Path
import sys

out = Path(sys.argv[1])
parts = ['#include "void.th"', '#include <stdint.h>', '#include <stddef.h>', '#include <sys/types.h>', '#include <limits.h>']
for model in ['unsafe', 'refcount']:
    rows = {}
    for module in ['builtin_types']:
        entries = load_rules(module, 'unsafe')
        if model == 'refcount':
            entries.update(load_rules(module, 'refcount'))
        rows.update({module + '_' + name: row for name, row in entries.items()})
    parts += [f'_Safe int check_{model}(void) {{', '    _Unsafe {']
    for name, rule in rows.items():
        if rule['type'] == 'void':
            parts.append(f"        {rule['init']};")
        else:
            parts.append(f"        {rule['type']} {name} = {rule['init']};")
            if rule['type'] == 'AnyPtr':
                parts.append(f'        if (!{name}.is_null()) return 1;')
            else:
                parts.append(f'        if ({name} != 0) return 2;')
    parts += ['    }', '    return 0;', '}']
parts += ['_Safe int main(void) {', '_Unsafe {', '_Static_assert(sizeof(int8_t) == 1 && sizeof(int16_t) == 2 && sizeof(int32_t) == 4 && sizeof(int64_t) == 8, "scalar widths");', '_Static_assert(sizeof(__int128) == 16 && sizeof(size_t) == sizeof(void *), "Linux ABI widths");', '}', 'int result = check_unsafe(); if (result) return result;', 'result = check_refcount(); return result;', '}']
out.write_text('\n'.join(parts) + '\n')
