"""Small real C -> converter -> TrustC O0 -> executable check (no Rust build)."""
import argparse
import json
import os
from pathlib import Path
import re
import resource
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = Path(__file__).resolve().parent
SECURITY_DIR = FIXTURES / 'trustc-classic-cases'
SECURITY_SOURCES = {
    'l01_error_path': SECURITY_DIR / 'L01_error_path_leak/kclab_l01_error.c',
    'l02_heap_record': SECURITY_DIR / 'L02_payload_leak/kclab_l02_payload.c',
    'l02_stack_record': SECURITY_DIR / 'L02_payload_leak/kclab_l02_stack_record.c',
    't01_uaf': SECURITY_DIR / 'T01_use_after_free/kclab_t01_uaf.c',
}
UPSTREAM_CASES = {
    'upstream-goto': ('goto_aggregate_default', 'goto_backward', 'goto_cleanup',
                      'goto_loop_control', 'goto_multi_label', 'goto_nested_label',
                      'goto_switch_fallthrough', 'goto_switch_self_case'),
    'upstream-strings': ('printf_char', 'snprintf', 'strdup', 'string_h',
                         'string_literal_ptr_init', 'string_literals_c',
                         'string_literals_concat_c', 'string_literals_return_c',
                         'string_literals_sized_c', 'ptr_to_incomplete_struct'),
    'upstream-union': ('union_addrof_external', 'union_cross_arm_cast',
                       'union_field_alignment', 'union_flex_array_member',
                       'union_memset_memcpy', 'union_nested_byte_layout', 'union_struct_dual_use'),
    'upstream-multi': (),
}


def run(command, log, expected=0, separate_stderr=False, cwd=ROOT, env=None, timeout=60):
    result = subprocess.run([str(x) for x in command], cwd=cwd,
                            stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE if separate_stderr else subprocess.STDOUT,
                            timeout=timeout, env=env)
    log.write_bytes(result.stdout)
    if separate_stderr:
        log.with_suffix('.stderr.log').write_bytes(result.stderr)
    if expected is not None and result.returncode != expected:
        raise RuntimeError(f'{log}: expected {expected}, got {result.returncode}\n'
                           + (result.stdout + (result.stderr or b'')).decode(errors='replace')[-6000:])
    return result


def runtime_flags(libtc, runtime_src=ROOT / 'libc2tc/src'):
    includes = [runtime_src, ROOT / 'libc2tc-macros/include',
                ROOT / 'rules_trustc']
    includes += [libtc / 'src' / sub for sub in
                 ('', 'vec', 'raw_vec', 'option', 'result', 'map', 'raw_table', 'hash', 'trustc_safety', 'io')]
    return ['-g', '-O0'] + [f'-I{x}' for x in includes]


def runtime_object_name(source):
    # Rule modules share the tgt_refcount basename.
    return f'{source.parent.name}-{source.stem}'


