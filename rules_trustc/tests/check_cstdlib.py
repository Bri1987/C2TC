"""Check C allocation responsibility through rules."""
import resource
import signal
import subprocess
import sys

cases = [
    b'C allocation owner destroyed without free: 8 byte(s)',
    b'whose lifetime has ended',
    b'Cannot free ',
    b'C allocation owner destroyed without free:',
    None,
]
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run(
        [sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        timeout=30, preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    if diagnostic is None:
        assert result.returncode == -signal.SIGABRT, result
    else:
        assert result.returncode != 0 and diagnostic in result.stderr, result
print('cstdlib leak/UAF/double-free/realpath/abort checks: PASS (5 paths)')
