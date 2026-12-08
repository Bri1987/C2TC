"""Address operations retain source/output evaluation order and Ptr checks."""
import resource
import subprocess
import sys
cases = [b'null pointer', b'null pointer', b'Error: Index out of bound',
         b'Failed to mut _Borrow because has been borrowed', b'null pointer',
         b'null pointer', b'Error: Index out of bound',
         b'whose lifetime has ended', b'Failed to mut _Borrow because has been borrowed',
         b'whose lifetime has ended', b'Failed to immut _Borrow because has been mut borrowed']
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run([sys.argv[1]] + ['probe'] * count,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30,
                            preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert result.returncode != 0 and diagnostic in result.stderr, result
print('IP address null/UAF/range/borrow checks: PASS (11 paths)')
