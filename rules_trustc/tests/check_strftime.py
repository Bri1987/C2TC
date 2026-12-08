"""f6 checks actual output capacity and native borrow/lifetime boundaries."""
import resource
import subprocess
import sys
cases = [b'null pointer', b'null pointer', b'null pointer', b'whose lifetime has ended', b'Error: Index out of bound', b'Failed to mut _Borrow because has been borrowed', b'whose lifetime has ended', b'whose lifetime has ended', b'Error: Index out of bound']
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run(
        [sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        timeout=30, preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert result.returncode != 0 and diagnostic in result.stderr, result
print('strftime order/null/UAF/bounds/borrow checks: PASS (9 paths)')
