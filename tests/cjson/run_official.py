#!/usr/bin/env python3
"""Generate TrustC and run unmodified cJSON 1.7.18 official tests at O2.

The default selection is all 22 core and Utils test programs. Native C and TrustC use
the same portable configuration: no locales, Unity's no-setjmp/no-weak
switches and the upstream guard for one use-after-free test body. Inputs,
commands, generated TC, binaries, logs and coverage counts remain under --out.
Builds finish before tests start. Use --build-only or --run-only for separate steps.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
import os
import re
import resource
import shutil
import signal
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
import threading
import time

# This driver lives beside its bundled source; shared test helpers stay in tests/.
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from run_smoke import ROOT, run, runtime_flags

VERSION = '1.7.18'
UPSTREAM = 'https://github.com/DaveGamble/cJSON.git'
COMMIT = 'acc76239bee01d8e9c858ae2cab296704e52d916'
DEFAULT_SOURCE = ROOT / 'tests/cjson/upstream'
EXCLUDED_TEST = 'deallocated_pointers_should_be_set_to_null'
ACTIVE_PROCESSES = set()
PROCESS_LOCK = threading.RLock()
STOP_REQUESTED = threading.Event()


def kill_process_group(pid):
    try:
        os.killpg(pid, signal.SIGKILL)
    except ProcessLookupError:
        pass


def request_stop(signum, frame):
    STOP_REQUESTED.set()
    with PROCESS_LOCK:
        for pid in ACTIVE_PROCESSES:
            kill_process_group(pid)


def default_build_dir():
    candidates = [ROOT / name for name in ('build-trustc', 'build')]
    return next((path for path in candidates if (path / 'c2trustc/c2trustc').is_file()),
                ROOT / 'build-trustc')


def cjson_version(project):
    header = (project / 'cJSON.h').read_text()
    return '.'.join(re.search(r'#define CJSON_VERSION_' + part + r'\s+(\d+)',
                             header).group(1) for part in ('MAJOR', 'MINOR', 'PATCH'))


def generate_core_source(converter, rules, source, out, cc, flags, timeout):
    directory = out / 'core'
    directory.mkdir(exist_ok=True)
    commands = [dict(directory=str(source), file=str(path),
                     arguments=[cc, *flags, '-c', str(path)])
                for path in (source / 'cJSON.c', source / 'cJSON_Utils.c')]
    (directory / 'compile_commands.json').write_text(json.dumps(commands, indent=2) + '\n')
    files = directory / 'files'
    command = [converter, '--model', 'refcount',
               '--rules', rules, '--dir', directory, '--pretty', '--out-dir', files]
    (directory / 'translate.command.json').write_text(
        json.dumps(list(map(str, command)), indent=2) + '\n')
    status = run_stage(command, directory / 'translate.log', source, timeout)
    if status != 0:
        raise RuntimeError(f'core translation failed ({status}); logs: {directory}')
    # The repository examples use Linux system headers.
    if not sys.platform.startswith('linux'):
        return
    generated = ROOT / 'tests/cjson/generated'
    generated.mkdir(parents=True, exist_ok=True)
    for name in ('cJSON.th', 'cJSON.tc', 'cJSON_Utils.th', 'cJSON_Utils.tc'):
        shutil.copyfile(files / name, generated / name)


def build_cjson_runtime(clang, libtc, out, optimization='-O2', timeout=None):
    runtime = [ROOT / 'libc2tc/src' / f'{name}.tc' for name in
               ('field', 'heap_owner', 'reinterpret', 'static_storage',
                'void', 'va_args', 'alloc', 'compat', 'io', 'vsnprintf')]
    runtime += [ROOT / 'rules_trustc' / module / 'tgt_refcount.tc'
                for module in ('cstdlib', 'cstring', 'stdio', 'builtin', 'cctype')]
    runtime += [ROOT / 'rules_trustc/stdio/shim.tc',
                libtc / 'src/trustc_safety/trustc_safety.tc',
                libtc / 'src/raw_table/raw_table.tc',
                libtc / 'src/hash/sip.tc']
    flags = [optimization if flag == '-O0' else flag for flag in runtime_flags(libtc)]
    objects = []
    for source in runtime:
        name = f'{source.parent.name}-{source.stem}'
        obj, log = out / f'{name}.o', out / f'{name}.build.log'
        status = run_stage([clang, *flags, '-c', source, '-o', obj], log, ROOT, timeout)
        if status != 0:
            raise RuntimeError(f'{source}: runtime build failed ({status}); logs: {log.with_suffix(".stderr.log")}')
        objects.append(obj)
    return objects


def run_stage(command, log, cwd, timeout):
    # Clang launches a separate cc1 process. A timeout must stop both processes.
    if STOP_REQUESTED.is_set():
        return 'interrupted'
    with subprocess.Popen(list(map(str, command)), cwd=cwd, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, start_new_session=True) as process:
        with PROCESS_LOCK:
            ACTIVE_PROCESSES.add(process.pid)
            if STOP_REQUESTED.is_set():
                kill_process_group(process.pid)
        try:
            try:
                stdout, stderr = process.communicate(timeout=timeout)
                status = process.returncode
            except subprocess.TimeoutExpired:
                kill_process_group(process.pid)
                stdout, stderr = process.communicate()
                status = 'timeout'
        finally:
            with PROCESS_LOCK:
                ACTIVE_PROCESSES.discard(process.pid)
    log.write_bytes(stdout)
    log.with_suffix('.stderr.log').write_bytes(stderr)
    return status


def prepare_source(source, log):
    """Fetch a pinned checkout if absent; never patch an existing source tree."""
    if not source.exists():
        source.parent.mkdir(parents=True, exist_ok=True)
        print(f'Fetching cJSON v{VERSION}: {source}', flush=True)
        with TemporaryDirectory(prefix='.cjson-download-', dir=source.parent) as staging:
            checkout = Path(staging) / 'upstream'
            run(['git', 'clone', '--depth', '1', '--single-branch',
                 '--branch', f'v{VERSION}', UPSTREAM, checkout], log, timeout=180)
            checkout.rename(source)
    if cjson_version(source) != VERSION:
        raise RuntimeError(f'expected cJSON {VERSION} in {source}')
    provenance = {'url': UPSTREAM, 'tag': f'v{VERSION}', 'commit': None}
    if (source / '.git').exists():
        commit = subprocess.check_output(['git', '-C', source, 'rev-parse', 'HEAD'],
                                         text=True).strip()
        if commit != COMMIT:
            raise RuntimeError(f'expected upstream commit {COMMIT}, got {commit}')
        dirty = subprocess.check_output(
            ['git', '-C', source, 'status', '--porcelain', '--untracked-files=no'], text=True)
        if dirty.strip():
            raise RuntimeError(f'upstream checkout has tracked changes: {source}')
        provenance['commit'] = commit
    return provenance


def input_hashes(source):
    inputs = [p for p in source.rglob('*') if p.is_file() and
              (p.suffix in ('.c', '.h') or p.name == 'CMakeLists.txt' or
               'inputs' in p.parts or 'json-patch-tests' in p.parts)]
    return {str(p.relative_to(source)): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in sorted(inputs)}


def finish_report(manifest, out):
    tests = manifest['tests']
    passed = sum(stages.get('compare') == 0 for stages in tests.values())
    built = sum(all(stages.get(stage) == 0 for stage in ('native-build', 'translate', 'target-build'))
                for stages in tests.values())
    run_only = manifest.get('mode') == 'run-only'
    unity = {'registered': 0, 'failures': 0, 'ignored': 0, 'excluded_bodies': 0}
    details = {}
    for name, stages in tests.items():
        if stages.get('compare') != 0 or name == 'cjson_test':
            continue
        text = (out / name / 'target-run.log').read_text()
        match = re.search(r'(\d+) Tests (\d+) Failures (\d+) Ignored', text)
        if not match:
            continue
        counts = dict(zip(('registered', 'failures', 'ignored'), map(int, match.groups())))
        counts['excluded_bodies'] = int(name == 'misc_tests')
        details[name] = counts
        for key, value in counts.items():
            unity[key] += value
    unity['executed_cases'] = unity['registered'] - unity['ignored'] - unity['excluded_bodies']
    manifest['summary'] = {'programs_total': len(tests), 'programs_passed': passed,
                           'programs_built': None if run_only else built,
                           'unity_in_passed_groups': unity, 'unity_groups': details,
                           'integration_passed': tests.get('cjson_test', {}).get('compare') == 0}
    build_line = 'Build: reused existing executables' if run_only else f'Build: {built}/{len(tests)} programs compiled'
    test_line = (f'Tests: {passed}/{len(tests)} programs passed' if manifest.get('tests_started') else
                 'Tests: not requested (--build-only)' if manifest.get('mode') == 'build-only' else
                 'Tests: not run (build phase failed or was cancelled)')
    lines = [f'cJSON {VERSION} official tests ({manifest["selection"]}, {manifest["optimization"]})',
             f'Status: {manifest.get("run_status", "completed")}',
             f'Mode: {manifest.get("mode", "build-and-run")}', build_line, test_line,
             f'Source: {manifest["source"]}', f'Output: {out}', '',
             'Build-mode compatibility settings (run-only invokes no compilers):' if run_only else
             'Configuration used identically for native C and TrustC:',
             '  ENABLE_LOCALES off; JSON decimal separator is fixed to a dot.',
             '  UNITY_EXCLUDE_SETJMP_H: assertions still record failures; no longjmp.',
             '  UNITY_NO_WEAK: use upstream unity_setup.c for setup/teardown.',
             f'  ENABLE_VALGRIND: excludes the body of misc_tests/{EXCLUDED_TEST}.',
             '  This compile-time guard does not run Valgrind.',
             '  Export visibility decorations are not enabled in this configuration.', '',
             f'Unity counts in passed groups: {unity["registered"]} registered, '
             f'{unity["executed_cases"]} executed, {unity["ignored"]} ignored by upstream, '
             f'{unity["excluded_bodies"]} excluded body.',
             'The excluded empty test is printed as PASS by upstream Unity; it is not counted as executed.',
             'This runs upstream test bodies directly, rather than invoking upstream CTest.', '']
    for name, stages in tests.items():
        failed = [(stage, code) for stage, code in stages.items() if code != 0]
        compiled = all(stages.get(stage) == 0 for stage in ('native-build', 'translate', 'target-build'))
        status = 'PASS' if stages.get('compare') == 0 else str(failed) if failed else 'BUILT (not run)' if compiled else 'not run'
        lines.append(f'{name}: {status}')
    if 'build_error' in manifest:
        lines.extend(['', 'Build preparation failed: ' + manifest['build_error']])
    if not manifest.get('source_unchanged', True):
        lines.append('ERROR: upstream input files changed during the run.')
    (out / 'REPORT.txt').write_text('\n'.join(lines) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=DEFAULT_SOURCE,
                        help='Default: bundled tests/cjson/upstream; missing custom paths are downloaded')
    parser.add_argument('--build-dir', type=Path,
                        help='Existing converter/rules build directory (auto-detected by default)')
    parser.add_argument('--clang', type=Path, default=os.environ.get('C2TC_TRUSTC_CLANG') or None,
                        help='Override the configured TrustC compiler (also C2TC_TRUSTC_CLANG)')
    parser.add_argument('--libtc', type=Path, help='Override the configured TrustC standard library')
    parser.add_argument('--out', type=Path, help='Default: build/cjson-official/<optimization>')
    parser.add_argument('--converter', type=Path, help='Override the converter executable')
    parser.add_argument('--rules', type=Path, help='Override the generated rules directory')
    parser.add_argument('--cc', default='cc', help='Native C compiler (default: cc)')
    parser.add_argument('--case', action='append', help='Only run the named upstream programs')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--build-only', action='store_true', help='Generate and compile all selected programs without running tests')
    mode.add_argument('--run-only', action='store_true', help='Run existing executables without translation or compilation')
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument('--core-only', dest='with_utils', action='store_false',
                           help='Only select the 19 core programs; omit Utils')
    selection.add_argument('--with-utils', dest='with_utils', action='store_true',
                           help='Select all 22 core and Utils programs (the default)')
    parser.set_defaults(with_utils=True)
    parser.add_argument('--jobs', type=int, default=min(3, os.cpu_count() or 1),
                        help='Test programs to compile in parallel (default: up to 3)')
    parser.add_argument('--build-timeout', type=int, default=0,
                        help='Timeout in seconds for each translation or compilation; 0 means unlimited (default: 0)')
    parser.add_argument('--optimization', choices=('O0', 'O2'), default='O2',
                        help='Optimization for native C, TrustC and runtime objects (default: O2)')
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    if args.build_timeout < 0:
        parser.error('--build-timeout must be non-negative')
    args.build_timeout = args.build_timeout or None
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    source = args.source.resolve()
    out = (args.out or ROOT / 'build/cjson-official' / args.optimization).resolve()
    if source == out or source in out.parents:
        parser.error('--out must be outside the upstream source tree')
    build_dir = (args.build_dir or default_build_dir()).resolve()
    converter = (args.converter or build_dir / 'c2trustc/c2trustc').resolve()
    rules = (args.rules or build_dir / 'rules_trustc').resolve()
    if not args.run_only:
        cache = build_dir / 'CMakeCache.txt'
        paths = {}
        if cache.is_file():
            paths = dict(re.findall(r'^(TRUSTC_CLANG|LIBTC):(?:FILEPATH|PATH)=(.+)$',
                                    cache.read_text(), re.MULTILINE))
        toolchain = ROOT.parent / 'llvm-project'
        clang = Path(args.clang or paths.get('TRUSTC_CLANG') or toolchain / 'build/bin/clang').resolve()
        libtc = Path(args.libtc or paths.get('LIBTC') or toolchain / 'libtc').resolve()
        for name, path in [('converter', converter), ('TrustC compiler', clang)]:
            if not path.is_file() or not os.access(path, os.X_OK):
                parser.error(f'{name} not executable: {path}; build the converter first or specify --build-dir/--converter/--clang')
        if not (libtc / 'src/trustc_safety/trustc_safety.tc').is_file() or not rules.is_dir():
            parser.error('missing libtc or generated rules directory')
        if not shutil.which(args.cc):
            parser.error(f'native C compiler not found: {args.cc}')
    elif not source.exists():
        parser.error('--run-only requires the source test inputs; no source is downloaded in this mode')
    out.mkdir(parents=True, exist_ok=True)
    try:
        provenance = prepare_source(source, out / 'source-prepare.log')
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        parser.error(str(error))
    cmake = (source / 'tests/CMakeLists.txt').read_text()
    groups = [re.search(r'set\s*\(\s*' + name + r'\b(.*?)\)', cmake, re.S)
              .group(1).split() for name in ('unity_tests', 'cjson_utils_tests')]
    all_names = ['cjson_test', *groups[0], *groups[1]]
    names = ['cjson_test', *groups[0], *(groups[1] if args.with_utils else [])]
    if args.case:
        if set(args.case) - set(all_names):
            parser.error('unknown upstream test: ' + ', '.join(sorted(set(args.case) - set(all_names))))
        names = [name for name in all_names if name in args.case]
    previous = {}
    if args.run_only:
        for name in names:
            for binary in ('native', 'target'):
                path = out / name / binary
                if not path.is_file() or not os.access(path, os.X_OK):
                    parser.error(f'missing executable: {path}; run --build-only first')
        if (out / 'result.json').exists():
            previous = json.loads((out / 'result.json').read_text())
    optimization = '-' + args.optimization
    flags = ['-std=c11', optimization, '-DUNITY_EXCLUDE_SETJMP_H', '-DUNITY_NO_WEAK',
             '-DENABLE_VALGRIND', f'-I{source / "tests"}']
    target_flags = [] if args.run_only else [optimization if flag == '-O0' else flag for flag in runtime_flags(libtc)]
    manifest = dict(version=VERSION, engine='converter2', model='refcount',
                    source=str(source), upstream=provenance,
                    converter_sha256=None if args.run_only else hashlib.sha256(converter.read_bytes()).hexdigest(),
                    files=input_hashes(source), tests={name: {} for name in names},
                    optimization=args.optimization, native_flags=flags,
                    target_flags=target_flags, runtime_flags=target_flags, jobs=args.jobs,
                    build_timeout=args.build_timeout,
                    selection='selected cases' if args.case else 'core + Utils' if args.with_utils else 'core',
                    configuration={'locales': False, 'export_visibility': False,
                                   'unity_setjmp': False, 'unity_weak': False,
                                   'utils_selected': any(name in groups[1] for name in names)},
                    excluded_undefined_behavior=[
                        f'misc_tests.c: {EXCLUDED_TEST} reads freed cJSON nodes; '
                        'the upstream ENABLE_VALGRIND guard disables this body in both builds'])
    starting_hashes = manifest['files']
    manifest['mode'] = 'run-only' if args.run_only else 'build-only' if args.build_only else 'build-and-run'
    manifest['tests_started'] = False
    manifest['run_status'] = 'running'
    if args.run_only:
        for key in ('optimization', 'converter_sha256', 'files', 'upstream', 'configuration',
                    'native_flags', 'target_flags', 'runtime_flags', 'runtime_objects_sha256'):
            manifest[key] = previous.get(key)
        manifest['optimization'] = previous.get('optimization', 'existing binaries; build profile unknown')
    lock = threading.Lock()
    started = time.monotonic()

    def save():
        temporary = out / 'result.json.tmp'
        temporary.write_text(json.dumps(manifest, indent=2) + '\n')
        temporary.replace(out / 'result.json')

    def record(name, stage, value):
        with lock:
            manifest['tests'][name][stage] = value
            save()

    def announce(message):
        with lock:
            print(message, flush=True)

    save()
    signal.signal(signal.SIGINT, request_stop)
    signal.signal(signal.SIGTERM, request_stop)
    print(f'Source: {source}\nOutput: {out}\nOfficial programs: {len(names)}; '
          f'mode: {manifest["mode"]}; optimization: {manifest["optimization"]}; jobs: {args.jobs}', flush=True)
    print('Compatibility: locales off; Unity no-setjmp/no-weak; '
          f'upstream guard excludes misc_tests/{EXCLUDED_TEST}.', flush=True)
    objects = []

    def execute(name, steps):
        case = out / name
        cwd = source if name == 'cjson_test' else source / 'tests'
        for stage, command in steps:
            (case / f'{stage}.command.json').write_text(
                json.dumps(list(map(str, command)), indent=2) + '\n')
            if stage == 'target-build':
                announce(f'{name}: compiling TC ({optimization})')
            status = run_stage(command, case / f'{stage}.log', cwd,
                               args.build_timeout if stage.endswith('build') or stage == 'translate' else 60)
            record(name, stage, status)
            if status != 0:
                announce(f'{name}: {stage} FAILED ({status}); logs: {case}')
                return False
        return True

    def build(name):
        case = out / name
        case.mkdir(exist_ok=True)
        files = [source / 'tests' / f'{name}.c', source / 'tests/unity/src/unity.c',
                 source / 'tests/unity_setup.c']
        if name == 'cjson_test':
            files = [source / 'cJSON.c', source / 'test.c']
        elif name in groups[1]:
            files.append(source / 'cJSON_Utils.c')
        commands = [dict(directory=str(source), file=str(path),
                         arguments=[args.cc, *flags, '-c', str(path)]) for path in files]
        (case / 'compile_commands.json').write_text(json.dumps(commands, indent=2) + '\n')
        target_dir = case / 'sources'
        targets = [target_dir / path.relative_to(source).with_suffix('.tc') for path in files]
        steps = [
            ('native-build', [args.cc, *flags, *files, '-lm', '-o', case / 'native']),
            ('translate', [converter, '--model', 'refcount',
                           '--rules', rules, '--dir', case, '--pretty', '--out-dir', target_dir]),
            ('target-build', [clang, *target_flags, *targets, *objects,
                              '-lpthread', '-lm', '-o', case / 'target']),
        ]
        if execute(name, steps):
            announce(f'{name}: BUILT [{time.monotonic()-started:.0f}s]')

    def check(name):
        case = out / name
        if not execute(name, [('native-run', [case / 'native']), ('target-run', [case / 'target'])]):
            return
        equal = (case / 'native-run.log').read_bytes() == (case / 'target-run.log').read_bytes()
        record(name, 'compare', int(not equal))
        announce(f'{name}: {"PASS" if equal else "OUTPUT DIFF"} [{time.monotonic()-started:.0f}s]')

    if not args.run_only:
        print(f'Preparing core library source and TrustC runtime ({optimization})...', flush=True)
        try:
            generate_core_source(converter, rules, source, out, args.cc, flags, args.build_timeout)
            objects = build_cjson_runtime(clang, libtc, out, optimization, args.build_timeout)
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
            manifest['build_error'] = str(error)
            manifest['run_status'] = 'cancelled' if STOP_REQUESTED.is_set() else 'failed'
            finish_report(manifest, out)
            save()
            print(f'Build preparation FAILED: {error}\nReport: {out / "REPORT.txt"}', flush=True)
            return 130 if STOP_REQUESTED.is_set() else 1
        manifest['runtime_objects_sha256'] = {
            obj.name: hashlib.sha256(obj.read_bytes()).hexdigest() for obj in objects}
        save()
        with ThreadPoolExecutor(max_workers=args.jobs) as executor:
            futures = {executor.submit(build, name): name for name in names}
            for future in as_completed(futures):
                name = futures[future]
                try:
                    future.result()
                except Exception as error:
                    record(name, 'runner-error', str(error))
                    announce(f'{name}: FAILED ({error})')
    compiled = args.run_only or all(
        all(stages.get(stage) == 0 for stage in ('native-build', 'translate', 'target-build'))
        for stages in manifest['tests'].values())
    if compiled and not args.build_only and not STOP_REQUESTED.is_set():
        announce('All selected executables are ready; starting test phase.')
        manifest['tests_started'] = True
        save()
        for name in names:
            if STOP_REQUESTED.is_set():
                break
            try:
                check(name)
            except Exception as error:
                record(name, 'runner-error', str(error))
                announce(f'{name}: FAILED ({error})')
    manifest['run_status'] = 'cancelled' if STOP_REQUESTED.is_set() else 'completed' if compiled else 'build-failed'
    manifest['source_unchanged'] = input_hashes(source) == starting_hashes
    finish_report(manifest, out)
    save()
    summary = manifest['summary']
    if manifest['tests_started']:
        print(f'{summary["programs_passed"]}/{len(names)} upstream test programs passed '
              f'({manifest["optimization"]}, refcount).', flush=True)
    else:
        print(f'{summary["programs_built"]}/{len(names)} programs compiled; tests not run.', flush=True)
    print(f'Report: {out / "REPORT.txt"}\nResults: {out / "result.json"}', flush=True)
    return 130 if STOP_REQUESTED.is_set() else int(
        not compiled or (not args.build_only and summary['programs_passed'] != len(names))
        or not manifest['source_unchanged'])


if __name__ == '__main__':
    raise SystemExit(main())
