"""Native builtins must retain process termination and checked-pointer errors."""
import resource
import signal
import subprocess
import sys

for count, diagnostic in [(1, None), (2, b'null pointer'), (3, b'null pointer'),
                          (4, b'whose lifetime has ended')]:
    result = subprocess.run(
        [sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        timeout=30, preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    if diagnostic is None:
        assert result.returncode == -signal.SIGABRT, result
    else:
        assert result.returncode != 0 and diagnostic in result.stderr, result
print('builtin abort, null-write/copy and string UAF checks: PASS (4 paths)')
