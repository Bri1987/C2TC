"""Record query wrappers retain field-root, output-buffer and borrow diagnostics."""
import resource
import subprocess
import sys
cases = [b'whose lifetime has ended', b'Failed to mut _Borrow because has been borrowed', None, b'null pointer', b'whose lifetime has ended', b'Failed to mut _Borrow because has been borrowed', b'Error: Index out of bound', b'ub: invalid native passwd field']
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run(
        [sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        timeout=30, preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert (result.returncode != 0 and diagnostic in result.stderr) if diagnostic else result.returncode == 0, result
print('stat/passwd root/output/buffer/borrow checks: PASS (8 paths)')
