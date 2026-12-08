"""Directory access keeps current Ptr lifetime and native borrow checks."""
import resource
import subprocess
import sys

cases = [b'null pointer', b'null pointer', b'whose lifetime has ended',
         b'whose lifetime has ended', b'Failed to mut _Borrow because has been borrowed',
         b'Failed to mut _Borrow because has been borrowed', b'whose lifetime has ended',
         b'Read is out of bounds', b'Read is out of bounds', b'whose lifetime has ended', None]
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run([sys.argv[1]] + ['probe'] * count,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30,
                            preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert (result.returncode != 0 and diagnostic in result.stderr) if diagnostic else result.returncode == 0, result
print('directory null/UAF/double-close/borrow checks: PASS (11 paths)')
