"""Fd rule adapters retain command/type, native descriptor results and pointer checks."""
import resource
import subprocess
import sys

cases = [
    None, None, None,
    None, b'whose lifetime has ended', b'The requested slice extends beyond the byte view.',
    b'Failed to immut _Borrow because has been mut borrowed',
    b'Error: Index out of bound',
]
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run(
        [sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        timeout=30, preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert (result.returncode != 0 and diagnostic in result.stderr) if diagnostic else result.returncode == 0, result
print('fcntl/unistd command/type/native-fd/memory checks: PASS (8 paths)')
