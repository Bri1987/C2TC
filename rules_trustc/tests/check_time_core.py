"""Current time rules retain required-pointer and native borrow checks."""
import resource
import subprocess
import sys
cases = [b'null pointer', b'null pointer', None, b'whose lifetime has ended', b'Failed to mut _Borrow because has been borrowed', b'null pointer', b'Failed to mut _Borrow because has been borrowed', b'whose lifetime has ended']
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run(
        [sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        timeout=30, preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    if diagnostic is None:
        assert result.returncode == 0, result
    else:
        assert result.returncode != 0 and diagnostic in result.stderr, result
print('time required-pointer/UAF/borrow checks: PASS (8 paths)')
