"""Generate sorted converter lookup tables from preprocessed TrustC headers."""
from pathlib import Path
import re
import subprocess
import sys


def declarations(lines, roots, names):
    """Collect active project macros and yield file-scope declaration headers."""
    active = False
    depth = 0
    in_enum = False
    parts = []
    for line in lines:
        marker = re.match(r'# \d+ "([^"]+)"', line)
        if marker:
            path = Path(marker[1]).resolve()
            active = path.suffix == '.th' and any(root in path.parents for root in roots)
            continue
        if not active:
            continue
        if line.startswith('#'):
            macro = re.match(r'#(define|undef) (C2TC_\w+)', line)
            if macro:
                if macro[1] == 'define':
                    names.add(macro[2])
                else:
                    names.discard(macro[2])
            continue
        # Ignore function bodies, fields and methods. Token pasting can
        # produce several declarations on one preprocessed line.
        line = re.sub(r""""(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'""", '', line)
        for token in re.split(r'([{};])', line):
            if not depth:
                if token in ('{', ';'):
                    decl = ' '.join(parts).strip()
                    in_enum = token == '{' and re.fullmatch(r'enum(?: \w+)?', decl)
                    yield decl
                    parts.clear()
                elif token:
                    parts.append(token)
            elif in_enum and depth == 1 and token != '}':
                names.update(re.findall(r'(?:^|,)\s*([A-Z]\w*)', token))
            depth += (token == '{') - (token == '}')


def symbols(lines, roots):
    functions, names = set(), set()
    for decl in declarations(lines, roots, names):
        # TrustC generic aliases, named records and C typedefs of native tags.
        tag = re.match(r'(?:typedef |_Owned |_Unsafe )?(?:struct|union|enum) (\w+)', decl)
        if tag and tag[1][0].isupper():
            names.add(tag[1])
        alias = re.match(r'typedef (?:struct \w+ )?(\w+)\s*(?=[<=]|$)', decl)
        if alias and not alias[1].startswith('__'):
            names.add(alias[1])
        names.update(re.findall(r'\b(?:c2tc_|refcount_|C2TC)\w+', decl))
        # A free function follows its result type, unlike T::method or
        # the function pointer inside a typedef.
        if not decl.startswith('typedef') and '::' not in decl:
            function = re.search(
                r'\b_(?:Safe|Unsafe)\b.*?[\s*]([a-z]\w*)\s*(?:<[^<>]*>)?\s*\(', decl)
            if function:
                functions.add(function[1])
    return functions, names - functions


def table(name, values):
    entries = ''.join(f'    "{value}",\n' for value in sorted(values))
    return f'static constexpr std::string_view {name}[] = {{\n{entries}}};\n'


def main():
    clang, source, output, runtime, macros, rules, *flags = sys.argv[1:]
    text = subprocess.check_output(
        [clang, *flags, '-E', '-dD', '-MD', '-MF', output + '.d', '-MT', output, source],
        text=True)
    functions, other = symbols(text.splitlines(), [Path(p).resolve() for p in (runtime, macros, rules)])
    if not functions or not other:
        raise ValueError('missing runtime declarations in ' + source)
    Path(output).write_text(table('runtime_functions', functions) +
                            table('runtime_identifiers', other))


if __name__ == '__main__':
    main()
