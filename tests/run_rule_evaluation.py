"""C inline rules preserve the call's value-evaluation boundary (O0)."""
import argparse
import json
from pathlib import Path
import re
import resource
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('converter', 'rules', 'clang', 'libtc', 'objects', 'out'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    rules = out / 'rules'
    shutil.copytree(args.rules, rules, dirs_exist_ok=True)
    includes = [ROOT / 'libc2tc/src', ROOT / 'libc2tc-macros/include',
                ROOT / 'rules_trustc']
    includes += [args.libtc / 'src' / part for part in
                 ('', 'vec', 'raw_vec', 'option', 'trustc_safety', 'io')]
    flags = ['-O0', '-g', '-Wno-nullability-completeness',
             *[f'-I{path}' for path in includes]]
    objects = json.loads(args.objects.read_text())
    link_flags = ['-Wl,-alias,_close,__close'] if sys.platform == 'darwin' else []
    receipt = []

    def execute(label, command):
        result = subprocess.run(list(map(str, command)), cwd=ROOT,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                timeout=60)
        (out / (label + '.log')).write_bytes(result.stdout)
        if result.returncode:
            raise RuntimeError(f'{label}: {result.returncode}\n'
                               + result.stdout.decode(errors='replace')[-5000:])

    def ph(index, access='move'):
        return {'placeholder': {'arg': index, 'access': access}}

    def text(value):
        return {'text': value}

    source = ('#include <string.h>\nint main(void) { int count=0; '
              'int result=strncmp("a","b",++count); (void)result; '
              'return count==1 ? 0 : 11; }\n')
    loop = [text('({ int sum=0; for (int i=0;i<3;++i) sum += (int)('),
            ph(2), text('); sum; })')]
    cases = [
        ('function-binding', '#include <string.h>\nint main(void) { '
         'int value=1; int *pointer=&value; '
         'memset(pointer,*pointer,sizeof value); '
         'return value==0x01010101 ? 0 : 10; }\n', 'cstring', 'f2', None),
        ('duplicate', source, 'cstring', 'f9',
         [text('((int)('), ph(2), text(') + (int)('), ph(2), text('))')]),
        ('conditional', source, 'cstring', 'f9',
         [text('(0 ? (int)('), ph(2), text(') : 0)')]),
        ('omitted', source, 'cstring', 'f9', [text('0')]),
        ('loop', source, 'cstring', 'f9', loop),
        ('source-lazy', '#include <string.h>\nint main(void) { int count=0; '
         'if (0 && strncmp("a","b",++count)) return 1; '
         'int result=1 ? 0 : strncmp("a","b",++count); (void)result; '
         '(void)sizeof(strncmp("a","b",++count)); return count; }\n',
         'cstring', 'f9', loop),
        # The inline body writes through the first argument before its only use
        # of the second. The C caller must have read that value already.
        ('read-before-write', '#include <string.h>\nint main(void) { '
         'int value=7; void *pointer=&value; '
         'void *result=memset(pointer,value,sizeof value); '
         'return value==0x07070707 && result==pointer ? 0 : 12; }\n',
         'cstring', 'f2',
         [text('refcount_memset('), ph(0), text(', ('), ph(0, 'borrow'),
          text('.memset(0, '), ph(2), text('), '), ph(1), text('), '),
          ph(2), text(')')]),
    ]
    originals = {}
    for name, source_text, module, rule_name, body in cases:
        rule_path = rules / module / 'ir_refcount.json'
        if rule_path not in originals:
            originals[rule_path] = rule_path.read_bytes()
        ir = json.loads(originals[rule_path])
        if body is not None:
            ir[rule_name]['body'] = body
            ir[rule_name].pop('is_function_call', None)
        else:
            assert ir[rule_name]['is_function_call']
        rule_path.write_text(json.dumps(ir) + '\n')
        source_path, target = out / (name + '.c'), out / (name + '.tc')
        source_path.write_text(source_text)
        execute(name + '-convert', [args.converter, '--file', source_path,
                                   '--model', 'refcount', '--o', target,
                                   '--rules', rules])
        if body is None:
            assert not re.search(r'__tmp_\d+_arg\b', target.read_text())
        execute(name + '-build', [args.clang, *flags, target, *objects,
                                 '-lpthread', '-lm', *link_flags, '-o', out / name])
        execute(name + '-run', [out / name])
        receipt.append(name)
        rule_path.write_bytes(originals[rule_path])
    (out / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print('inline call evaluation:', ', '.join(receipt), 'PASS')


if __name__ == '__main__':
    main()
