import pathlib
import resource
import subprocess
import sys

resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
binary = pathlib.Path(sys.argv[1]).resolve()
for count, model in enumerate(['refcount', 'unsafe'], 1):
    result = subprocess.run([str(binary)] + ['fail'] * count, capture_output=True, text=True)
    (binary.parent / f'assert-{model}.log').write_text(result.stdout + result.stderr)
    if result.returncode == 0 or 'assertion failed' not in result.stderr:
        sys.exit(f'{model} assert was not rejected correctly')
    print(f'assert {model}: PASS')
