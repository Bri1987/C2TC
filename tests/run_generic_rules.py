"""Historical converter1 check for generic access and receiver contracts.

Use a legacy binary that accepts --engine converter, its original source
index and its runtime source directory. Run with an idle build: this test temporarily extends c.json and restores
it in finally. --objects may reuse a previous smoke runtime object manifest.
"""
import argparse
import hashlib
import json
from pathlib import Path
import resource
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = Path(__file__).with_name('generic_rules')


def ph(arg, access='move'):
    return {'placeholder': {'arg': arg, 'access': access}}


def text(value):
    return {'text': value}


def ref(arg, prefix='&mut'):
    return {'ref_expr': {'prefix': prefix, 'inner': [ph(arg, 'borrow_mut')]}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('converter', 'source-index', 'rules', 'clang', 'libtc', 'out', 'runtime-src'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--objects', type=Path)
    args = parser.parse_args()
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    rules = out / 'rules'
    shutil.copytree(args.rules, rules, dirs_exist_ok=True)
    (rules / 'generic_ir').mkdir(exist_ok=True)
    sources = {
        't1': ('GenericRuleSource', 'typedef GenericRuleSource t1;'),
        'f1': ('generic_rule_copy', 'int f1(int a0) { return generic_rule_copy(a0); }'),
        'f2': ('generic_rule_take', 'int f2(int a0) { return generic_rule_take(a0); }'),
        'f3': ('generic_rule_set', 'void f3(GenericRuleSource *a0, int a1) { return generic_rule_set(a0, a1); }'),
        'f4': ('generic_rule_method', 'int f4(GenericRuleSource *a0, int a1) { return generic_rule_method(a0, a1); }'),
        'f5': ('generic_rule_read', 'int f5(GenericRuleSource *a0) { return generic_rule_read(a0); }'),
        'f6': ('generic_rule_owned', 'GenericRuleSource f6(GenericRuleSource *a0, int a1) { return generic_rule_owned(a0, a1); }'),
        'f7': ('GenericRuleSource/value', 'int f7(GenericRuleSource a0) { return a0.value; }'),
        'f8': ('GenericRuleSource/borrow', 'int f8(GenericRuleSource a0) { return a0.borrow; }'),
        'f9': ('GenericRuleSource/taken', 'int f9(GenericRuleSource a0) { return a0.taken; }'),
        'f10': ('generic_rule_nested', 'int f10(GenericRuleSource *a0, GenericRuleSource *a1, int a2) { return generic_rule_nested(a0, a1, a2); }'),
        'f11': ('generic_rule_nested_void', 'int f11(GenericRuleSource *a0, GenericRuleSource *a1, int a2) { return generic_rule_nested_void(a0, a1, a2); }'),
        'f12': ('generic_rule_void', 'void f12(GenericRuleSource *a0, int a1) { return generic_rule_void(a0, a1); }'),
        'f13': ('generic_rule_owned_source', 'GenericRuleSource f13(GenericRuleSource *a0) { return generic_rule_owned_source(a0); }'),
        'f14': ('generic_rule_effect', 'int f14(void) { return generic_rule_effect(); }'),
        'f15': ('generic_rule_count', 'int f15(void) { return generic_rule_count(); }'),
        'f16': ('generic_rule_borrowed', 'int f16(GenericRuleSource a0, int a1) { return generic_rule_borrowed(a0, a1); }'),
        'f17': ('generic_rule_raw_const', 'int f17(int a0) { return generic_rule_raw_const(a0); }'),
        'f18': ('generic_rule_raw_mut', 'int f18(int a0) { return generic_rule_raw_mut(a0); }'),
        'f19': ('generic_rule_short_and', 'int f19(GenericRuleSource *a0, GenericRuleSource *a1, int a2) { return generic_rule_short_and(a0, a1, a2); }'),
        'f20': ('generic_rule_short_or', 'int f20(GenericRuleSource *a0, GenericRuleSource *a1, int a2) { return generic_rule_short_or(a0, a1, a2); }'),
        'f21': ('generic_rule_conditional', 'int f21(GenericRuleSource *a0, GenericRuleSource *a1, int a2) { return generic_rule_conditional(a0, a1, a2); }'),
        'f22': ('generic_rule_consume', 'int f22(GenericRuleSource a0) { return generic_rule_consume(a0); }'),
        'f23': ('generic_rule_block', 'int f23(int a0) { return generic_rule_block(a0); }'),
    }
    sources.update({
        't2': ('GenericRuleContainerSource', 'typedef GenericRuleContainerSource t2;'),
        'f24': ('generic_rule_factory_observe', 'int f24(GenericRuleSource a0) { return generic_rule_factory_observe(a0); }'),
        'f25': ('generic_rule_factory_consume', 'int f25(GenericRuleSource a0) { return generic_rule_factory_consume(a0); }'),
        'f26': ('generic_rule_factory_nested_observe', 'int f26(GenericRuleSource *a0, GenericRuleSource a1) { return generic_rule_factory_nested_observe(a0,a1); }'),
        'f27': ('generic_rule_factory_nested_consume', 'int f27(GenericRuleSource *a0, GenericRuleSource a1) { return generic_rule_factory_nested_consume(a0,a1); }'),
        'f28': ('generic_rule_factory_count', 'int f28(void) { return generic_rule_factory_count(); }'),
        'f29': ('GenericRuleContainerSource/modify', 'int f29(GenericRuleContainerSource a0) { return a0.modify; }'),
        'f30': ('GenericRuleSource/taken_borrow', 'int f30(GenericRuleSource a0) { return a0.taken_borrow; }'),
        'f31': ('generic_rule_direct_observe', 'int f31(GenericRuleSource *a0) { return generic_rule_direct_observe(a0); }'),
        'f32': ('generic_rule_tracked_source', 'GenericRuleSource f32(GenericRuleSource *a0) { return generic_rule_tracked_source(a0); }'),
        'f33': ('generic_rule_expect_exit', 'void f33(int a0) { return generic_rule_expect_exit(a0); }'),
        'f34': ('generic_rule_variadic', 'int (*f34)(int, ...) = generic_rule_variadic;'),
    })
    for model in ('unsafe', 'refcount'):
        def rule(params, returns, body):
            return {'include': 'fixture.th', 'params': {f'a{i}': p for i, p in enumerate(params)},
                    'return_type': {'type': returns}, 'body': body}
        scalar = {'type': 'int32_t'}
        box = {'type': 'GenericRuleBox'}
        pointer = ({'type': 'Ptr<GenericRuleBox>', 'is_refcount_pointer': True}
                   if model == 'refcount' else {'type': 'GenericRuleBox *', 'is_unsafe_pointer': True})
        receiver = [ph(0, 'borrow_mut')] if model == 'refcount' else [text('(*'), ph(0, 'borrow_mut'), text(')')]
        def method(name):
            return [{'method_call': {'receiver': receiver, 'body': [text('.' + name + '('), ph(1), text(')')]}}]
        inner_receiver = [ph(1, 'borrow_mut')] if model == 'refcount' else [text('(*'), ph(1, 'borrow_mut'), text(')')]
        def inner_method(name):
            return {'method_call': {'receiver': inner_receiver, 'body': [text('.' + name + '('), ph(2), text(')')]}}
        targets = {
            't1': {'include': 'fixture.th', 'type': 'GenericRuleBox', 'init': 'GenericRuleBox::default_value()'},
            'f1': rule([scalar], 'int32_t', [text('generic_rule_copy_target('), ref(0), text(')')]),
            'f2': rule([scalar], 'int32_t', [text('generic_rule_take_target('), ph(0, 'take'), text(')')]),
            'f3': rule([pointer, scalar], 'void', [text(f'generic_rule_set_{model}('), ph(0), text(', '), ph(1), text(')')]),
            'f4': rule([box, scalar], 'int32_t', method('add')),
            'f5': rule([pointer], 'int32_t', [text(f'generic_rule_read_{model}('), ph(0), text(')')]),
            'f6': rule([box, scalar], 'GenericRuleBox', method('add_owned')),
            'f7': rule([box], 'int32_t', [text('generic_rule_member_target('), {'ref_expr': {'prefix': '&', 'inner': [ph(0, 'borrow')]}}, text(')')]),
            'f8': rule([box], 'int32_t', [text('generic_rule_borrow_target('), ref(0), text(')')]),
            'f9': rule([box], 'int32_t', [text('generic_rule_take_box_target('), ph(0, 'take'), text(')')]),
            'f10': rule([box, box, scalar], 'int32_t', [{'method_call': {'receiver': receiver,
                'body': [text('.add_box('), inner_method('add_owned'), text(')')]}}]),
            'f11': rule([box, box, scalar], 'int32_t', [{'method_call': {'receiver': receiver,
                'body': [text('.add(('), inner_method('bump'), text(', 0))')]}}]),
            'f12': rule([box, scalar], 'void', method('bump')),
            'f13': rule([pointer], 'GenericRuleBox', [text(f'generic_rule_owned_source_{model}('), ph(0), text(')')]),
            'f14': rule([], 'int32_t', [text('generic_rule_effect_target()')]),
            'f15': rule([], 'int32_t', [text('generic_rule_count_target()')]),
            'f16': rule([box, scalar], 'int32_t', [{'method_call': {'receiver': [ph(0, 'borrow')],
                'body': [text('.observed('), ph(1), text(')')]}}]),
            'f17': rule([scalar], 'int32_t', [text('({ _Unsafe int32_t __raw_result = generic_rule_raw_const_target('), ref(0, '&raw const'), text('); __raw_result; })')]),
            'f18': rule([scalar], 'int32_t', [text('({ _Unsafe int32_t __raw_result = generic_rule_raw_mut_target('), ref(0, '&raw mut'), text('); __raw_result; })')]),
            'f19': rule([box, box, scalar], 'int32_t', [{'method_call': {'receiver': receiver,
                'body': [text('.add(generic_rule_false_target() && '), inner_method('add'), text(')')]}}]),
            'f20': rule([box, box, scalar], 'int32_t', [{'method_call': {'receiver': receiver,
                'body': [text('.add(generic_rule_true_target() || '), inner_method('add'), text(')')]}}]),
            'f21': rule([box, box, scalar], 'int32_t', [{'method_call': {'receiver': receiver,
                'body': [text('.add(generic_rule_false_target() ? '), inner_method('add'), text(' : 0)')]}}]),
            'f22': rule([box], 'int32_t', [{'method_call': {'receiver': [ph(0, 'move')], 'body': [text('.consume()')]}}]),
            'f23': {**rule([scalar], 'int32_t', [text('int32_t __block_value = '), ph(0), text('; __block_value += 2; __block_value')]), 'multi_statement': True},
        }
        def factory_method(arg, consuming=False):
            return {'method_call': {
                'receiver': [text('generic_rule_factory_target('), ph(arg), text(')')],
                'self_access': 'move' if consuming else 'borrow', 'receiver_kind': 'value',
                'body': [text('.consume()' if consuming else '.observed(0)')]}}
        targets.update({
            't2': {'include': 'fixture.th', 'type': 'GenericRuleContainer', 'init': 'GenericRuleContainer::default_value()'},
            'f24': rule([box], 'int32_t', [factory_method(0)]),
            'f25': rule([box], 'int32_t', [factory_method(0, True)]),
            'f26': rule([box, box], 'int32_t', [{'method_call': {'receiver': receiver,
                'body': [text('.add('), factory_method(1), text(')')]}}]),
            'f27': rule([box, box], 'int32_t', [{'method_call': {'receiver': receiver,
                'body': [text('.add('), factory_method(1, True), text(')')]}}]),
            'f28': rule([], 'int32_t', [text('generic_rule_factory_count_target()')]),
            'f29': rule([{'type': 'GenericRuleContainer'}], 'int32_t', [{'method_call': {
                'receiver': [text('('), ph(0, 'borrow_mut'), text(').member')],
                'body': [text('.add(3)')]}}]),
            'f30': rule([box], 'int32_t', [{'method_call': {'receiver': [ph(0, 'take')],
                'self_access': 'borrow', 'receiver_kind': 'value', 'body': [text('.observed(0)')]}}]),
            'f31': rule([box], 'int32_t', [{'method_call': {'receiver':
                [ph(0, 'borrow')] if model == 'refcount' else [text('(*'), ph(0, 'borrow'), text(')')],
                'self_access': 'borrow', 'receiver_kind': 'place', 'body': [text('.observed(0)')]}}]),
            'f32': rule([pointer], 'GenericRuleBox', [text(f'generic_rule_factory_target(generic_rule_owned_source_{model}('), ph(0), text('))')]),
            'f33': rule([scalar], 'void', [text('generic_rule_expect_exit_target('), ph(0), text(')')]),
            'f34': rule([scalar], 'int32_t', [text('generic_rule_variadic_target('), ph(0), text(', '), {'va_args': True}, text(')')]),
        })
        # TrustC method IR records the complete receiver, separately from argument access.
        def annotate(fragments):
            for fragment in fragments:
                if 'method_call' in fragment:
                    method = fragment['method_call']
                    method.setdefault('self_access', 'borrow_mut')
                    method.setdefault('receiver_kind', 'place')
                    annotate(method['receiver'])
                    annotate(method['body'])
                if 'ref_expr' in fragment:
                    annotate(fragment['ref_expr']['inner'])
        targets['f16']['body'][0]['method_call'].update(self_access='borrow', receiver_kind='value')
        targets['f22']['body'][0]['method_call'].update(self_access='move', receiver_kind='value')
        for target in targets.values():
            if 'body' in target:
                annotate(target['body'])
        (rules / f'generic_ir/ir_{model}.json').write_text(json.dumps(targets, indent=2) + '\n')
    index_path = args.source_index.resolve() / 'c.json'
    original = index_path.read_bytes()
    index = json.loads(original)
    for name, (key, body) in sources.items():
        index['rules'].setdefault(key, []).append({'dir': 'generic_ir', 'name': name, 'text': body + '\n'})

    def run(name, cmd):
        result = subprocess.run(list(map(str, cmd)), cwd=ROOT, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=60)
        (out / (name + '.log')).write_bytes(result.stdout)
        if result.returncode:
            raise RuntimeError(f'{name}: {result.returncode}\n{result.stdout.decode(errors="replace")[-6000:]}')
        return result
    try:
        index_path.write_text(json.dumps(index) + '\n')
        shared_database = out / 'shared-database'
        shared_database.mkdir(exist_ok=True)
        (shared_database / 'compile_commands.json').write_text(json.dumps([
            {'directory': str(ROOT), 'file': str(source),
             'arguments': ['cc', '-std=gnu11', f'-I{FIXTURE}', '-c', str(source)]}
            for source in sorted((FIXTURE / 'shared').glob('*.c'))]))
        for model in ('unsafe', 'refcount'):
            cflags = [f'--cflags=-I{FIXTURE}']
            run('translate-' + model, [args.converter, '--engine', 'converter', '--file', FIXTURE / 'input.c', '--model', model,
                                     '--o', out / (model + '.tc'), '--rules', rules,
                                     *cflags])
            run('translate-shared-' + model, [args.converter, '--engine', 'converter', '--dir', shared_database, '--model', model,
                                     '--o', out / ('shared-' + model + '.tc'), '--rules', rules])
    finally:
        index_path.write_bytes(original)
        assert index_path.read_bytes() == original
    includes = [args.runtime_src.resolve(), ROOT / 'libc2tc-macros/include', ROOT / 'rules_trustc', FIXTURE]
    includes += [args.libtc / 'src' / part for part in ('', 'vec', 'raw_vec', 'option', 'trustc_safety', 'io')]
    flags = ['-g', '-O0', '-Wno-nullability-completeness', *[f'-I{p}' for p in includes]]
    if args.objects:
        objects = list(map(Path, json.loads(args.objects.read_text())))
    else:
        runtime = [args.runtime_src.resolve() / f'{name}.tc' for name in
                   ('rc', 'heap_owner', 'reinterpret', 'cstr', 'static_storage', 'void', 'va_args', 'alloc', 'compat')]
        runtime.append(args.libtc / 'src/trustc_safety/trustc_safety.tc')
        objects = []
        for i, source in enumerate(runtime):
            obj = out / f'runtime-{i}.o'
            run(f'runtime-{i}', [args.clang, *flags, '-c', source, '-o', obj])
            objects.append(obj)
    for model in ('unsafe', 'refcount'):
        target = out / (model + '.tc')
        output = target.read_text()
        assert 'with_mut(|' not in output and 'std::mem::take' not in output and '&mut' not in output
        run('build-' + model, [args.clang, *flags, target, *objects, '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections', '-lpthread', '-o', out / model])
        run('run-' + model, [out / model])
        print(model, 'PASS', flush=True)
        shared = out / ('shared-' + model)
        run('build-shared-' + model, [args.clang, *flags, shared.with_suffix('.tc'), *objects,
            '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections',
            '-lpthread', '-o', shared])
        run('run-shared-' + model, [shared])
        print(model, 'shared PASS', flush=True)
        if model == 'refcount':
            # 同时覆盖编译器能看见常量的短路分支，不能只测运行时条件。
            literal = out / 'refcount-literal.tc'
            literal.write_text(output.replace('generic_rule_false_target()', '0')
                                     .replace('generic_rule_true_target()', '1'))
            run('build-refcount-literal', [args.clang, *flags, literal, *objects,
                '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections',
                '-lpthread', '-o', out / 'refcount-literal'])
            run('run-refcount-literal', [out / 'refcount-literal'])
            print('refcount/literal-conditions PASS', flush=True)
    print('source index restored:', index_path, 'sha256=' + hashlib.sha256(original).hexdigest(), flush=True)


if __name__ == '__main__':
    main()
