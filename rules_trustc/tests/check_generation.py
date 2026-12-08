"""实际编译器回归：修改目标声明后自动更新 IR，错误声明不能发布部分输出。"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--clang', required=True)
    parser.add_argument('flags', nargs=argparse.REMAINDER)
    args = parser.parse_args()
    flags = args.flags[1:] if args.flags[:1] == ['--'] else args.flags
    with tempfile.TemporaryDirectory(prefix='rule generation ') as directory:
        folder = Path(directory)
        header, source = folder / 'target.th', folder / 'bindings.tc'
        output, depfile = folder / 'ir.json', folder / 'ir.d'
        source.write_text('#include "common/bindings.th"\n#include "target.th"\nC2TC_RULE(f1, target)\n')
        command = [sys.executable, str(ROOT / 'rules_trustc/tools/generate_ir.py'),
                   '--clang', args.clang, '--source', str(source),
                   '--output', str(output), '--depfile', str(depfile), '--', *flags]
        for declaration, expected in [('_Safe int target(int value);', ['int', 'int']),
                                      ('_Safe long target(long x, long y);', ['long', 'long', 'long'])]:
            header.write_text(declaration + '\n')
            subprocess.run(command, check=True)
            rule = json.loads(output.read_text())['f1']
            assert rule['is_function_call']
            assert rule['include'] == 'target.th'
            assert [rule['return_type']['type'], *[p['type'] for p in rule['params'].values()]] == expected
            assert rule['body'][0] == {'text': 'target('}
            assert str(header).replace(' ', '\\ ') in depfile.read_text()
        previous = output.read_bytes()
        header.write_text('_Safe long renamed(long value);\n')
        failed = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        assert failed.returncode != 0 and b'target' in failed.stderr
        assert output.read_bytes() == previous
        source.write_text('#include "common/bindings.th"\n#include "target.th"\nC2TC_EXTERN_RULE(f2, target)\n')
        header.write_text('_Unsafe int target(const char *value);\n')
        subprocess.run(command, check=True)
        rule = json.loads(output.read_text())['f2']
        assert rule['is_extern'] and rule['body'] == []
        assert not rule.get('is_function_call', False)
        assert rule['params']['a0'] == {'type': 'const char *', 'is_unsafe_pointer': True}
        source.write_text('#include "common/bindings.th"\n#include <math.h>\nC2TC_RULE(f1, cos)\n')
        subprocess.run(command, check=True)
        rule = json.loads(output.read_text())['f1']
        assert rule['include'] == 'math.h' and rule['return_type']['type'] == 'double'
        header.write_text('#include "rc.th"\nstruct Pair { int left, right; };\n'
                          '_Owned struct Token { _Public: int value; ~Token(Token this) {} };\n'
                          '#define RULE_COUNT 3\n'
                          'enum NativeMode { RULE_MODE = 4 }; typedef unsigned int Result;\n')
        source.write_text('#include "common/bindings.th"\n#include "target.th"\n'
                          'C2TC_TYPE_RULE(t1, (struct Pair), (struct Pair){.left = 2, .right = 3})\n'
                          'C2TC_OPAQUE_TYPE_RULE(t2, struct Opaque)\n'
                          'C2TC_TYPE_RULE(t3, (Token), (Token){.value = 7})\n'
                          'C2TC_TYPE_RULE(t4, (Ptr<Ptr<Token>>), Ptr<Ptr<Token>>::null())\n'
                          'C2TC_VALUE_RULE(f3, RULE_COUNT)\n'
                          'C2TC_VALUE_RULE(f4, sizeof("a,(b)"))\n'
                          'C2TC_TYPED_VALUE_RULE(f5, (Result), RULE_MODE)\n')
        subprocess.run(command, check=True)
        rules = json.loads(output.read_text())
        assert rules['t1']['native_record'] == 'Pair'
        assert rules['t1']['init'] == '(struct Pair){.left = 2, .right = 3}'
        assert 'init' not in rules['t2']
        assert rules['t3']['type'] == 'Token' and rules['t3']['owned_record']
        assert rules['t4']['type'] == 'Ptr<Ptr<Token>>' and rules['t4']['is_refcount_pointer']
        assert rules['f3']['body'] == [{'text': 'RULE_COUNT'}]
        assert rules['f4']['body'] == [{'text': 'sizeof("a,(b)")'}]
        assert rules['f5']['return_type'] == {'type': 'Result'}
        assert rules['f5']['body'] == [{'text': 'RULE_MODE'}]
        header.write_text('#include "va_args.th"\n'
                          '_Safe int packed(int value, Slice<VaArg> args);\n'
                          '_Safe T identity<T>(T value) { return value; }\n')
        source.write_text('#include "common/bindings.th"\n#include "target.th"\n'
                          'C2TC_VARIADIC_RULE(f6, packed)\n'
                          'C2TC_TEMPLATE_RULE(f7, identity, (long))\n')
        subprocess.run(command, check=True)
        rules = json.loads(output.read_text())
        assert rules['f6']['params'] == {'a0': {'type': 'int'}}
        assert rules['f6']['is_function_call'] and rules['f7']['is_function_call']
        assert rules['f6']['body'][-2] == {'va_args': True}
        assert rules['f7']['params'] == {'a0': {'type': 'long'}}
        assert rules['f7']['body'][0] == {'text': 'identity('}
        header.write_text('struct Named { int a0; };\n'
                          '_Owned struct Token { _Public: int value; ~Token(Token this) {} };\n'
                          '_Safe int token_value(const Token *_Borrow value) { return value->value; }\n')
        source.write_text('#include "common/bindings.th"\n#include "target.th"\n'
                          'C2TC_EXPR_RULE(f8, (int), (struct Named a0), return a0.a0)\n'
                          'C2TC_EXPR_RULE(f9, (int), (int a0), return sizeof("a0"))\n'
                          'C2TC_EXPR_RULE(f10, (int), (int a0, int *a1), '
                          'int value = a0; int *out = a1; *out = value; return value)\n'
                          'C2TC_EXPR_RULE(f11, (Token), (Token a0), return a0)\n'
                          'C2TC_EXPR_RULE(f12, (int), (Token a0), return token_value(&_Const a0))\n')
        subprocess.run(command, check=True)
        rules = json.loads(output.read_text())
        assert all(not rule.get('is_function_call', False) for rule in rules.values())
        assert rules['f8']['body'] == [{'placeholder': {'arg': 0}}, {'text': '.a0'}]
        assert rules['f9']['body'] == [{'text': 'sizeof("a0")'}]
        assert rules['f10']['multi_statement']
        assert rules['f10']['body'][-1] == {'text': '; *out = value; value'}
        assert 'multi_statement' not in rules['f11']
        assert rules['f11']['body'] == [{'placeholder': {'arg': 0}}]
        assert 'multi_statement' not in rules['f12']
        assert rules['f12']['body'] == [{'text': 'token_value(&_Const '},
                                       {'placeholder': {'arg': 0}},
                                       {'text': ')'}]
    print('TrustC rule signature/dependency changes and compiler failure: PASS')


if __name__ == '__main__':
    main()