def build_runtime(clang, flags, runtime_src, libtc, out):
    sources = sorted(runtime_src.glob('*.tc'))
    rules = ROOT / 'rules_trustc'
    sources += sorted(rules.glob('*/tgt_refcount.tc'))
    sources += sorted(rules.glob('*/shim.tc'))
    sources.extend([libtc / 'src/trustc_safety/trustc_safety.tc', libtc / 'src/raw_table/raw_table.tc', libtc / 'src/hash/sip.tc'])
    objects = []
    for source in sources:
        name = runtime_object_name(source)
        obj = out / f'{name}.o'
        run([clang, *flags, '-c', source, '-o', obj], out / f'{name}.build.log')
        objects.append(obj)
    archive = out / 'libc2tc.a'
    temp = archive.with_suffix('.a.tmp')
    temp.unlink(missing_ok=True)
    run(['ar', 'rcs', temp, *objects], out / 'libc2tc-archive.log')
    temp.replace(archive)
    return archive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--converter', type=Path)
    parser.add_argument('--clang', type=Path, required=True)
    parser.add_argument('--libtc', type=Path, required=True)
    parser.add_argument('--runtime-src', type=Path,
                        help='Runtime source and include directory for the generated TrustC')
    parser.add_argument('--runtime-archive', type=Path,
                        help='Link the selected runtime and rules from a built archive')
    parser.add_argument('--rules', type=Path)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--optimization', choices=('-O0', '-O2'), default='-O0')
    parser.add_argument('--source', type=Path, action='append', default=[],
                        help='Compare selected C inputs with their generated TrustC')
    parser.add_argument('--suite', choices=('entry', 'scalar', 'control', 'switch', 'pointer', 'pointerviews', 'array', 'literal', 'cast', 'alloc', 'fnptr', 'libfnptr', 'variadic', 'format', 'varfnptr', 'record', 'recordbytes', 'union', 'nestedarray', 'global', 'types', 'layout', 'compound', 'flexible', 'assertdecl', 'security', 'signalalias', 'typedefs', *UPSTREAM_CASES), default='entry')
    parser.add_argument('--model', choices=('refcount', 'both'), default='refcount',
                        help='Run only the selected model, including runtime dependencies')
    parser.add_argument('--native-source', type=Path, action='append', default=[],
                        help='C helpers linked into both native and selected-input target programs')
    args = parser.parse_args()
    runtime_src = (args.runtime_src or ROOT / 'libc2tc/src').resolve()
    if not args.converter or not args.rules:
        parser.error('--converter and --rules are required')
    converter = [args.converter]
    if args.suite == 'pointerviews':
        if args.model != 'refcount':
            parser.error('pointerviews requires --model refcount')
        args.source = [FIXTURES / f'{name}.c' for name in
                       ('temporary_array_fields', 'integer_sentinels', 'pointer_slot_views', 'erased_pointer_slots', 'source_pointer_layout', 'pointer_offsets', 'pointer_integer_roundtrip', 'pointer_object_copy', 'pointer_byte_storage', 'function_pointer_bytes', 'union_pointer_storage', 'value_view_bytes', 'view_composition', 'boundary_pointer_outputs',
                        'boundary_pointer_aliases', 'boundary_views', 'boundary_pointer_updates', 'stdio_streams', 'record_parent_recovery', 'pointer_representation', 'allocation_failure')]
        args.source.append(FIXTURES / 'erased_function_storage.c')
        args.native_source = [FIXTURES / 'boundary_pointer_aliases_api.c']
    models = (args.model,) if args.model != 'both' else ('unsafe', 'refcount')
    if args.native_source and not args.source:
        parser.error('--native-source requires --source')
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    flags = runtime_flags(args.libtc, runtime_src)
    flags[1] = args.optimization
    if args.suite == 'typedefs':
        flags += ['-isystem', str(FIXTURES / 'system_typedef')]
    formatted = args.suite in ('format', 'varfnptr', 'pointerviews', 'upstream-strings')
    try:
        if args.runtime_archive:
            archive = args.runtime_archive.resolve(strict=True)
        else:
            archive = build_runtime(args.clang, flags, runtime_src, args.libtc, out)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        if args.suite != 'entry' or args.source:
            raise
        print(f'FAIL  runtime build ({str(error).splitlines()[0]})', flush=True)
        print('Smoke tests could not start.', flush=True)
        return 1

    def translate(source, model, name, rules=None, extra_cflags=()):
        assert model in models, f'{name}: model {model} was not selected'
        target = out / f'{name}-{model}.tc'
        command = [*converter, '--file', source, '--model', model,
                   '--o', target, '--rules', rules or args.rules, f'--cflags=-I{source.parent}']
        command += [f'--cflags={flag}' for flag in extra_cflags]
        env = None
        if args.suite == 'pointerviews':
            env = dict(os.environ, CPP2RUST_PROTOCOL_CONTRACT=str(
                FIXTURES / 'boundary_pointer_aliases.contracts.json'))
        run(command, out / f'{name}-{model}.translate.log', env=env)
        text = target.read_text()
        assert 'extern crate' not in text and 'pub fn' not in text, target
        if name == 'native_math_strtod' and model == 'refcount':
            assert '_Unsafe' not in text and '__c2tc_boundary_' not in text, target
            for function in ('strtod', 'strtol', 'fabs', 'isnan', 'isinf'):
                assert 'refcount_' + function in text, target
        if name == 'pointer_inc_dec' and model == 'refcount':
            # These updates always produce a result; no optional result slot.
            for function in ('direct_step_values', 'boxed_step_values',
                             'global_step_values', 'static_step'):
                body = re.search(r'\b' + function + r'\([^)]*\)\s*\{(.*?)\n\}',
                                 text, re.S)
                assert body and 'Option<' not in body[1] and 'option_unwrap' not in body[1], (target, function)
        if name == 'pointer_basics' and model == 'refcount':
            for helper in ('c2tc_value_ptr_read_at(', 'c2tc_value_ptr_read_at_owned(',
                           'c2tc_ptr_read_at_owned(identity(', 'Ptr<int> copy = c2tc_ptr_read_at_owned(',
                           'c2tc_value_write_at(&_Const (values)', 'c2tc_value_write_at(&_Const (pointers)'):
                assert helper in text, (target, helper)
        if name == 'pointer_inc_dec' and model == 'refcount':
            body = re.search(r'\bunused_steps\([^)]*\)\s*\{(.*?)\n\}', text, re.S)
            assert body and 'RefMut<' not in body[1], target
            for helper in ('c2tc_value_ptr_advance(',
                           'c2tc_value_ptr_advance_owned('):
                assert helper in body[1], (target, helper)
        if name == 'unused_parameters' and model == 'refcount':
            for function in ('scalar', 'callback', 'prefix', 'managed', 'rebuilt'):
                signature = re.search(r'\b' + function + r'\([^;{}]*\)\s*\{', text)
                assert signature and '__attribute__((unused))' in ''.join(
                    signature.group().split()), (target, function)
        if name == 'function_visibility':
            if model == 'refcount':
                assert text.count('warn_unused_result') == 2, target
                assert not re.search(r'__attribute__\s*\(\([^)]*\b(?:const|pure)\b', text), target
            ir = out / f'{name}-{model}.ll'
            run([args.clang, *flags, '-fvisibility=hidden', '-S', '-emit-llvm',
                 target, '-o', ir], out / f'{name}-{model}.ir.log')
            definitions = ir.read_text()
            for symbol, hidden in {'exported': False, 'trailing': False,
                    'hidden': True, 'get_callback': False,
                    'get_hidden_callback': True}.items():
                definition = re.search(r'^define\s+[^\n]*@' + symbol + r'\(',
                                       definitions, re.M)
                assert definition and bool(re.search(r'\bhidden\b',
                        definition.group().split('@')[0])) == hidden, (ir, symbol)
        return target, text

    def compile_run(target, expected, argv, diagnostic=None, extra_sources=(), extra_flags=()):
        binary = target.with_suffix('')
        run([args.clang, *flags, *extra_flags, target, *extra_sources, archive, '-lpthread', '-lm',
             '-o', binary], binary.with_suffix('.build.log'))
        result = run([binary, *argv], binary.with_suffix('.run.log'), expected,
                     separate_stderr=formatted and expected == 0)
        if diagnostic:
            assert diagnostic.encode() in result.stdout, binary
        return result

    def compile_shared_case(sources, model, name, standard='gnu11'):
        database = out / (name + '-database')
        database.mkdir(exist_ok=True)
        commands = [dict(directory=str(FIXTURES), file=str(source),
                         arguments=['cc', f'-std={standard}', '-c', str(source)])
                    for source in sources]
        (database / 'compile_commands.json').write_text(json.dumps(commands))
        if model == 'unsafe':
            targets = [translate(source, model, f'{name}-{source.stem}')[0]
                       for source in sources]
            includes = [f'-I{parent}' for parent in dict.fromkeys(source.parent for source in sources)]
            return compile_run(targets[0], 0, [], extra_sources=targets[1:], extra_flags=includes)
        command = [*converter, '--dir', database, '--model', model, '--rules', args.rules]
        log = out / f'{name}-{model}.translate.log'
        files = out / f'{name}-{model}-files'
        run([*command, '--out-dir', files], log)
        targets = [files / source.with_suffix('.tc').name for source in sources]
        return compile_run(targets[0], 0, [], extra_sources=targets[1:])

    if args.source:
        helpers = []
        for i, source in enumerate(args.native_source):
            obj = out / f'native-helper-{i}.o'
            run(['cc', '-O0', '-c', source.resolve(), '-o', obj],
                out / f'native-helper-{i}.build.log')
            helpers.append(obj)
        for source in args.source:
            source = source.resolve()
            name = source.stem
            native = out / f'{name}-native'
            run(['cc', '-O0', source, *helpers, '-lm', '-o', native],
                native.with_suffix('.build.log'))
            expected = run([native], native.with_suffix('.run.log'),
                           expected=None)
            if expected.returncode < 0:
                raise RuntimeError(f'{source}: native input terminated by a signal')
            for model in models:
                target, text = translate(source, model, name, rules=args.rules)
                if name == 'converter2_pointer_roots' and model == 'refcount':
                    assert 'c2tc_copy_object_bytes_forward' in text, target
                if name == 'pointer_representation':
                    assert 'c2tc_ptr_to_any<' not in text, target
                    for helper in ('.to_any()',
                                   'c2tc_ptr_from_any<unsigned char>',
                                   'c2tc_ptr_to_any_owned<', 'c2tc_ptr_from_any_owned<'):
                        assert helper in text, (target, helper)
                actual = compile_run(target, expected.returncode, [], extra_sources=helpers)
                assert actual.stdout == expected.stdout, (target, expected.stdout,
                                                         actual.stdout)
        if args.suite == 'pointerviews':
            # Never run safety negatives as native C. Reuse the just-built targets.
            negatives = {
                'pointer_slot_views': [('o', 1, 'Index out of bound'),
                                       ('f', -6, 'offset is out of bounds'),
                                       ('s', -6, 'whose lifetime has ended'),
                                       ('d', -6, 'whose lifetime has ended')],
                'erased_pointer_slots': [('o', 1, 'Index out of bound'),
                                         ('f', -6, 'offset is out of bounds'),
                                         ('s', -6, 'whose lifetime has ended'),
                                         ('d', -6, 'whose lifetime has ended')],
                'pointer_byte_storage': [('d', -6, 'whose lifetime has ended'),
                    ('s', -6, 'whose lifetime has ended'), ('r', -6, 'whose lifetime has ended'),
                    ('u', -6, 'integer address does not identify a live object'),
                    ('w', -6, 'pointer byte provenance'), ('m', -6, 'pointer byte provenance')],
                'function_pointer_bytes': [('f', -6, 'pointer byte provenance'),
                    ('s', -6, 'function pointer byte type mismatch'),
                    ('d', -6, 'pointer byte kind mismatch'), ('r', -6, 'pointer byte kind mismatch'),
                    ('p', -6, 'incomplete pointer byte provenance'), ('o', -6, 'Read is out of bounds'),
                    ('m', -6, 'pointer byte provenance'), ('n', -6, 'null function pointer')],
                'union_pointer_storage': [('s', -6, 'whose lifetime has ended'),
                    ('d', -6, 'whose lifetime has ended'), ('o', 1, 'Index out of bound'),
                    ('b', -6, 'pointer byte provenance'), ('n', -6, 'pointer byte provenance')],
                'pointer_object_copy': [('o', -6, 'Read is out of bounds'),
                                        ('s', -6, 'whose lifetime has ended'),
                                        ('d', -6, 'whose lifetime has ended'),
                                        ('b', -6, 'integer address does not identify a live object')],
                'value_view_bytes': [('o', -6, 'Read is out of bounds'),
                    ('b', -6, 'pointer byte provenance'), ('s', -6, 'whose lifetime has ended'),
                    ('d', -6, 'whose lifetime has ended')],
                'pointer_offsets': [(arg, -6, 'offset does not fit in ptrdiff_t') for arg in ('u', 'n', 'h', 'l')],
                'pointer_integer_roundtrip': [(arg, -6, 'The integer address does not identify a live object.')
                    for arg in ('u', 's', 'f', 'r')] + [('o', 1, 'Index out of bound')],
                'integer_sentinels': [(arg, -6, 'The integer address does not identify a live object.')
                    for arg in ('r', 'w')] + [('f', -6, 'does not identify a heap allocation')],
                'temporary_array_fields': [('d', -6, 'whose lifetime has ended'),
                    ('i', -6, 'whose lifetime has ended'),
                    ('c', -6, 'whose lifetime has ended'),
                    ('o', 1, 'Index out of bound')],
                'view_composition': [('o', -6, 'Read is out of bounds'), ('d', -6, 'whose lifetime has ended'),
                    ('b', -6, 'pointer byte provenance'), ('p', -6, 'whose lifetime has ended')],
                'boundary_pointer_outputs': [('o', -6, 'Read is out of bounds'),
                                             ('d', -6, 'whose lifetime has ended')],
                'boundary_pointer_updates': [(arg, -6, 'passed to the native call is outside its source object')
                    for arg in ('r', 'b', 'o', 'm')] + [('d', -6, 'whose lifetime has ended')],
                'stdio_streams': [('n', -6, 'null pointer'), ('d', -6, 'whose lifetime has ended')],
                'record_parent_recovery': [('t', 1, 'Index out of bound'),
                    ('o', -6, 'Read is out of bounds'), ('n', -6, 'Read is out of bounds'),
                    ('d', -6, 'whose lifetime has ended'), ('b', -6, 'Read is out of bounds')],
                'boundary_views': [(arg, -6, 'returned a pointer outside the source object')
                    for arg in ('b', 'm', 'a')] + [('u', 1, 'Index out of bound'),
                    ('s', -6, 'boundary string exceeds capacity'),
                    ('l', -6, 'invalid boundary buffer length'),
                    ('c', 1, 'Index out of bound'), ('n', -6, 'null pointer'),
                    ('d', -6, 'whose lifetime has ended')],
                'boundary_pointer_aliases': [('x', -6, 'incompatible boundary output aliases'),
                                             ('r', -6, 'null boundary argument')],
            }
            negatives['erased_function_storage'] = [
                ('x', -6, 'erased function pointer type mismatch')]
            for name, checks in negatives.items():
                for arg, expected, message in checks:
                    result = run([out / f'{name}-refcount', arg],
                                 out / f'{name}-{arg}.run.log', expected)
                    assert message.encode() in result.stdout, (name, arg, result.stdout)
            runtime_cases = {'value_views': [(1, 1, 'has been borrowed'),
                    (2, 1, 'has been mut borrowed'), (3, -6, 'offset is out of bounds'),
                    (4, -6, 'whose lifetime has ended'), (5, -6, 'Cannot free '),
                    (6, -6, 'whose lifetime has ended'), (7, -6, 'Cannot free ')],
                'ptr_byte_ops': [],
                'function_bytes': [(1, -6, 'function pointer byte type mismatch'),
                    (2, -6, 'pointer byte kind mismatch'), (3, -6, 'pointer byte kind mismatch'),
                    (4, -6, 'pointer bytes have no provenance'),
                    (5, -6, 'incomplete pointer byte provenance'),
                    (6, -6, 'function pointer byte type mismatch'),
                    (7, -6, 'pointer byte provenance')],
                'composed_slices': [(1, -6, 'has been borrowed'),
                    (2, -6, 'has been mut borrowed'), (3, -6, 'Cannot free '),
                    (4, -6, 'whose lifetime has ended'), (5, -6, 'Index out of bound'),
                    (6, -6, 'Index out of bound'), (7, -6, 'has been borrowed'),
                    (8, -6, 'whose lifetime has ended')],
                'value_bytes': [(1, 1, 'has been borrowed'),
                    (2, 1, 'has been mut borrowed'), (3, -6, 'Cannot free '),
                    (4, -6, 'whose lifetime has ended'), (5, -6, 'Read is out of bounds'),
                    (6, -6, 'The byte width does not match the value view.'),
                    (7, -6, 'object byte storage requires provenance')],
                'value_slices': [(1, 1, 'has been borrowed'),
                    (2, 1, 'has been mut borrowed'), (3, 1, 'Index out of bound'),
                    (4, 1, 'Index out of bound'), (5, -6, 'Cannot free '),
                    (6, -6, 'whose lifetime has ended'), (7, 1, 'has been borrowed'),
                    (8, 1, 'has been mut borrowed'), (9, -6, 'Cannot write through a read-only element slice.')],
                'reinterpret_guards': [(1, 1, 'has been borrowed'),
                    (2, 1, 'has been mut borrowed'), (3, 1, 'has been borrowed'),
                    (4, 1, 'has been mut borrowed'), (5, -6, 'Cannot free '),
                    (6, -6, 'Cannot free '), (7, 1, 'has been borrowed'),
                    (8, 1, 'has been mut borrowed'), (9, 1, 'has been borrowed'),
                    (10, 1, 'has been mut borrowed'), (11, 1, 'has been mut borrowed'),
                    (12, 1, 'has been mut borrowed')],
                'pointer_positions': [(1, -6, 'inconsistent pointer byte provenance'),
                    (2, -6, 'The integer address does not identify a live object.')],
                'native_spans': [(1, -6, 'out of bounds for this native buffer'),
                    (2, -6, 'whose lifetime has ended'), (3, -6, 'whose lifetime has ended'),
                    (4, 1, 'has been borrowed'), (5, 1, 'has been mut borrowed'),
                    (6, -6, 'Cannot free ')],
                'integer_provenance': [(1, 1, 'has been mut borrowed'), (2, 1, 'has been borrowed'),
                    (3, -6, 'The integer address does not identify a live object.'),
                    (4, -6, 'The integer address does not identify a live object.')],
                'source_ranges': [(1, -6, 'whose lifetime has ended'), (2, -6, 'Read is out of bounds'),
                    (3, -6, 'byte length overflow')],
                'record_parents': [(1, 1, 'has been borrowed'),
                    (2, 1, 'has been mut borrowed'), (3, -6, 'whose lifetime has ended'),
                    (4, -6, 'Cannot free '), (5, -6, 'Read is out of bounds')],
                'storage_regions': [(1, 1, 'Index out of bound'),
                    (2, 1, 'has been mut borrowed'), (3, 1, 'has been borrowed'),
                    (4, -6, 'whose lifetime has ended'), (5, -6, 'Cannot free '),
                    (6, -6, 'The integer address does not identify a live object.'),
                    (7, -6, 'whose lifetime has ended'), (8, 1, 'has been mut borrowed')],
                'byte_storage': [(1, -6, 'incomplete pointer byte provenance'),
                    (2, -6, 'incomplete pointer byte provenance'),
                    (3, -6, 'incomplete pointer byte provenance')],
                'object_bytes': [(1, -6, 'incomplete pointer byte provenance'),
                    (2, -6, 'inconsistent pointer byte provenance'),
                    (3, -6, 'whose lifetime has ended'),
                    (4, -6, 'incomplete pointer byte provenance'),
                    (5, -6, 'pointer bytes have no provenance')],
                'erased_slot_views': [(1, 1, 'has been borrowed'),
                    (2, 1, 'has been mut borrowed'), (3, -6, 'whose lifetime has ended'),
                    (4, -6, 'whose lifetime has ended')]}
            runtime_tests = ROOT / 'libc2tc/tests'
            flags.append(f'-I{runtime_tests}')
            for name, checks in runtime_cases.items():
                runtime = out / f'{name}.tc'
                shutil.copyfile(runtime_tests / runtime.name, runtime)
                helpers = (runtime_tests / 'function_bytes_helper.tc',) if name == 'function_bytes' else ()
                compile_run(runtime, 0, [], extra_sources=helpers)
                for count, expected, message in checks:
                    result = run([runtime.with_suffix(''), *(['x'] * count)],
                                 out / f'{name}-{count}.run.log', expected)
                    assert message.encode() in result.stdout, (name, count, result.stdout)
            # C output uses _Safe callback types. Hand-written matching _Safe
            # and _Unsafe template instances fail upstream name mangling.
            mixed_callbacks = run(
                [args.clang, *flags, '-DC2TC_TEST_MIXED_FUNCTION_POINTERS',
                 '-c', out / 'function_bytes.tc', '-o', out / 'mixed_function_bytes.o'],
                out / 'mixed_function_bytes.build.log', expected=1)
            assert b'definition with same mangled name' in mixed_callbacks.stdout
            count = 1 + sum(map(len, negatives.values())) + sum(map(len, runtime_cases.values()))
            print(f'pointerviews: {len(args.source)} C comparisons, '
                  f'{len(runtime_cases)} runtime cases, '
                  f'{count} target safety checks passed (refcount)')
        else:
            print(f'{len(args.source)} selected inputs passed: {", ".join(models)}')
        return

    results = []
    cases = ([('scalar', []), ('math_rule', []),
              ('main_args', ['hello', 'world']), ('main_boxed_arg', []),
              ('main_const_args', ['hello']), ('native_float_feature', []),
              ('native_strict_time', []), ('function_prototypes', []),
              ('variable_arrays', []), ('tag_declarations', []),
              ('self_include', [])] if args.suite == 'entry' else
             [('native_builtin_types', []), ('numeric', []), ('expressions', []), ('native_promotions', []), ('native_returns', []), ('native_long_double', []), ('native_float_inc', []), ('native_complex', [])] if args.suite == 'scalar' else
             [('assignments', []), ('local_assignments', []), ('expression_results', []), ('scoped_access', []), ('statement_blocks', []), ('loops', []), ('native_for_init', []), ('function_return_tail', []), ('goto_natural_loop', [])] if args.suite == 'control' else
             [('switches', []), ('switch_loops', []), ('switch_selectors', [])] if args.suite == 'switch' else
             [('pointer_basics', []), ('pointer_control', []), ('pointer_inc_dec', [])] if args.suite == 'pointer' else
             [('array_values', []), ('array_pointers', []), ('native_array_control', [])] if args.suite == 'array' else
             [('literals', []), ('literal_context', [])] if args.suite == 'literal' else
             [('void_roundtrip', []), ('byte_cast', [])] if args.suite == 'cast' else
             [('heap_values', []), ('heap_control', []), ('l01_error_path', []), ('native_checked_assign', []), ('native_cstdlib', []), ('projection_bytes', [])] if args.suite == 'alloc' else
             [('fnptr_safe', []), ('fnptr_values', []), ('fnptr_pointers', []), ('fnptr_records', []), ('fnptr_va_safety', []), ('function_visibility', [])] if args.suite == 'fnptr' else
             [('signal_alias', [])] if args.suite == 'signalalias' else
             [('typedef_values', []), ('stdint_aliases', []), ('native_typedefs', []), ('native_declarators', []), ('const_aliases', []), ('native_external_typedef', [])] if args.suite == 'typedefs' else
             [('libfnptr_values', []), ('libfnptr_memory', []), ('native_cstring', []),
              ('native_char', []), ('native_symbol_override', [])] if args.suite == 'libfnptr' else
             [('variadic_scalars', []), ('variadic_cursors', []),
              ('fnptr_va_safety', [])] if args.suite == 'variadic' else
             [('format_values', []), ('sprintf_storage', []), ('cstring_append', []),
              ('borrowed_cstring_rules', []), ('rule_scalar_results', []),
              ('native_math_strtod', []), ('scan_values', []), ('scan_matrix', []), ('scan_stream', []),
              ('format_streams', [str(out / 'format-stream.txt')]),
              ('native_fgets_errno', []), ('socket_short_address', []),
              ('native_time_format', []), ('native_time_decode', []), ('native_file_metadata', []),
              ('native_writev', []), ('native_glob', []),
              ('native_locale', [])] if args.suite == 'format' else
             [('varfnptr_values', []), ('varfnptr_files', [str(out / 'varfnptr-file.txt')]),
              ('native_unistd', [str(out / 'native-unistd-file.txt')])] if args.suite == 'varfnptr' else
             [('record_values', []), ('record_fields', []), ('field_pointer_write', []), ('field_value_write', []), ('field_null', []), ('assignment_results', []), ('record_calls', []), ('fnptr_owned_slots', []), ('fnptr_owned_storage', []), ('fnptr_owned_safety', []),
              ('record_search', []), ('native_record_copy', []), ('native_copy_arguments', []), ('native_record_arrays', []), ('array_read_fields', []), ('array_index_order', []), ('native_field_reads', []), ('native_field_control', []), ('native_record_return', []), ('native_temporary_fields', []), ('flexible_record_elements', []),
               ('owned_bit_fields', []), ('comma_field_pointer', [])] if args.suite == 'record' else
             [('record_bytes', []), ('record_heap', []),
              ('record_native_array_bytes', []), ('bit_field_bytes', []),
               ('record_pointer_bytes', [])] if args.suite == 'recordbytes' else
             [('union_values', []), ('union_nested', []), ('union_calls', []), ('union_opaque', [])] if args.suite == 'union' else
             [('nested_array_values', []), ('nested_array_fields', []), ('matrix_field_values', []), ('nested_array_heap', []), ('nested_array_calls', [])] if args.suite == 'nestedarray' else
             [('globals', []), ('global_records', []), ('global_callbacks', []), ('global_va', []), ('global_identity', []), ('global_value_access', []), ('global_record_tables', []),
              ('native_atomic_storage', [])] if args.suite == 'global' else
             [('local_records', []), ('anonymous_records', []), ('local_record_heap', []), ('enum_values', []), ('enum_records', []), ('native_enums', []), ('native_system_constants', []), ('target_keywords', []), ('source_names', [])] if args.suite == 'types' else
             [('record_alignment', []), ('native_layout_queries', []), ('mapped_record_initializers', []), ('system_scalar_aliases', [])] if args.suite == 'layout' else
             [('compound_values', []), ('native_value_compounds', []), ('compound_scopes', []), ('compound_globals', [])] if args.suite == 'compound' else
             [('flexible_heap', []), ('flexible_values', []), ('flexible_legacy', [])] if args.suite == 'flexible' else
             [('l01_error_path', []), ('l02_stack_record', [])] if args.suite == 'security' else
             [(name, []) for name in UPSTREAM_CASES[args.suite]]
             if args.suite in UPSTREAM_CASES else
             [('static_assert_values', []), ('static_assert_scopes', [])])
    if args.suite == 'fnptr' and args.model == 'refcount':
        cases.append(('unused_parameters', []))
    if args.suite == 'format':
        cases.append(('managed_vsnprintf', []))
    if args.suite == 'control' and args.model == 'refcount':
        cases.append(('native_constant_branches', []))
    if args.suite == 'types':
        if os.uname().sysname == 'Linux':
            cases.append(('native_getrandom', []))
        else:
            cases = [(name, argv) for name, argv in cases if name != 'native_system_constants']
            print('SKIP native_system_constants: Linux sys/epoll.h is unavailable', flush=True)

    def function_bodies(text, names):
        starts = [re.search(r'\b' + name + r'(?:_\d+)?\s*\(', text).start()
                  for name in (*names, 'main')]
        return [text[start:end] for start, end in zip(starts, starts[1:])]

    def run_case(name, argv):
        source = SECURITY_SOURCES.get(name, FIXTURES / f'{name}.c')
        native = out / f'{name}-native'
        native_flags = []
        if name == 'native_external_typedef':
            native_flags += ['-isystem', str(FIXTURES / 'system_typedef')]
        run(['cc', '-O0', *native_flags, source, '-lm', '-o', native],
            out / f'{name}-native.build.log')
        native_result = run([native, *argv], out / f'{name}-native.run.log',
                            separate_stderr=formatted)
        if name == 'native_long_double':
            # ARM 等目标的 long double 可能与 double 同精度；比较源 C 实际结果。
            native_precision = subprocess.run([native, 'precision'], capture_output=True, timeout=60)
            assert native_precision.returncode in (0, 1), native_precision
            (out / f'{name}-native.precision.log').write_bytes(native_precision.stdout + native_precision.stderr)
        for model in models:
            target, text = translate(source, model, name,
                                     extra_cflags=['-isystem' + str(FIXTURES / 'system_typedef')]
                                     if name == 'native_external_typedef' else ())
            if name == 'borrowed_cstring_rules' and model == 'refcount':
                assert len(re.findall(r'\brefcount_strlen_borrowed\s*\(', text)) == 1, target
                assert len(re.findall(r'\brefcount_strcmp_borrowed\s*\(', text)) == 2, target
                assert re.search(r'\brefcount_strcmp\s*\(', text), target
                assert re.search(r'\brefcount_strlen\s*\(', text), target
                assert len(re.findall(r'\brefcount_strlen_array\s*\(', text)) == 2, target
                assert re.search(r'\bchar\s+buffer\s*\[\s*16\s*\]', text), target
                assert re.search(r'\bchar\s+buffer\s*\[\s*4\s*\]', text), target
                assert len(re.findall(r'\brefcount_memset_array\s*\(', text)) == 1, target
                assert len(re.findall(r'\bc2tc_copy_array_bytes\s*\(', text)) == 2, target
                assert len(re.findall(r'\brefcount_memcmp_array\s*\(', text)) == 3, target
                assert re.search(r'\bunsigned char\s+write_dst\s*\[\s*5\s*\]', text), target
                for array in ('shared', 'staged', 'overlap', 'identical', 'returned',
                              'chain_a', 'chain_b', 'chain_c'):
                    assert re.search(r'\bValue<FixedArray<char>>\s+' + array + r'\b',
                                     text), target
            if name == 'native_builtin_types':
                assert re.search(r'\bint\s+plain\s*=\s*3\b', text), target
                assert re.search(r'\blong\s+long\s+signed_value(?:_\d+)?', text), target
                assert re.search(r'\bunsigned\s+long\s+long\s+unsigned_value(?:_\d+)?', text), target
                assert not re.search(r'\b(?:u?int(?:8|16|32|64)_t)\b', text), target
                assert re.search(r'\bchar\s+plain_char\s*=', text), target
                if model == 'unsafe':
                    assert '__c2tc_return' not in text and '__c2tc_goto' not in text, target
            if name == 'native_char' and model == 'refcount':
                assert re.search(r'\bPtr\s*<\s*char\s*>', text), target
                assert 'Ptr<Ptr<char>>' in text and 'int8_t' not in text, target
                assert 'c2tc_ptr_from_stack_array(&_Const (signed_copy)' in text, target
            if name in ('enum_values', 'enum_records', 'native_enums'):
                assert re.search(r'\benum\s+\w+\s*:\s*[^;{]+;', text), target
                assert re.search(r'\benum\s+\w+\s*:\s*[^;{]+\{', text), target
                assert not re.search(r'#define\s+\w+_(?:RED|STATE_MIN|SIGNED_MIN)\b', text), target
                if name == 'native_enums':
                    assert ('c2tc_float_to_int<' in text) == (model == 'refcount'), target
                    if model == 'refcount':
                        assert 'C2TCFn' not in text and 'c2tc_va_from_integer<' in text, target
            if name == 'native_typedefs':
                assert re.search(r'typedef\s+int\s+Count\s*;', text), target
                assert re.search(r'typedef\s+Count\s+Total\s*;', text), target
                assert re.search(r'\bLocal\s+before\s*=', text), target
                value_alias = 'Value_' if model == 'refcount' else 'Value'
                assert re.search(r'typedef\s+unsigned(?:\s+int)?\s+' + value_alias + r'\s*;', text), target
            if name == 'const_aliases' and model == 'unsafe':
                assert re.search(r'\bFixed\s+alias\s*=', text), target
                assert re.search(r'\bFixedCallback\s+callback\s*=', text), target
                assert re.search(r'\bLocalFixed\s+local\s*=', text), target
                assert not re.search(r'const\s+int\s*\*\s*alias\s*=', text), target
            if name == 'stdint_aliases':
                assert '#include "stdint/stdint.th"' not in text, target
                assert re.search(r'typedef\s+uint32_t\s+Word\s*;', text), target
                assert re.search(r'\bWord\s+copy\s*=', text), target
                if model == 'refcount':
                    assert text.count('C2TC_WITH_MUT') >= 7, target
                    assert not re.search(r'\b(?:place_)?borrow_mut\s*\(\s*&_Const\b', text), target
                    assert 'C2TCFn' not in text and 'c2tc_va_from_integer<' in text, target
                    assert 'C2TC_DEFINE_RECORD(' in text, target
            if name == 'native_declarators':
                assert re.search(r'\bint\s+plain\s*\[3\]', text), target
                assert re.search(r'\bLocal\s+local_values\s*\[2\]', text), target
                if model == 'unsafe':
                    assert re.search(r'\bmatrix\s*\[2\]\s*\[3\]', text), target
                    assert re.search(r'\(\*\s*callbacks\s*\[2\]\s*\)\s*\(int\s*\)', text), target
                    assert re.search(r'typedef\s+int\s+Function\s*\(int\s*\)', text), target
                    assert re.search(r'invoke_row(?:_\d+)?\s*\(\s*int\s*\(\*row\)\s*\[3\]', text), target
                    assert re.search(r'invoke(?:_\d+)?\s*\(\s*int\s*\(\*\s*callback\)\s*\(int\s*\)', text), target
                    compact = ''.join(text.split())
                    assert len(re.findall(r'int\(\*select_callback(?:_\d+)?\(intmode\)\)\(int\)', compact)) == 2, target
                    assert re.search(r'int\(\*select_row(?:_\d+)?\(void\)\)\[3\]', compact), target
                    assert re.search(r'int\(\*\(\*select_factory(?:_\d+)?\(void\)\)\(void\)\)\[3\]', compact), target
                    assert 'int(*(*provider)(int))(int)' in compact, target
                    assert 'int(*(*get_row)(void))[3]' in compact, target
                    assert '__c2tc_return' not in text, target
            if name == 'fnptr_safe' and model == 'refcount':
                assert '_Unsafe' not in text, target
            if name == 'fnptr_values' and model == 'refcount':
                names = ('apply', 'choose', 'once', 'call_with_update', 'call_forward', 'main')
                declarations = [
                    re.search(r'^_Safe [^{;\n]*\b' + function + r'(?:_\d+)?\s*\(', text, re.M)
                    for function in names
                ]
                assert all(declarations), target
                starts = [match.start() for match in declarations] + [len(text)]
                bodies = dict(zip(names, (text[a:b] for a, b in zip(starts, starts[1:]))))
                for function in ('apply', 'call_with_update', 'call_forward', 'main'):
                    assert 'Cannot call a null function pointer.' in bodies[function], (target, function)
                assert 'C2TC_EXPR_SCOPE' not in bodies['apply'], target
                assert 'c2tc_postfix_inc(' in bodies['call_with_update'], target
                assert re.search(r'\bgoto\s+done\s*;', bodies['call_forward']), target
                assert '__c2tc_goto' not in bodies['call_forward'], target
            if name == 'mapped_record_initializers' and model == 'refcount':
                for record in ('Passwd', 'Pollfd', 'Timeval'):
                    assert re.search(r'\(\s*' + record + r'\s*\)\s*\{', text), target
                assert not re.search(r'_Owned\s+struct\s+ClockPair\b', text), target
                assert 'c2tc_clone' not in text, target
                assert not re.search(r'_Owned\s+struct\s+NativeNumbers\b', text), target
            if name == 'assignments':
                assert re.search(r'\(\s*x\s*=\s*5\s*\)', text), target
                assert re.search(r'\(\s*x\s*\+=\s*3\s*\)', text), target
                assert ('c2tc_float_to_int' in text) == (model == 'refcount'), target
            if name == 'literals':
                assert re.search(r'\bexact\s*\[\s*3\s*\]\s*=\s*"abc"', text), target
                assert re.search(r'\bwide_units\s*\[\s*3\s*\]\s*=\s*L"', text), target
                assert "L'a'" in text and "'AB'" in text, target
            if name == 'numeric':
                assert ('c2tc_float_to_int' in text) == (model == 'refcount'), target
                assert '0x1234UL' in text and 'WITH_UL' not in text, target
                assert '017U' in text and '1e-3F' in text, target
                assert '0x1.8p+1' in text and 'HEX_FLOAT' not in text, target
                assert '18446744073709551615ULL' in text, target
            if name == 'native_long_double':
                assert 'long double' in text, target
                assert ('__builtin_va_arg' in text) == (model == 'unsafe'), target
            if name == 'native_float_inc':
                helpers = re.findall(r'c2tc_(?:prefix|postfix)_(?:inc|dec)\(&_Mut', text)
                assert bool(helpers) == (model == 'refcount'), target
            if name == 'scoped_access' and model == 'refcount':
                assert 'C2TC_WITH_MUT_AT(' in re.sub(r'\s+', '', text), target
                assert 'C2TC_WITH_MUT(' in re.sub(r'\s+', '', text), target
                assert not re.search(r'static\s+_Safe[^{};]*__c2tc_update_\d+\s*\(', text), target
                assert '__c2tc_context' not in text, target
            if name == 'native_cstring' and model == 'refcount':
                assert 'refcount_memmove' in text, target
                assert '__c2tc_rule_function_memmove' in text, target
            if name == 'native_checked_assign' and model == 'refcount':
                compact = re.sub(r'\s+', '', text)
                assert 'c2tc_ptr_eq_owned' not in compact, target
                assert '(p).is_null()' in compact, target
                assert '(p).write(7)' in compact, target
                assert '__c2tc_index=(ptrdiff_t)(1);(p).write_at(__c2tc_index,value)' in compact, target
                assert '__c2tc_Item_value_write(&_Const(record),11)' in compact, target
                assert re.search(r'__c2tc_rhs=answer(?:_\d+)?\(\)', compact), target
            if name == 'global_identity' and model == 'refcount':
                for var in ('values', 'rows', 'cell'):
                    assert re.search(rf'C2TC_DEFINE_GLOBAL_VALUE_NAMED\(\s*__c2tc_{var}_get\b', text), target
            if name == 'global_value_access' and model == 'refcount':
                assert 'C2TC_WITH_VALUE_PTR_OWNED(' in text, target
                assert 'c2tc_value_ptr_read_at_owned(' in text, target
            if name == 'void_roundtrip' and model == 'refcount':
                assert text.count('c2tc_ptr_from_any_slot<') == 2, target
            if name == 'expressions':
                assert '?' in text and '__c2tc_result' not in text, target
                # count_void updates a global and must release its guard and owner.
                assert 'c2tc_discard' not in text[text.index('int main('):], target
                assert 'c2tc_discard(__c2tc_guard);' in text, target
                assert 'c2tc_discard(__c2tc_target);' in text, target
                assert re.search(r'add(?:_\d+)?\s*\(\s*value\s*,\s*value\s*\)', text), target
            if name == 'native_promotions':
                for dest, src in [('promoted_signed', 'small_signed'),
                                  ('promoted_unsigned', 'small_unsigned'),
                                  ('promoted_short', 'small_short'),
                                  ('wide', 'high'), ('promoted_float', 'small_float')]:
                    assert re.search(r'\b' + dest + r'\s*=\s*' + src + r'\s*;', text), target
                assert ('c2tc_float_to_int' in text) == (model == 'refcount'), target
            if name == 'native_returns':
                begin = text.index('preserve_evaluation_')
                end = text.index('constant_owned_', begin)
                assert ('__c2tc_return' in text[begin:end]) == (model == 'refcount'), target
                end = text.index('copy_owned_scope_', end)
                assert '__c2tc_return' not in text[text.index('constant_owned_', begin):end], target
                begin = end
                end = text.index('branches_', begin)
                assert '__c2tc_return' not in text[begin:end], target
                begin = text.index('floating_owned_')
                end = begin + re.search(r'\bmain\s*\(', text[begin:]).start()
                assert '__c2tc_return' not in text[begin:end], target
                for function in ('native_sum', 'native_choose', 'native_call', 'unused_pointer'):
                    body = re.search(r'\b' + function + r'(?:_\d+)?\s*\([^)]*\)\s*\{(.*?)\n\s*\}', text, re.S)
                    assert body, target
                    assert ('__c2tc_return' in body[1]) == (function == 'unused_pointer' and model == 'refcount'), target
                names = ('direct_pointer', 'indexed_pointer', 'arrow_pointer', 'choose_pointer', 'pointer_forward', 'floating_owned')
                starts = [re.search(r'\b' + name + r'(?:_\d+)?\s*\(', text).start() for name in names]
                bodies = [text[a:b] for a, b in zip(starts, starts[1:])]
                assert all(('__c2tc_return' in body) == (model == 'refcount') for body in bodies), target
                assert ('__c2tc_goto' in bodies[-1]) == (model == 'refcount'), target
                assert ('goto __c2tc_label_' in bodies[-1]) == (model == 'unsafe'), target
            if name == 'variadic_cursors':
                body = re.search(r'\bunused_args(?:_\d+)?\s*\([^)]*\)\s*\{(.*?)\n\s*\}', text, re.S)
                assert body, target
                assert ('__c2tc_return' in body[1]) == (model == 'refcount'), target
                body = re.search(r'\bunused_cursor(?:_\d+)?\s*\([^)]*\)\s*\{(.*?)\n\s*\}', text, re.S)
                assert body and '__c2tc_return' in body[1], target
                if model == 'refcount':
                    assert '__attribute__((sentinel' not in text, target
                    assert 'C2TC_VA_FROM_FUNCTION(' in text and 'C2TC_VA_AS_FUNCTION(' in text, target
                    assert '_Unsafe' not in text, target
            if name == 'native_system_constants':
                assert re.search(r'\b(?:EPOLLET|2147483648U)\b', text), target
                assert '((unsignedint)(2147483648))' not in ''.join(text.split()), target
            if name == 'native_layout_queries':
                compact = ''.join(text.split())
                assert 'sizeof(int)' in compact and '_Alignof(int)' in compact, target
                assert not re.search(r'\(\(size_t\)\d+', compact), target
                assert '8UL' in compact and '16UL' in compact and '32UL' in compact, target
                assert '18446744073709551612UL' in compact, target
                assert 'sizeof(Ptr<' not in compact and '_Alignof(StrongInt)' not in compact, target
                assert '__builtin_offsetof(' not in compact, target
                names = ('unevaluated', 'selected_layout', 'query_forward', 'query_with_owner')
                starts = [re.search(r'\b' + name + r'(?:_\d+)?\s*\(', text).start() for name in names]
                starts.append(re.search(r'\bmain\s*\(', text).start())
                bodies = [text[a:b] for a, b in zip(starts, starts[1:])]
                assert all('__c2tc_return' not in body and '__c2tc_condition' not in body
                           and '__c2tc_state' not in body for body in bodies), target
                assert 'goto ' in bodies[2] and 'queried_' not in bodies[0], target
            if name == 'native_enums':
                names = ('choose_signed', 'sequence_signed', 'enum_forward', 'promoted')
                starts = [re.search(r'\b' + name + r'(?:_\d+)?\s*\(', text).start() for name in names]
                bodies = [text[a:b] for a, b in zip(starts, starts[1:])]
                assert all('__c2tc_return' not in body and '__c2tc_condition' not in body
                           and '__c2tc_state' not in body and '__c2tc_target' not in body
                           for body in bodies), target
                assert '?' in bodies[0] and 'goto ' in bodies[2], target
            if name == 'switch_loops':
                assert '__c2tc_continue_' not in text and '__c2tc_switch_value' not in text, target
            if name == 'switch_selectors':
                names = ('plain', 'once', 'shadow', 'hoisted', 'guarded',
                         'indexed', 'checked_step', 'labeled')
                bodies = dict(zip(names, function_bodies(text, names)))
                assert '__c2tc_switch_value' not in bodies['plain'] + bodies['once'], target
                assert 'switch' in bodies['checked_step'] and 'continue;' in bodies['checked_step'], target
                if model == 'refcount':
                    hoisted = bodies['hoisted']
                    assert hoisted.index('FixedArray<') < hoisted.index('switch'), target
                    assert '.read()' in bodies['guarded'], target
                    assert 'c2tc_checked_offset' in bodies['indexed'], target
                    assert '__c2tc_jump' in bodies['labeled'], target
            if name == 'record_alignment':
                compact = ''.join(text.split())
                assert 'sizeof(int)' in compact and '_Alignof(int)' in compact, target
                assert 'sizeof(Ptr<' not in compact, target
            if name == 'function_return_tail':
                assert '#include <stddef.h>' not in text and '#include <stdint.h>' not in text, target
                names = ('tail_read', 'tail_direct', 'tail_nested', 'tail_checked', 'tail_call',
                         'tail_null', 'tail_nested_null', 'tail_complete', 'tail_complete_nested',
                         'tail_complete_owned', 'tail_complete_after_prefix', 'tail_conditional', 'tail_empty',
                         'tail_only_null', 'tail_goto', 'tail_label')
                bodies = function_bodies(text, names)
                missing = {'tail_conditional', 'tail_empty', 'tail_only_null'}
                for name, body in zip(names, bodies):
                    assert ('c2tc_missing_return' in body) == (model == 'refcount' and name in missing), (target, name)
                assert all(('__c2tc_return' in body) == (model == 'refcount')
                           for body in bodies[3:5]), target
                assert ('__c2tc_return' in bodies[9]) == (model == 'refcount'), target
                assert len(re.findall(r'\breturn\s+0\s*;', text)) == 1, target
            if name == 'loops':
                assert 'while' in text and 'do' in text and 'for' in text, target
                assert '__c2tc_condition' not in text and '__c2tc_first' not in text, target
                assert '__c2tc_break' not in text and 'while (0)' not in text, target
                assert re.search(r'for\s*\(\s*int\s+i\s*=', text), target
            if name == 'native_for_init':
                assert re.search(r'for\s*\(\s*Index\s+left\s*=', text), target
                assert re.search(r',\s*right\s*=', text), target
                assert re.search(r'for\s*\(\s*int\s+checked\s*=', text), target
                for local in ('index', 'scale', 'ready', 'unused', 'phase', 'next'):
                    assert re.search(r'\b' + local + r'\s*;', text), target
                assert re.search(r'for\s*\(\s*int\s+defaulted\s*;', text), target
                assert re.search(r'for\s*\(\s*volatile int observed\s*;\s*;', text), target
                assert 'safe_swap(' not in text and 'safe_swap<' not in text, target
            if name == 'native_getrandom':
                assert ('refcount_getrandom(' in text) == (model == 'refcount'), target
            if name in ('native_cstring', 'libfnptr_memory'):
                if model == 'unsafe':
                    assert '#include "cstring/cstring.th"' not in text, target
                    removed = r'cstring_unsafe_f(?:1|2|3|4|5|7|8|9|10|11|15|16|17|18|21|24|27|28)\b'
                    assert not re.search(removed, text), target
                    assert '__c2tc_rule_function_strlen' not in text, target
                else:
                    assert text.count('#include "cstring/cstring.th"') == 1, target
                    assert re.search(r'\brefcount_(?:mem|str)\w*\b', text), target
            if name in ('libfnptr_memory', 'libfnptr_values'):
                functions = ('malloc', 'calloc', 'realloc', 'free') if name == 'libfnptr_memory' else ('qsort', 'bsearch')
                if model == 'unsafe':
                    assert '#include "cstdlib/cstdlib.th"' not in text, target
                    for function in functions:
                        assert re.search(r'\b' + function + r'\b', text), target
                        assert '__c2tc_rule_function_' + function not in text, target
                else:
                    assert text.count('#include "cstdlib/cstdlib.th"') == 1, target
                    if name == 'libfnptr_memory':
                        # malloc/calloc/realloc/free 由自动绑定直接接目标入口。
                        assert ('refcount_malloc' in text and
                                'refcount_free' in text), target
                    else:
                        assert 'refcount_qsort' in text and 'refcount_bsearch' in text, target
            if name == 'native_unistd':
                if model == 'unsafe':
                    assert '#include "unistd/unistd.th"' not in text, target
                    assert 'unistd_unsafe_f' not in text, target
                    for function in ('close', 'lseek', 'read', 'unlink', 'pipe', 'ftruncate', 'isatty', 'geteuid', 'gethostname', 'write', 'rmdir'):
                        assert re.search(r'\b' + function + r'\b', text), target
                        assert '__c2tc_rule_function_' + function not in text, target
                else:
                    assert text.count('#include "unistd/unistd.th"') == 1, target
                    assert 'refcount_close' in text, target
            if name == 'native_record_return' and model == 'refcount':
                names = ('local_copy', 'nested_copy', 'owned_copy', 'global_copy',
                         'checked_copy', 'indexed_copy', 'sum', 'scalar_call', 'select_copy',
                         'make_pair', 'forward_pair', 'choose_pair', 'comma_copy',
                         'assignment_copy', 'temporary_field', 'make_nested', 'nested_temporary')
                bodies = function_bodies(text, names)
                assert '__c2tc_return' not in bodies[1], target
                assert all('__c2tc_return' in bodies[i] for i in (0, 2, 4, 5)), target
                assert '__c2tc_condition' not in bodies[7], target
                assert all('__c2tc_return' not in body for body in bodies[8:]), target
                assert '__c2tc_condition' not in bodies[8] + bodies[11], target
                assert 'Option<' not in bodies[8] + ''.join(bodies[10:]), target
            if name == 'native_array_control' and model == 'refcount':
                names = ('plain', 'field', 'update', 'loops', 'stepped', 'bumped', 'checked_index', 'checked_base', 'global')
                starts = [re.search(r'\b' + name + r'(?:_\d+)?\s*\(', text).start() for name in names]
                starts.append(re.search(r'\bmain\s*\(', text[starts[-1]:]).start() + starts[-1])
                bodies = [text[a:b] for a, b in zip(starts, starts[1:])]
                assert all('__c2tc_condition' not in body for body in bodies[:6]), target
                assert all('__c2tc_condition' in body for body in bodies[6:]), target
                assert all('__c2tc_return' in body for body in bodies[1:3]), target
                assert 'c2tc_checked_array_index' not in text, target
            if name == 'native_field_control' and model == 'refcount':
                names = ('choose', 'with_guard', 'owned_return', 'checked_return', 'indexed', 'loops')
                bodies = function_bodies(text, names)
                assert '__c2tc_condition' not in ''.join(bodies), target
                assert '__c2tc_return' not in bodies[0], target
                assert all('__c2tc_return' in body for body in bodies[2:5]), target
                assert 'Pair_x_read' in bodies[3], target
                assert all(loop in bodies[5] for loop in ('while', 'for', 'do')), target
            if name == 'native_field_reads' and model == 'refcount':
                assert all('c2tc_clone' not in body
                           for body in function_bodies(text, ('plain_read', 'nested_read'))), target
                # 两个拥有型临时父对象仍须持有到字段复制结束。
                assert len(re.findall(r'\b__c2tc_parent\s*=', text)) == 2, target
            if name == 'matrix_field_values' and model == 'refcount':
                assert '().clone()' not in text, target
                names = ('sum', 'updates', 'same_index', 'owner_fields', 'deep')
                bodies = function_bodies(text, names)
                assert not re.search(r'\bget_mut\s*\(', bodies[0]), target
                assert all(re.search(r'\bget_mut\s*\(', bodies[i]) for i in (1, 4)), target
                assert 'c2tc_clone' not in bodies[0] + bodies[4], target
            if name == 'array_read_fields' and model == 'refcount':
                names = ('sum', 'nested', 'field_array', 'updates', 'index_update', 'copied', 'copied_pair')
                starts = [re.search(r'\b' + name + r'(?:_\d+)?\s*\(', text).start() for name in names]
                starts.append(re.search(r'\bmain\s*\(', text[starts[-1]:]).start() + starts[-1])
                bodies = [text[a:b] for a, b in zip(starts, starts[1:])]
                assert all('.get_mut(' not in body and body.count('.get(') >= 2 for body in bodies[:3]), target
                assert '.get_mut(' in bodies[3], target
                assert '.get_mut(' in bodies[4] and '.get(' in bodies[4], target
                assert 'c2tc_clone(' in bodies[5] and '.get(' in bodies[5], target
                assert 'c2tc_clone' not in bodies[6] and '.get(' in bodies[6], target
            if name == 'native_record_arrays' and model == 'refcount':
                assert re.search(r'\bPair\s+values\s*\[\s*3\s*\]', text), target
                assert re.search(r'\bPair\s+defaults\s*\[\s*3\s*\]', text), target
                assert re.search(r'Nested\s+nested\s*\[\s*2\s*\]', text), target
                assert re.search(r'FixedArray<\s*Owner\s*>\s+owners\s*=', text), target
                names = ('jump', 'scalar_jump', 'string_jump', 'partial_jump',
                         'initialized_jump', 'matrix_jump', 'guarded_jump')
                bodies = function_bodies(text, names)
                assert all('goto ' in body and 'FixedArray' not in body for body in bodies[:5]), target
                assert 'FixedArray' in bodies[5], target
            if name == 'native_record_copy' and model == 'refcount':
                for record in ('Pair', 'Nested', 'PlainDefault', 'MappedDefault'):
                    assert re.search(r'(?m)^struct\s+' + record + r'\s*\{', text), target
                assert re.search(r'\bcopy\s*=\s*source\s*;', text), target
                assert re.search(r'\b_Owned\s+struct\s+OwnedDefault\b', text), target
            if name == 'main_args' and model == 'refcount':
                assert 'C2TCArgv' in text and '_Safe' in text
                assert re.search(r'\b_Safe\s+int\s+main\(', text), target
            if name == 'source_names':
                assert '__c2tc_type_' not in text, target
                for source_name in ('Ticket', 'Counter', 'Number', 'Mode',
                                    'C2TC_score', 'c2tc_score', 'rustls_score', 'c2tc_counter'):
                    assert re.search(rf'\b{source_name}\b', text), (target, source_name)
                assert re.search(r'\bAlias\b', text), target
                if model == 'refcount':
                    assert re.search(r'Value<\s*int\s*>\s+value\s*=', text), target
                assert not re.search(r'\b(?:C2TC_score|c2tc_score|rustls_score|c2tc_counter)_\b', text), target
            if name == 'field_pointer_write' and model == 'refcount':
                assert '__c2tc_Node_child_write(' in text, target
                assert 'F(Pointer, child, 0,' in text and 'F(Value, id,' in text, target
                assert '__c2tc_Node_fields_search' not in text, target
                assert '__c2tc_Node_child_field(' not in text, target
            if name == 'field_value_write' and model == 'refcount':
                for field in ('number', 'small', 'flag', 'fraction', 'phase', 'state', 'plain', 'hooks'):
                    writer = '__c2tc_Fields_' + field + '_write'
                    assert text.count(writer + '(') >= 2, (target, writer)
                assert 'c2tc_field_write_at<int>' in text, target
                assert re.search(r'c2tc_field_write_at\(base, \d+, __c2tc_Fields_state_get_mut<Fields>', text), target
            if name == 'field_null' and model == 'refcount':
                assert re.search(r'\b__c2tc_\w+_is_null(?:_value)?\(', text), target
                assert not re.search(r'c2tc_ptr_is_null_owned(?:<Ptr<[^>]+>>)?\(\s*__c2tc_\w+_read', text), target
            if args.suite == 'assertdecl':
                labels = (('global', 'macro', 'header', 'nested', 'record', 'offset')
                          if name == 'static_assert_values' else ('local', 'alignment', 'block', 'loop'))
                for label in labels:
                    assert f'{label} assertion payload' in text, (target, label)
                assert 'const _: ()' not in text and 'assert!(' not in text, target
                if name == 'static_assert_values':
                    assert 'braces {value}' in text and 'braces {{value}}' not in text, target
            target_result = compile_run(target, 0, argv)
            if name == 'native_long_double':
                run([target.with_suffix(''), 'precision'],
                    out / f'{name}-{model}.precision.log', expected=native_precision.returncode)
            if formatted:
                # stdout/stderr 的缓冲策略不同，分别核对，不能要求跨流时序一致。
                assert target_result.stdout == native_result.stdout, target
                assert target_result.stderr == native_result.stderr, target
                assert 'print!(' not in text and 'Box::' not in text, target
            results.append(f'{name}/{model}')

    def check_custom_rules():
        # --rules 必须影响原 Registry 实际取到的 IR，不能只接收选项。
        custom = out / 'custom-rules'
        shutil.copytree(args.rules, custom, dirs_exist_ok=True)
        ir_path = custom / 'cstring/ir_refcount.json'
        ir = json.loads(ir_path.read_text())
        ir['f9']['body'] = [{'text': '0'}]
        ir['f9'].pop('is_function_call', None)
        ir_path.write_text(json.dumps(ir))
        source = out / 'custom_rule.c'
        source.write_text('#include <string.h>\nint main(void) { '
                          'return strncmp("a", "b", 1) == 0; }\n')
        target, text = translate(source, 'refcount',
                                 'custom-rules', custom)
        compile_run(target, 1, [])
        results.append('custom-rules/refcount')

    def check_source_lines():
        def locations(target):
            text = target.read_text()
            assert '__c2tc_source_line' not in text, target
            filename, number = str(target), 1
            for i, line in enumerate(text.splitlines(), 1):
                directive = re.fullmatch(r'\s*#line (\d+)(?: ("(?:\\.|[^"\\])*"))?', line)
                if directive:
                    raw_number, raw_filename = directive.groups()
                    number = int(raw_number)
                    if raw_filename is not None:
                        filename = json.loads(raw_filename)
                    if filename == str(target):
                        assert number == i + 1, (target, line)
                    continue
                yield line, filename, number
                number += 1

        source = out / 'source_lines.c'
        source.write_text('int check(int *left, int *right) {\n'
                          '    return (*left += 1)\n'
                          '           + (*right += 2);\n'
                          '}\n')
        command = [*converter, '--file', source, '--rules', args.rules]
        target = out / 'source-lines-default.tc'
        run([*command, '--o', target], out / 'source-lines-default.log')
        assert '#line ' not in target.read_text(), target
        for mode in ('raw', 'pretty'):
            target = out / f'source-lines-{mode}.tc'
            mapped_command = [*command, '--o', target, '--source-lines']
            if mode == 'pretty':
                mapped_command.append('--pretty')
            run(mapped_command, out / f'source-lines-{mode}.log')
            mapped = [(filename, number) for line, filename, number in locations(target)
                      if 'C2TC_WITH_MUT(' in line]
            assert mapped == [(str(source), 2), (str(source), 3)], (target, mapped)
        source = out / 'source_lines_slot.c'
        source.write_text('int main(void) {\n'
                          '    int value = 2;\n'
                          '    int *p = &value;\n'
                          '    int **slot = &p;\n'
                          '    if (!slot) return 1;\n'
                          '    return (*p += 1) != 3;\n'
                          '}\n')
        target = out / 'source-lines-slot.tc'
        run([*converter, '--file', source, '--o', target, '--rules', args.rules,
             '--pretty', '--source-lines'], out / 'source-lines-slot.log')
        text = target.read_text()
        outer = next((filename, number) for line, filename, number in locations(target)
                     if 'C2TC_WITH_VALUE_PTR(' in line)
        assert outer == (str(source), 6), (target, outer)
        outer_begin = text.index('C2TC_WITH_VALUE_PTR(')
        inner_begin = text.index('C2TC_WITH_MUT(', outer_begin)
        assert '#line' not in text[outer_begin:inner_begin], target
        project = out / 'source-lines-project'
        project.mkdir(exist_ok=True)
        header = project / 'shared.h'
        header.write_text('int first(int *p);\n'
                          'int second(int *p);\n'
                          'static inline int header_read(int *p) { return *p; }\n')
        first, second = project / 'first.c', project / 'second.c'
        first.write_text('#include "shared.h"\n'
                         'int first(int *p) {\n'
                         '    return (*p += 1);\n'
                         '}\n')
        second.write_text('#include "shared.h"\n'
                          '#define STEP 2\n'
                          'int second(int *p) { return (*p += STEP); }\n'
                          '#define INDIRECT(p) *(p)\n'
                          'int macro_read(int *p) { return INDIRECT(p); }\n')
        commands = [dict(directory=str(project), file=str(source),
                         arguments=['cc', '-std=gnu11', '-c', str(source)])
                    for source in (first, second)]
        (project / 'compile_commands.json').write_text(json.dumps(commands))
        command = [*converter, '--dir', project, '--rules', args.rules,
                   '--pretty', '--source-lines']
        separated = out / 'source-lines-files'
        combined = out / 'source-lines-combined.tc'
        run([*command, '--out-dir', separated], out / 'source-lines-files.log')
        run([*command, '--o', combined], out / 'source-lines-combined.log')
        for target, expected in [
                (separated / 'first.tc', {str(first): [3]}),
                (separated / 'second.tc', {str(second): [3]}),
                (separated / 'shared.th', {}),
                (combined, {str(first): [3], str(second): [3]})]:
            mapped = {}
            for line, filename, number in locations(target):
                if 'C2TC_WITH_MUT(' in line:
                    mapped.setdefault(filename, []).append(number)
            assert mapped == expected, (target, mapped)

        source = out / 'source_lines_arguments.c'
        source.write_text('int *pick(int n, int *p) { (void)n; return p; }\n'
                          'int main(void) {\n'
                          '    int value = 1;\n'
                          '    int *bad = 0;\n'
                          '    return *pick(\n'
                          '        *bad, &value);\n'
                          '}\n')
        target = out / 'source-lines-arguments.tc'
        run([*converter, '--file', source, '--o', target, '--rules', args.rules,
             '--pretty', '--source-lines'], out / 'source-lines-arguments.log')
        assert any('(bad).read()' in line and filename == str(target)
                   for line, filename, _ in locations(target)), target

        source = out / 'source_lines_nested.c'
        source.write_text('struct Slot { int *value; };\n'
                          'int load(struct Slot *s) {\n'
                          '    return *\n'
                          '        s->value;\n'
                          '}\n')
        target = out / 'source-lines-nested.tc'
        run([*converter, '--file', source, '--o', target, '--rules', args.rules,
             '--pretty', '--source-lines'], out / 'source-lines-nested.log')
        mapped = [(filename, number) for line, filename, number in locations(target)
                  if 'c2tc_ptr_read_at_owned(' in line or '_value_read(' in line]
        assert mapped == [(str(source), 3), (str(source), 4)], (target, mapped)

        source = SECURITY_SOURCES['t01_uaf'].resolve()
        target = out / 'source-lines-t01.tc'
        run([*converter, '--file', source, '--o', target, '--rules', args.rules,
             '--pretty', '--source-lines'], out / 'source-lines-t01.log')
        assert 'c2tc_ptr_with_source_size(' in target.read_text(), target
        assert any('c2tc_ptr_read_at_owned(' in line and
                   filename == str(source) and number == 31
                   for line, filename, number in locations(target)), target
        results.append('source-lines/refcount')

    def check_rejected_input(name, suffix, body, message):
        source = out / f'{name}.{suffix}'
        source.write_text(body)
        target = out / f'{name}.tc'
        target.unlink(missing_ok=True)
        result = run([*converter, '--file', source, '--o', target,
                      '--rules', args.rules], out / f'{name}.log', expected=None)
        assert result.returncode != 0 and not target.exists(), 'conversion should fail'
        assert message.encode() in result.stdout, f'expected diagnostic: {message}'
        results.append(name)

    failures = []
    if args.suite == 'entry':
        def check(name, test, *test_args):
            try:
                test(*test_args)
            except (AssertionError, OSError, RuntimeError, ValueError, KeyError,
                    subprocess.TimeoutExpired) as error:
                failures.append(name)
                detail = str(error).partition('\n')[0] or 'assertion failed'
                print(f'FAIL  {name} ({detail})', flush=True)
            else:
                print(f'PASS  {name}', flush=True)

        for name, argv in cases:
            check(name, run_case, name, argv)
        check('custom-rules', check_custom_rules)
        check('source-lines', check_source_lines)
        rejected_inputs = [
            ('invalid-c', 'c', 'int main(void) { return ; broken }', 'error:'),
            ('deferred-cxx', 'cpp', 'int main() { return 0; }',
             '[C2TC-UNSUPPORTED] Input must be C source.'),
            ('volatile-pointer-qualification', 'c',
             'int main(void) { int x = 1; int *p = &x; volatile int *q = p; return *q; }',
             '[C2TC-UNSUPPORTED] Cannot add or remove volatile from the pointed-to type.'),
        ]
        for case in rejected_inputs:
            check(case[0], check_rejected_input, *case)
    else:
        for name, argv in cases:
            run_case(name, argv)

    negative_executables = 0
    extra_native_oracles = 0
    extra_target_executables = 0
    if args.suite == 'entry' and 'refcount' in models and 'variable_arrays' not in failures:
        for size, kind, message in [(1, 'zero', b'bound must be positive'),
                                    (2, 'negative', b'bound must be positive'),
                                    (3, 'overflow', b'bound overflow')]:
            result = run([out / 'variable_arrays-refcount', *(['x'] * size)],
                         out / f'variable_arrays-{kind}.run.log', expected=-6)
            assert message in result.stdout
            negative_executables += 1
            results.append(f'variable_arrays/{kind}/refcount/error')
    if args.suite == 'fnptr':
        sources = [FIXTURES / f'fnptr_api_{part}.c' for part in ('main', 'provider')]
        native = out / 'fnptr-api-native'
        run(['cc', '-O0', *sources, '-lm', '-o', native], out / 'fnptr-api-native.build.log')
        run([native], out / 'fnptr-api-native.run.log')
        extra_native_oracles += 1
        for model in models:
            compile_shared_case(sources, model, 'fnptr-api')
            extra_target_executables += 1
            results.append(f'fnptr-api/{model}')
    if 'unsafe' in models:
        if args.suite == 'scalar':
            source = FIXTURES / 'native_long_double.c'
            helper = FIXTURES / 'native_long_double_helper.c'
            native = out / 'long-double-abi-native'
            run(['cc', '-O0', '-DC2TC_TEST_NATIVE_ABI', source, helper, '-o', native],
                out / 'long-double-abi-native.build.log')
            run([native], out / 'long-double-abi-native.run.log')
            helper_object = out / 'long-double-helper.o'
            run(['cc', '-O0', '-c', helper, '-o', helper_object], out / 'long-double-helper.build.log')
            target, _ = translate(source, 'unsafe', 'long-double-abi',
                                  extra_cflags=['-DC2TC_TEST_NATIVE_ABI'])
            compile_run(target, 0, [], extra_sources=[helper_object])
            extra_native_oracles += 1
            extra_target_executables += 1
            results.append('long-double-abi/unsafe')
    if args.suite == 'pointer':
        for name, diagnostic in [('pointer_deref_uaf', 'whose lifetime has ended'),
                                 ('pointer_deref_null', 'null pointer')]:
            target, _ = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, -6, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')
    if args.suite == 'signalalias':
        # In strict C, usleep needs the source's _XOPEN_SOURCE on the final --dir parse.
        compile_shared_case([FIXTURES / 'signal_registration.c'], 'refcount',
                            'signal-registration', standard='c99')
        extra_target_executables += 1
        results.append('signal-registration/refcount')
        target, _ = translate(FIXTURES / 'signal_alias_null.c', 'refcount',
                              'signal-alias-null')
        diagnostic = 'Cannot call a null function pointer.'
        compile_run(target, -6, [], diagnostic)
        negative_executables += 1
        results.append('signal-alias-null/refcount/error')
        # 同时确认 unsafe 模式保留原生 struct sigaction 标签。
        if 'unsafe' in models:
            target, _ = translate(FIXTURES / 'native_system_tags.c', 'unsafe', 'native-system-tags')
            compile_run(target, 0, [])
            extra_target_executables += 1
            results.append('native-system-tags/unsafe')
    if args.suite == 'upstream-goto':
        cases = ['goto_transfers', 'goto_heap_owner', 'native_goto']
        cases.append('nested_case_resume')
        for name in cases:
            source = FIXTURES / f'{name}.c'
            native = out / f'{name}-native'
            run(['cc', '-O0', source, '-o', native],
                out / f'{name}-native.build.log')
            run([native], out / f'{name}-native.run.log')
            extra_native_oracles += 1
            for model in models:
                target, text = translate(source, model, name)
                assert 'goto_block!' not in text and 'goto!(' not in text, target
                if name == 'native_goto' and model == 'refcount':
                    assert not re.search(r'\bgoto\s+fail\s*;', text), target
                compile_run(target, 0, [])
                extra_target_executables += 1
                results.append(f'{name}/{model}')
        for mode in range(3):
            name = f'goto-stack-{mode}'
            target, _ = translate(FIXTURES / 'goto_stack_dangling.c', 'refcount',
                                  name, extra_cflags=[f'-DGOTO_MODE={mode}'])
            compile_run(target, -6, [], 'whose lifetime has ended')
            negative_executables += 1
            results.append(f'{name}/refcount/error')
        for mode, name, diagnostic in (
                (1, 'leak', 'C allocation owner destroyed without free: 4 byte(s)'),
                (2, 'uaf', 'whose lifetime has ended'),
                (3, 'double-free', 'Cannot free ')):
            target, _ = translate(FIXTURES / 'goto_heap_owner.c', 'refcount',
                                  f'goto-heap-{name}',
                                  extra_cflags=[f'-DGOTO_ERROR={mode}'])
            compile_run(target, -6, [], diagnostic)
            negative_executables += 1
            results.append(f'goto-heap-{name}/refcount/error')
    if args.suite == 'security':
        # 原 T01 自带控制宏，只禁止悬垂读取；业务记录、别名和释放流程保持原文。
        source = SECURITY_SOURCES['t01_uaf']
        flag = '-DKCLAB_T01_SKIP_DANGLING_READ'
        native = out / 't01-control-native'
        run(['cc', '-O0', flag, source, '-o', native], out / 't01-control-native.build.log')
        run([native], out / 't01-control-native.run.log')
        extra_native_oracles += 1
        for model in models:
            target, _ = translate(source, model, 't01-control', extra_cflags=(flag,))
            compile_run(target, 0, [])
            extra_target_executables += 1
            results.append(f't01-control/{model}')
        for name, argv, diagnostic in [
            ('t01_uaf', [], 'whose lifetime has ended'),
            ('l01_error_path', ['leak'], 'C allocation owner destroyed without free: 256 byte(s)'),
            ('l02_stack_record', ['leak'], 'C allocation owner destroyed without free: 32 byte(s)'),
        ]:
            target, _ = translate(SECURITY_SOURCES[name], 'refcount', name + '-error')
            compile_run(target, -6, argv, diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')
        # 原堆 L02 要求记录的 ByteRepr 能保存和恢复指针字段。
        source = SECURITY_SOURCES['l02_heap_record']
        native = out / 'l02-heap-native'
        run(['cc', '-O0', source, '-o', native], out / 'l02-heap-native.build.log')
        run([native], out / 'l02-heap-native.run.log')
        run([native, 'leak'], out / 'l02-heap-native-leak.run.log')
        extra_native_oracles += 1
        if 'unsafe' in models:
            target, _ = translate(source, 'unsafe', 'l02-heap')
            compile_run(target, 0, [])
            run([target.with_suffix(''), 'leak'], out / 'l02-heap-unsafe-leak.run.log')
            extra_target_executables += 1
            results.append('l02-heap/unsafe/normal-and-leak')
        target, _ = translate(source, 'refcount', 'l02-heap')
        compile_run(target, 0, [])
        diagnostic = 'C allocation owner destroyed without free: 32 byte(s)'
        extra_target_executables += 1
        negative_executables += 1
        results.extend(('l02-heap/refcount/normal', 'l02-heap/refcount/leak'))
        result = run([target.with_suffix(''), 'leak'], out / 'l02-heap-refcount-leak.run.log', -6)
        assert diagnostic.encode() in result.stdout, target
    if args.suite == 'upstream-multi':
        # 原版多单元测试沿用 --dir 合并路径，输入和头文件均直接复用。
        for name in ('extern_functions', 'header_function', 'static_name_collision',
                     'opaque_forward_decl', 'cross_tu_anon_enum_collision',
                     'cross_tu_tag_collision', 'block_extern', 'macro_repeat', 'quoted_system',
                     'include_paths', 'shared_record'):
            project_sources = FIXTURES / 'multi-file' / name
            sources = [project_sources / f'{part}.c' for part in ('a', 'b')]
            native = out / f'{name}-native'
            extra = [f'-I{project_sources / "private"}'] if name == 'include_paths' else []
            run(['cc', '-std=gnu11', '-O0', *extra, *sources, '-o', native],
                out / f'{name}-native.build.log')
            native_result = run([native], out / f'{name}-native.run.log')
            extra_native_oracles += 1
            database = out / f'{name}-database'
            database.mkdir(exist_ok=True)
            commands = [{'directory': str(project_sources), 'file': str(source),
                         'arguments': ['cc', '-std=gnu11', f'-I{project_sources}',
                                       '-c', str(source)]} for source in sources]
            if extra:
                commands[1]['arguments'][3:3] = ['-I', 'private']
                commands[1]['arguments'][-1] = sources[1].name
            if name == 'shared_record':
                commands[1]['arguments'][2:2] = ['-fPIC', '-Wall', '-Wextra', '-Wpedantic']
            (database / 'compile_commands.json').write_text(json.dumps(commands))
            for model in models:
                target = out / f'{name}-{model}.tc'
                command = [*converter, '--dir', database, '--model', model, '--o', target, '--rules', args.rules]
                run(command,
                    out / f'{name}-{model}.translate.log')
                text = target.read_text()
                assert 'extern crate' not in text and 'pub fn' not in text, target
                result = compile_run(target, 0, [])
                assert result.stdout == native_result.stdout, target
                extra_target_executables += 1
                results.append(f'{name}/{model}')
            if name in ('header_function', 'static_name_collision', 'opaque_forward_decl',
                        'block_extern', 'macro_repeat', 'quoted_system', 'include_paths',
                        'shared_record'):
                files = out / f'{name}-files'
                run([*converter, '--dir', database, '--out-dir', files, '--rules', args.rules],
                    out / f'{name}-files.translate.log')
                if name == 'opaque_forward_decl':
                    assert {path.name for path in files.glob('*.t[hc]')} == {'a.tc', 'b.tc', 'header.th'}
                    assert '#include "header.th"' in (files / 'b.tc').read_text()
                result = compile_run(files / 'a.tc', 0, [], extra_sources=[files / 'b.tc'])
                assert result.stdout == native_result.stdout
                extra_target_executables += 1
                results.append(f'{name}/separate-files')
            if name == 'include_paths':
                shadow = database / 'shadow'
                shadow.mkdir(exist_ok=True)
                (shadow / 'stdio.h').write_text('int puts(const char *);\n')
                commands[1]['arguments'][3:3] = ['-I', str(shadow)]
                (database / 'compile_commands.json').write_text(json.dumps(commands))
                rejected = run([*converter, '--dir', database, '--out-dir', files,
                                '--rules', args.rules],
                               out / 'include-shadow.translate.log', 1)
                assert b'[C2TC-UNSUPPORTED] shared -I paths change header lookup' in rejected.stdout
                results.append(f'{name}/shadowed-header')
        project = Path(tempfile.mkdtemp(prefix='all-files-source-', dir=out))
        include = project / 'include'
        source = project / 'src'
        database = project / 'build'
        for directory in (include, source, database):
            directory.mkdir(parents=True, exist_ok=True)
        (include / 'api.h').write_text(
            '#pragma once\nint seed(void);\nint read_sample(void);\n')
        (include / 'extra.h').write_text(
            '#pragma once\n#include "api.h"\n'
            'static inline int extra(void) { return read_sample(); }\n')
        (source / 'a.c').write_text(
            '#include "api.h"\nint seed(void) { return 3; }\n'
            'int main(void) { return read_sample() != 3; }\n')
        (source / 'b.c').write_text(
            '#include "api.h"\nint read_sample(void) { return seed(); }\n')
        (database / 'not-source.h').write_text('#error build directory should be skipped\n')
        commands = [
            {'directory': str(project), 'file': str(unit),
             'arguments': ['cc', '-std=gnu11', '-I', 'include', '-c', str(unit)]}
            for unit in (source / 'a.c', source / 'b.c')
        ]
        database_file = database / 'compile_commands.json'
        database_file.write_text(json.dumps(commands))
        files = project / 'translated'
        convert = [*converter, '--dir', str(database) + '/', '--out-dir', str(files) + '/',
                   '--all-files', str(project) + '/', '--rules', args.rules]
        files.mkdir(exist_ok=True)
        (files / 'not-source.h').write_text('#error output directory should be skipped\n')
        result = run(convert, out / 'all-files.translate.log')
        expected_files = {'src/a.tc', 'src/b.tc', 'include/api.th', 'include/extra.th'}
        assert {path.relative_to(files).as_posix() for path in files.rglob('*.t[hc]')} == expected_files
        assert b'4 translated, 0 failed' in result.stdout
        assert '#include "api.th"' in (files / 'include/extra.th').read_text()
        compile_run(files / 'src/a.tc', 0, [], extra_sources=[files / 'src/b.tc'])
        extra_target_executables += 1
        results.append('all-files/complete')
        (files / 'not-source.h').unlink()

        (include / 'cpp.h').write_text('#include <fstream>\n')
        (source / 'unconfigured.c').write_text('int unconfigured(void) { return 0; }\n')
        broken = source / 'z_broken.c'
        broken.write_text('#error deliberately broken C source\n')
        commands.append({'directory': str(project), 'file': str(broken),
                         'arguments': ['cc', '-std=gnu11', '-I', 'include', '-c', str(broken)]})
        database_file.write_text(json.dumps(commands))
        # Use a clean directory to check that current successes are written.
        partial = project / 'partial'
        source_cmd = [*converter, '--dir', database, '--out-dir', partial,
                      '--all-files', project, '--rules', args.rules]
        result = run(source_cmd, out / 'all-files-partial.translate.log', 1)
        assert {path.relative_to(partial).as_posix() for path in partial.rglob('*.t[hc]')} == expected_files
        for failure in ('cpp.h', 'unconfigured.c', 'z_broken.c'):
            assert failure.encode() in result.stdout
        assert b"no compile command" in result.stdout
        assert b"4 translated, 3 failed" in result.stdout
        results.append('all-files/partial')

        # A probe-only umbrella header must not own the pointer codec needed
        # in each executable. A caller's local name must not change pick().
        project = Path(tempfile.mkdtemp(prefix='shared-headers-', dir=out))
        (project / 'data.h').write_text(
            '#pragma once\nstruct Data { int *p; };\n')
        (project / 'api.h').write_text(
            '#pragma once\n#include <string.h>\n'
            'struct Box { struct Data *data; };\n'
            'int optional(int *p);\n'
            'static int inc(int x) { return x + 1; }\n'
            'static int (*pick(void))(int) { return inc; }\n'
            'static int check(void) { int n = 4; struct Data d = {&n};\n'
            '    struct Box a = {&d}, b = {0}; memcpy(&b, &a, sizeof b);\n'
            '    return *b.data->p; }\n')
        includes = '#include "data.h"\n#include "api.h"\n'
        (project / 'umbrella.h').write_text(includes)
        (project / 'a.c').write_text(
            includes + 'int optional(int *p) { return *p; }\n'
            'int argument(int x) { return optional(&x); }\n'
            'int main(void) { return pick()(argument(3)) != check(); }\n')
        (project / 'b.c').write_text(
            includes + 'int argument(void) { return 3; }\n'
            'int main(void) { int (*selected)(int) = pick();\n'
            '    return selected(argument()) != check(); }\n')
        commands = [{'directory': str(project), 'file': unit,
                     'arguments': ['cc', '-std=gnu11', '-c', unit]}
                    for unit in ('a.c', 'b.c')]
        (project / 'compile_commands.json').write_text(json.dumps(commands))
        files = project / 'translated'
        run([*converter, '--dir', project, '--out-dir', files,
             '--all-files', project, '--rules', args.rules],
            out / 'shared-headers.translate.log')
        assert {p.name for p in files.glob('*.tc')} == {'a.tc', 'b.tc'}
        assert (files / 'umbrella.th').is_file()
        for unit in ('a.tc', 'b.tc'):
            compile_run(files / unit, 0, [])
            extra_target_executables += 1
        results.append('all-files/shared-headers')

        projects = {
            'private_pointer_byte_repr': ('client', 'owner'),
            'header_prototype_variants': ('a', 'b', 'c'),
        }
        for name, units in projects.items():
            project = FIXTURES / 'multi-file' / name
            sources = [project / f'{unit}.c' for unit in units]
            database = out / f'{name}-database'
            database.mkdir(exist_ok=True)
            commands = [{'directory': str(project), 'file': str(source),
                         'arguments': ['cc', '-std=gnu11', '-c', str(source)]}
                        for source in sources]
            (database / 'compile_commands.json').write_text(json.dumps(commands))
            native = out / f'{name}-native'
            run(['cc', '-std=gnu11', '-O0', *sources, '-o', native],
                out / f'{name}-native.build.log')
            native_result = run([native], out / f'{name}-native.run.log')
            extra_native_oracles += 1
            files = out / f'{name}-files'
            convert = [*converter, '--dir', database, '--out-dir', files, '--rules', args.rules]
            run(convert, out / f'{name}.translate.log')
            result = compile_run(files / f'{units[0]}.tc', 0, [],
                                 extra_sources=[files / f'{unit}.tc' for unit in units[1:]])
            assert result.stdout == native_result.stdout
            extra_target_executables += 1
            results.append(f'{name}/separate-files')
            if name == 'header_prototype_variants':
                assert 'visibility("default")' in (files / 'api.th').read_text()
                commands[1]['arguments'].insert(2, '-DWITH_HIDDEN_VISIBILITY')
                (database / 'compile_commands.json').write_text(json.dumps(commands))
                result = run(convert, out / f'{name}-visibility.translate.log', 1)
                assert b'header has different translated contents across inputs' in result.stdout
                commands[1]['arguments'][2] = '-DDIFFERENT_LAYOUT'
                (database / 'compile_commands.json').write_text(json.dumps(commands))
                result = run(convert, out / f'{name}-incompatible.translate.log', 1)
                assert b"incompatible definitions of 'struct_tag_Box' across inputs" in result.stdout
    if args.suite == 'upstream-union':
        # 保留上游限制标记；新引擎已有对象来源时按真实行为验收。
        for name in ('union_pointer_pun_address', 'union_pointer_pun_writethrough',
                     'union_tagged_many_arms', 'union_tagged_simple',
                     'union_tagged_struct_arms', 'union_void_ptr_sized_deref'):
            source = FIXTURES / f'{name}.c'
            assert source.read_text().splitlines()[0] == '// panic: refcount', source
            native = out / f'{name}-native'
            run(['cc', '-O0', source, '-o', native], out / f'{name}-native.build.log')
            run([native], out / f'{name}-native.run.log')
            extra_native_oracles += 1
            if 'unsafe' in models:
                target, _ = translate(source, 'unsafe', name)
                compile_run(target, 0, [])
                extra_target_executables += 1
                results.append(f'{name}/unsafe')
            target, _ = translate(source, 'refcount', name)
            compile_run(target, 0, [])
            extra_target_executables += 1
            results.append(f'{name}/refcount')
    if args.suite == 'control':
        for model in models:
            target, text = translate(FIXTURES / 'function_return_tail.c', model,
                                     'function_return_tail_implicit',
                                     extra_cflags=('-DC2TC_IMPLICIT_MAIN',))
            assert len(re.findall(r'\breturn\s+0\s*;', text)) == 1, target
            compile_run(target, 0, [])
            extra_target_executables += 1
            results.append(f'function_return_tail/implicit/{model}')
            target, _ = translate(FIXTURES / 'function_return_tail.c', model,
                                  'function_return_tail_missing',
                                  extra_cflags=('-DC2TC_RETURN_FALLTHROUGH',))
            compile_run(target, -6, [], 'A non-void function reached its end without returning a value.')
            negative_executables += 1
            results.append(f'function_return_tail/missing/{model}')
        target, _ = translate(FIXTURES / 'native_for_dangling.c', 'refcount', 'native_for_dangling')
        compile_run(target, -6, [], 'whose lifetime has ended')
        negative_executables += 1
        results.append('native_for_dangling/refcount/abort')
    if args.suite in ('pointer', 'typedefs'):
        target, text = translate(FIXTURES / 'stack_dangling.c', 'refcount', 'stack_dangling')
        compile_run(target, -6, [], 'whose lifetime has ended')
        negative_executables = 1
        results.append('stack_dangling/refcount/abort')

    if args.suite == 'flexible':
        for name, expected, diagnostic in [('flexible_uaf', -6, 'whose lifetime has ended'),
                                          ('flexible_oob', -6, 'Read is out of bounds'),
                                          ('flexible_leak', -6, 'C allocation owner destroyed without free'),
                                          ('flexible_empty', 1, 'Index out of bound')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, expected, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'compound':
        for name, expected, diagnostic in [('compound_dangling', -6, 'whose lifetime has ended'),
                                          ('compound_block_end', -6, 'whose lifetime has ended'),
                                          ('compound_control_end', -6, 'whose lifetime has ended'),
                                          ('compound_statement_end', -6, 'whose lifetime has ended'),
                                          ('compound_oob', 1, 'Index out of bound')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, expected, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'types':
        # 外部 C ABI：目标关键字别名，以及没有任何规则的第三方接口。
        if 'unsafe' in models:
            for name, helper_name in [('target_keyword_abi', 'target_keyword_native'),
                                      ('native_external_api', 'native_external_api_native')]:
                source, helper = [FIXTURES / f'{part}.c' for part in (name, helper_name)]
                native = out / f'{name}-native'
                run(['cc', '-O0', source, helper, '-o', native], out / f'{name}-native.build.log')
                run([native], out / f'{name}-native.run.log')
                extra_native_oracles += 1
                target, text = translate(source, 'unsafe', name)
                assert '__c2tc_rule_function_native_api_' not in text, target
                compile_run(target, 0, [], extra_sources=[helper])
                extra_target_executables += 1
                results.append(f'{name}/unsafe')
        # 前置私有声明使两个单元的名称分配历史不同；匿名类型仍须保持同一身份。
        shared_sources = [FIXTURES / f'anonymous_shared_{part}.c' for part in ('main', 'helper')]
        native = out / 'anonymous-shared-native'
        run(['cc', '-O0', *shared_sources, '-o', native], out / 'anonymous-shared-native.build.log')
        run([native], out / 'anonymous-shared-native.run.log')
        extra_native_oracles += 1
        project = out / 'anonymous-shared-project'
        project.mkdir(exist_ok=True)
        (project / 'compile_commands.json').write_text(json.dumps([
            dict(directory=str(FIXTURES), file=str(source),
                 arguments=['cc', '-std=gnu11', '-c', str(source)])
            for source in shared_sources]))
        for model in models:
            target = out / f'anonymous-shared-{model}.tc'
            run([*converter, '--dir', project, '--model', model, '--rules', args.rules,
                 '--o', target], out / f'anonymous-shared-{model}.translate.log')
            compile_run(target, 0, [])
            extra_target_executables += 1
            results.append(f'anonymous-shared/{model}')
        for name, diagnostic in [('local_record_dangling', 'whose lifetime has ended'),
                                 ('local_record_uaf', 'whose lifetime has ended'),
                                 ('local_record_oob', 'Read is out of bounds')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, -6, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'global':
        shared_sources = [FIXTURES / f'global_shared_{part}.c' for part in ('main', 'helper')]
        native = out / 'global-shared-native'
        run(['cc', '-O0', *shared_sources, '-o', native], out / 'global-shared-native.build.log')
        run([native], out / 'global-shared-native.run.log')
        extra_native_oracles += 1
        for model in models:
            compile_shared_case(shared_sources, model, 'global-shared')
            extra_target_executables += 1
            results.append(f'global-shared/{model}')
        # 两个单元合并时，后一个单元独有的数组形状也须先声明。
        if 'refcount' in models:
            project = out / 'global-shared-database'
            target = out / 'global-merged-refcount.tc'
            run([*converter, '--dir', project, '--model', 'refcount', '--o', target, '--rules', args.rules],
                out / 'global-merged-refcount.translate.log')
            compile_run(target, 0, [])
            extra_target_executables += 1
            results.append('global-merged/refcount')
        for name, diagnostic in [('global_heap_uaf', 'whose lifetime has ended'),
                                 ('global_heap_leak', 'C allocation owner destroyed without free: 8 byte(s)'),
                                 ('global_heap_double_free', 'Cannot free '),
                                 ('global_value_oob', 'Index out of bound')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, 1 if name == 'global_value_oob' else -6, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'nestedarray':
        # 同形状的跨单元 void* 往返必须走原别名，指针元素不要求 ByteRepr。
        shared_sources = [FIXTURES / f'nested_array_shared_{part}.c' for part in ('main', 'helper')]
        native = out / 'nested-array-shared-native'
        run(['cc', '-O0', *shared_sources, '-o', native], out / 'nested-array-shared-native.build.log')
        native_result = run([native], out / 'nested-array-shared-native.run.log')
        extra_native_oracles += 1
        for model in models:
            result = compile_shared_case(shared_sources, model, 'nested-array-shared')
            assert result.stdout == native_result.stdout, shared_sources
            extra_target_executables += 1
            results.append(f'nested-array-shared/{model}')
        for name, expected, diagnostic in [
                ('nested_array_dangling', -6, 'whose lifetime has ended'),
                ('nested_array_oob', 1, 'Index out of bound'),
                ('nested_array_inner_oob', 1, 'Index out of bound'),
                ('nested_array_heap_uaf', -6, 'whose lifetime has ended'),
                ('nested_array_heap_oob', -6, 'Read is out of bounds')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, expected, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'array':
        # 源 C 的越界 UB 不运行；受检目标由原生 Slice 拒绝。
        for name in ('array_oob', 'array_control_oob', 'array_negative'):
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            assert 'c2tc_checked_array_index' not in text, target
            compile_run(target, 1, [], 'Index out of bound')
            negative_executables += 1
            results.append(f'{name}/refcount/error')
        for name, expected, diagnostic in [('array_dangling', -6, 'whose lifetime has ended'),
                                           ('array_pointer_inc_uaf', -6, 'whose lifetime has ended'),
                                           ('array_pointer_update_oob', 1, 'Index out of bound: len is 2 but index is 2'),
                                           ('array_pointer_oob', 1, 'Index out of bound: len is 2 but index is 2')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, expected, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'literal':
        project = out / 'source-context'
        project.mkdir(exist_ok=True)
        (project / 'context.h').write_text(
            'static const char *header_context(void) { return __FILE__; }\n')
        source = project / 'main.c'
        source.write_text('#include <stdio.h>\n#include "context.h"\nint main(void) { '
                          'printf("%s\\n%s\\n", __FILE__, header_context()); return 0; }\n')
        # Use Clang in C mode. GCC and Clang spell quoted relative
        # includes differently in __FILE__.
        native_cc = args.clang.resolve()
        for relative in (False, True):
            name = 'context-relative' if relative else 'context-absolute'
            spelling = source.name if relative else str(source)
            database = project / name
            database.mkdir(exist_ok=True)
            (database / 'compile_commands.json').write_text(json.dumps([
                dict(directory=str(project), file=spelling,
                     arguments=[str(native_cc), '-x', 'c', '-c', spelling])]))
            native = out / f'{name}-native'
            run([native_cc, '-x', 'c', spelling, '-o', native],
                out / f'{name}-native.build.log', cwd=project)
            oracle = run([native], out / f'{name}-native.run.log')
            target = out / f'{name}-refcount.tc'
            run([*converter, '--model', 'refcount',
                 '--rules', args.rules.resolve(), '--dir', database, '--o', target],
                out / f'{name}.translate.log')
            actual = compile_run(target, 0, [])
            assert actual.stdout == oracle.stdout, (name, actual.stdout, oracle.stdout)
            extra_native_oracles += 1
            extra_target_executables += 1
            results.append(f'{name}/refcount')
        for name, diagnostic in [('literal_oob', 'Index out of bound: len is 3 but index is 3'),
                                 ('literal_empty_oob', 'Index out of bound: len is 1 but index is 1')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, 1, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'cast':
        for name, native_expected in [('pointer_to_integer', 1), ('integer_to_pointer', 0),
                                      ('void_to_integer', 1), ('integer_to_void', 0)]:
            source = FIXTURES / f'{name}.c'
            native = out / f'{name}-native'
            run(['cc', '-O0', source, '-o', native], out / f'{name}-native.build.log')
            run([native], out / f'{name}-native.run.log', native_expected)
            extra_native_oracles += 1
            for model in models:
                target, text = translate(source, model, name)
                compile_run(target, native_expected, [])
                extra_target_executables += 1
                results.append(f'{name}/{model}')
        # 悬空/越界只运行受检目标。
        for name, diagnostic in [('void_dangling', 'whose lifetime has ended'),
                                 ('cast_oob', 'Read is out of bounds')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, -6, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'alloc':
        # L01 直接复用原 C 输入，同一业务函数的正常路径已在上方两模型运行。
        # UAF 用例是无需记录生成的堆别名流程，不冒充完整 T01 结构体程序。
        for name, argv, diagnostic in [
            ('l01_error_path', ['leak'], 'C allocation owner destroyed without free: 256 byte(s)'),
            ('heap_uaf', [], 'whose lifetime has ended'),
            ('any_local_uaf', [], 'whose lifetime has ended'),
            ('heap_double_free', [], 'Cannot free '),
            ('heap_interior_free', [], 'nonzero allocation offset'),
            ('heap_stack_free', [], 'does not identify a heap allocation'),
            ('heap_oob', [], 'Read is out of bounds'),
            ('realloc_dangling', [], 'whose lifetime has ended'),
            ('heap_zero_leak', [], 'C allocation owner destroyed without free: 0 byte(s)'),
            ('heap_discard_leak', [], 'C allocation owner destroyed without free: 8 byte(s)'),
        ]:
            source = SECURITY_SOURCES.get(name, FIXTURES / f'{name}.c')
            target, text = translate(source, 'refcount', f'{name}-error')
            compile_run(target, -6, argv, diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

        # C 别名允许不同拼写，但真正错误的返回类型元数据仍须由目标类型系统拒绝。
        custom = out / 'bad-return-rules'
        shutil.copytree(args.rules, custom, dirs_exist_ok=True)
        ir_path = custom / 'cstring/ir_refcount.json'
        ir = json.loads(ir_path.read_text())
        ir['f15']['return_type']['type'] = 'Ptr<unsigned char>'
        ir_path.write_text(json.dumps(ir))
        source = out / 'bad-rule-return.c'
        source.write_text('#include <string.h>\nchar *copy(const char *text) { return strdup(text); }\n')
        target, _ = translate(source, 'refcount', 'bad-rule-return', custom)
        result = run([args.clang, *flags, '-fsyntax-only', target],
                     out / 'bad-rule-return.build.log', 1)
        assert b'rule pointer return type differs from source' in result.stdout, target
        results.append('bad-rule-return/refcount/compile-rejected')

    if args.suite == 'libfnptr':
        # 普通 char 的 strdup 分配继续受 HeapOwner 和失效检查保护。
        target = out / 'native_char-refcount.tc'
        for argv, diagnostic in [(['l'], 'C allocation owner destroyed without free: 3 byte(s)'),
                                 (['u'], 'whose lifetime has ended')]:
            compile_run(target, -6, argv, diagnostic)
            negative_executables += 1
            results.append(f'native-char/{argv[0]}/refcount/error')
        # 同一外部函数在两个源文件中分别取址，跨单元比较和原型恢复也保持身份。
        shared_sources = [FIXTURES / f'libfnptr_shared_{part}.c' for part in ('main', 'helper')]
        native = out / 'libfnptr-shared-native'
        run(['cc', '-O0', *shared_sources, '-lm', '-o', native],
            out / 'libfnptr-shared-native.build.log')
        run([native], out / 'libfnptr-shared-native.run.log')
        extra_native_oracles += 1
        for model in models:
            compile_shared_case(shared_sources, model, 'libfnptr-shared')
            extra_target_executables += 1
            results.append(f'libfnptr-shared/{model}')
        database = out / 'shared-database'
        database.mkdir(exist_ok=True)
        (database / 'compile_commands.json').write_text(json.dumps([
            {'directory': str(ROOT), 'file': str(source),
             'arguments': ['cc', '-c', str(source), '-o', str(database / f'{source.stem}.o')]}
            for source in shared_sources]))
        for model in models:
            target = out / f'libfnptr-merged-{model}.tc'
            run([*converter, '--dir', database, '--model', model, '--o', target, '--rules', args.rules],
                out / f'libfnptr-merged-{model}.translate.log')
            compile_run(target, 0, [])
            extra_target_executables += 1
            results.append(f'libfnptr-merged/{model}')
        # 修改同一 params/body IR，取址包装也必须服从 --rules，而非按名称绑定。
        custom = out / 'custom-rules'
        shutil.copytree(args.rules, custom, dirs_exist_ok=True)
        ir_path = custom / 'cstring/ir_refcount.json'
        ir = json.loads(ir_path.read_text())
        ir['f9']['body'] = [{'text': '0'}]
        ir['f9'].pop('is_function_call', None)
        ir_path.write_text(json.dumps(ir))
        # unsafe 的自定义签名保留原生指针，refcount 则仍使用 Ptr。
        native_ir = {'f9': {**ir['f9'], 'params': {
            'a0': {'type': 'const char *', 'is_unsafe_pointer': True},
            'a1': {'type': 'const char *', 'is_unsafe_pointer': True},
            'a2': {'type': 'size_t'},
        }}}
        (custom / 'cstring/ir_unsafe.json').write_text(json.dumps(native_ir))
        source = out / 'custom_address.c'
        source.write_text('#include <string.h>\nint main(void) { '
                          'int (*compare)(const char *,const char *,size_t)=strncmp; '
                          'return compare("a","b",1)==0; }\n')
        for model in models:
            target, text = translate(source, model,
                                     'libfnptr-custom', custom)
            compile_run(target, 1, [])
            extra_target_executables += 1
            results.append(f'libfnptr-custom/{model}')
        for name, diagnostic in [
            ('libfnptr_uaf', 'whose lifetime has ended'),
            ('libfnptr_double_free', 'Cannot free '),
            ('libfnptr_leak', 'C allocation owner destroyed without free: 8 byte(s)'),
        ]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, -6, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'variadic':
        target, text = translate(FIXTURES / 'variadic_adapt.c', 'refcount', 'variadic_adapt')
        compile_run(target, 0, [])
        extra_target_executables += 1
        results.append('variadic_adapt/refcount')
        for name, diagnostic, expected in [
            ('variadic_exhausted', 'Index out of bound: len is 1 but index is 1', 1),
            ('variadic_dangling', 'whose lifetime has ended', -6),
            ('variadic_uaf', 'whose lifetime has ended', -6),
        ]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, expected, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'format':
        err_dir = out / 'native-err'
        native_err = err_dir / 'native' / 'err-probe'
        checked_err = err_dir / 'refcount' / 'err-probe'
        for binary in (native_err, checked_err):
            binary.parent.mkdir(parents=True, exist_ok=True)
        source = FIXTURES / 'native_err.c'
        target, _ = translate(source, 'refcount', 'native-err')
        run(['cc', '-O0', source, '-o', native_err], err_dir / 'native.build.log')
        run([args.clang, *flags, target, archive, '-lpthread', '-lm',
             '-o', checked_err], err_dir / 'refcount.build.log')
        for name, argv, status in [('literal', [], 23),
                                   ('format', ['format'], 42),
                                   ('null', ['null', 'format'], 42)]:
            expected = run([native_err, *argv], err_dir / f'{name}.native.log',
                           status, separate_stderr=True)
            actual = run([checked_err, *argv], err_dir / f'{name}.refcount.log',
                         status, separate_stderr=True)
            assert actual.stdout == expected.stdout and actual.stderr == expected.stderr, name
            extra_native_oracles += 1
            extra_target_executables += 1
            results.append(f'err/{name}/refcount')

        if os.uname().sysname == 'Linux':
            source = FIXTURES / 'native_getopt.c'
            native = out / 'getopt-native'
            checked = out / 'getopt-refcount'
            target, _ = translate(source, 'refcount', 'getopt')
            run(['cc', '-O0', source, '-o', native], out / 'getopt-native.build.log')
            run([args.clang, *flags, target, archive, '-lpthread', '-lm',
                 '-o', checked], out / 'getopt-refcount.build.log')
            env = dict(os.environ, LC_ALL='C')
            env.pop('POSIXLY_CORRECT', None)
            for name, argv in [
                ('permutation', ['av:q::', '1', 'one', '-aqdata', 'two', '-v',
                                 'text', '--', '-a']),
                ('optional', ['av:q::', '1', '-q', 'pos', '-v']),
                ('colon', [':av:q::', '1', '-g', '-v']),
                ('quiet', ['av:q::', '0', '-g', '-v']),
                ('stop', ['+av:q::', '1', 'first', '-a']),
                ('return-operand', ['-av:q::', '1', 'first', '-a', '--', 'last']),
                ('long-options', ['ac::f:W;', 'L', 'input', '--co=blue',
                                  '--toggle', '--fi', 'name', '-Wall', '--',
                                  '--all']),
                ('long-errors', ['ac::f:W;', 'L', '--al=1', '--all=too-much',
                                 '--unknown', '--file']),
            ]:
                expected = run([native, *argv], out / f'getopt-{name}.native.log',
                               separate_stderr=True, env=env)
                actual = run([checked, *argv], out / f'getopt-{name}.refcount.log',
                             separate_stderr=True, env=env)
                assert actual.stdout == expected.stdout and actual.stderr == expected.stderr, name
                extra_native_oracles += 1
                extra_target_executables += 1
                results.append(f'getopt/{name}/refcount')

        compile_run(out / 'managed_vsnprintf-refcount.tc', 1, ['overflow'], 'Index out of bound')
        negative_executables += 1
        results.append('vsprintf/refcount/overflow')
        for arg, diagnostic in [('o', 'Index out of bound'), ('s', 'Index out of bound'),
                                ('t', 'Index out of bound'), ('u', 'whose lifetime has ended'), ('n', 'null pointer')]:
            compile_run(out / 'cstring_append-refcount.tc',
                        1 if arg in ('o', 's', 't') else -6, [arg], diagnostic)
            negative_executables += 1
            results.append(f'strcat/{arg}/refcount/error')
        for arg, diagnostic in [('s', 'Index out of bound'), ('c', 'Index out of bound'),
                                ('w', 'Index out of bound'), ('n', 'null pointer'),
                                ('u', 'whose lifetime has ended'), ('f', 'unterminated sscanf scanset')]:
            compile_run(out / 'scan_values-refcount.tc',
                        1 if arg in ('s', 'c', 'w') else -6, [arg], diagnostic)
            negative_executables += 1
            results.append(f'scanf/{arg}/refcount/error')
        # Scanned addresses can be retained as values without access permission.
        for arg in ('p', 'd'):
            run([out / 'scan_values-refcount', arg], out / f'scan_values-{arg}-refcount.run.log')
            results.append(f'scanf/{arg}/refcount/address')
        for arg, diagnostic in [('o', 'Index out of bound'), ('e', 'Index out of bound'),
                                ('u', 'whose lifetime has ended'), ('n', 'null pointer'),
                                ('l', 'C allocation owner destroyed without free: 3 byte(s)')]:
            compile_run(out / 'sprintf_storage-refcount.tc',
                        1 if arg in ('o', 'e') else -6, [arg], diagnostic)
            negative_executables += 1
            results.append(f'sprintf-storage/{arg}/refcount/error')
        # printf 族已原生化，不再经 stdio 规则；无自定义规则覆盖用例。
        # 原 format_uaf/oob/missing/wrong_kind 断言 format_c 的 trap 契约，
        # 原生路径对 C-UB 输入行为为原生，随引擎退役删除。
        (out / 'format-stream.txt').unlink(missing_ok=True)

    if args.suite == 'varfnptr':
        # 分别转译的文件必须取得同一变参函数身份；两模型也都执行实际调用。
        shared_sources = [FIXTURES / f'varfnptr_shared_{part}.c' for part in ('main', 'helper')]
        native = out / 'varfnptr-shared-native'
        run(['cc', '-O0', *shared_sources, '-o', native], out / 'varfnptr-shared-native.build.log')
        oracle = run([native], out / 'varfnptr-shared-native.run.log', separate_stderr=True)
        extra_native_oracles += 1
        for model in models:
            actual = compile_shared_case(shared_sources, model, 'varfnptr-shared')
            assert actual.stdout == oracle.stdout and actual.stderr == oracle.stderr, model
            extra_target_executables += 1
            results.append(f'varfnptr-shared/{model}')
        if 'unsafe' in models:
            # 外部 C 目标不经过转换器：真实 .../va_list 和回调必须遵循同一平台 ABI。
            source = FIXTURES / 'variadic_native.c'
            helper = FIXTURES / 'variadic_native_helper.c'
            native = out / 'variadic-abi-native'
            run(['cc', '-O0', source, helper, '-o', native], out / 'variadic-abi-native.build.log')
            run([native], out / 'variadic-abi-native.run.log')
            extra_native_oracles += 1
            target, text = translate(source, 'unsafe', 'variadic-abi')
            assert '__builtin_va_start' in text and 'FixedArray<VaArg> __args' not in text, target
            compile_run(target, 0, [], extra_sources=[helper])
            extra_target_executables += 1
            results.append('variadic-abi/unsafe')
        # 与直接调用使用同一规则正文，取址不能绕过自定义 IR。
        custom = out / 'custom-rules'
        shutil.copytree(args.rules, custom, dirs_exist_ok=True)
        source = out / 'varfnptr-custom.c'
        source.write_text('#include <stdio.h>\nint main(void) { int value = 0; '
                          'int (*f)(const char *, const char *, ...) = sscanf; '
                          'return f("42", "%d", &value) == 123 ? 0 : 1; }\n')
        for model in models:
            ir_path = custom / 'stdio' / f'ir_{model}.json'
            ir = json.loads(ir_path.read_text()) if ir_path.exists() else {}
            parameter = ({'type': 'const char *', 'is_unsafe_pointer': True}
                         if model == 'unsafe' else
                         {'type': 'Ptr<char>', 'is_refcount_pointer': True})
            ir['f30'] = {
                'include': 'stdio/stdio.th',
                'params': {'a0': parameter, 'a1': parameter},
                'return_type': {'type': 'int'}, 'body': [{'text': '123'}],
            }
            ir_path.write_text(json.dumps(ir))
            target, _ = translate(source, model, 'varfnptr-custom', custom)
            actual = compile_run(target, 0, [])
            assert actual.stdout == b'' and actual.stderr == b'', target
            extra_target_executables += 1
            results.append(f'varfnptr-custom/{model}')
        for name, diagnostic in [('varfnptr_uaf', 'whose lifetime has ended')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, -6, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'switch':
        for mode in range(3):
            name = f'switch-continue-dangling-{mode}'
            target, _ = translate(FIXTURES / 'switch_continue_dangling.c', 'refcount', name,
                                  extra_cflags=[f'-DCONTINUE_MODE={mode}'])
            compile_run(target, -6, [], 'whose lifetime has ended')
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'record':
        binary = out / 'fnptr_owned_safety-refcount'
        for label, argv, expected, diagnostic in (
                ('null', ['null'], -6, 'null pointer'),
                ('dangling', ['dangling', 'x'], -6, 'whose lifetime has ended'),
                ('bounds', ['bounds', 'x', 'x'], 1, 'Index out of bound')):
            result = run([binary, *argv], out / f'fnptr-owned-{label}.log', expected)
            assert diagnostic.encode() in result.stdout, binary
            negative_executables += 1
            results.append(f'fnptr-owned-{label}/refcount/error')
        # 自定义规则默认值由 run_generic_rules.py 的实际映射记录用例覆盖。
        shared_sources = [FIXTURES / f'record_shared_{part}.c' for part in ('main', 'helper')]
        native = out / 'record-shared-native'
        run(['cc', '-O0', *shared_sources, '-o', native], out / 'record-shared-native.build.log')
        native_result = run([native], out / 'record-shared-native.run.log')
        extra_native_oracles += 1
        for model in models:
            result = compile_shared_case(shared_sources, model, 'record-shared')
            assert result.stdout == native_result.stdout, shared_sources
            extra_target_executables += 1
            results.append(f'record-shared/{model}')
        for name, diagnostic, expected in [('record_dangling', 'whose lifetime has ended', -6),
                                            ('matrix_field_oob', 'Index out of bound', 1),
                                            ('record_field_write_uaf', 'whose lifetime has ended', -6),
                                            ('record_field_inc_uaf', 'whose lifetime has ended', -6),
                                            ('record_null', 'null pointer', -6),
                                            ('record_oob', 'Index out of bound: len is 2 but index is 2', 1)]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, expected, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

        for suffix, extra_cflags in (('read', []), ('assignment', ['-DRECORD_ASSIGNMENT'])):
            target, text = translate(FIXTURES / 'native_record_array_oob.c', 'refcount',
                                     f'native-record-{suffix}-oob',
                                     extra_cflags=extra_cflags)
            assert 'c2tc_checked_array_index' not in text, target
            compile_run(target, 1, [], 'Index out of bound')
            negative_executables += 1
            results.append(f'native-record-{suffix}/refcount/error')

    if args.suite == 'recordbytes':
        for name, diagnostic in [('record_heap_uaf', 'whose lifetime has ended'),
                                 ('record_heap_oob', 'Read is out of bounds')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, -6, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    if args.suite == 'union':
        shared_sources = [FIXTURES / f'union_shared_{part}.c' for part in ('main', 'helper')]
        native = out / 'union-shared-native'
        run(['cc', '-O0', *shared_sources, '-o', native], out / 'union-shared-native.build.log')
        run([native], out / 'union-shared-native.run.log')
        extra_native_oracles += 1
        for model in models:
            compile_shared_case(shared_sources, model, 'union-shared')
            extra_target_executables += 1
            results.append(f'union-shared/{model}')
        # 一个单元只见不透明声明，另一个提供定义；合并后必须使用完整定义。
        forward_sources = [FIXTURES / f'union_forward_{part}.c' for part in ('main', 'helper')]
        native = out / 'union-forward-native'
        run(['cc', '-O0', *forward_sources, '-o', native], out / 'union-forward-native.build.log')
        run([native], out / 'union-forward-native.run.log')
        extra_native_oracles += 1
        project = out / 'union-forward-project'
        project.mkdir(exist_ok=True)
        commands = [{'directory': str(FIXTURES), 'file': str(source),
                     'arguments': ['cc', '-std=gnu11', f'-I{FIXTURES}', '-c', str(source)]}
                    for source in forward_sources]
        (project / 'compile_commands.json').write_text(json.dumps(commands))
        for model in models:
            target = out / f'union-forward-{model}.tc'
            run([*converter, '--dir', project, '--model', model, '--o', target, '--rules', args.rules],
                out / f'union-forward-{model}.translate.log')
            assert '.to_bytes = NULL, .from_bytes = NULL' not in target.read_text(), target
            compile_run(target, 0, [])
            extra_target_executables += 1
            results.append(f'union-forward/{model}')
        for name, diagnostic in [('union_dangling', 'whose lifetime has ended'),
                                 ('union_null', 'null pointer'),
                                 ('union_oob', 'Read is out of bounds'),
                                 ('union_heap_uaf', 'whose lifetime has ended')]:
            target, text = translate(FIXTURES / f'{name}.c', 'refcount', name)
            compile_run(target, -6, [], diagnostic)
            negative_executables += 1
            results.append(f'{name}/refcount/error')

    library_executables = 0
    if args.suite in ('scalar', 'control', 'switch', 'types'):
        helper_name = {'scalar': 'float_cast', 'control': 'expr_owner', 'switch': 'switch_owner', 'types': 'float_cast'}[args.suite]
        helper = out / f'{helper_name}.tc'
        shutil.copyfile(FIXTURES / f'{helper_name}.tc', helper)
        compile_run(helper, 0, [])
        library_executables = 1
        results.append(f'{helper_name}/library')
        if helper_name == 'float_cast':
            for count in range(1, 12):
                result = run([helper.with_suffix(''), *(['invalid'] * count)],
                             out / f'float-cast-invalid-{count}.log', expected=None)
                assert result.returncode in (-4, -5), result.returncode  # SIGILL / SIGTRAP
                negative_executables += 1
                results.append(f'float_cast/library/invalid-{count}')

    receipt = {'suite': args.suite, 'optimization': args.optimization.lstrip('-'),
               'native_c_oracles': len(cases) + extra_native_oracles,
               'target_executables': len(cases) * len(models) + (args.suite == 'entry') + extra_target_executables,
               'library_executables': library_executables,
               'negative_executables': negative_executables, 'passed': results}
    if args.suite == 'alloc':
        receipt['compile_rejections'] = 1
    if failures:
        receipt['failed'] = failures
    (out / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    if args.suite == 'entry':
        total = len(cases) + 2 + len(rejected_inputs)
        print(f'\n{total - len(failures)} passed, {len(failures)} failed')
        if failures:
            print(f'Logs: {out}')
        return int(bool(failures))
    print(json.dumps(receipt, indent=2))


if __name__ == '__main__':
    raise SystemExit(main())
