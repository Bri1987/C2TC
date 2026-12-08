"""Queries preserve native byte extents and retain lifetime/output borrow checks."""
import resource
import subprocess
import sys
cases = [b'null pointer', b'Failed to mut _Borrow because has been borrowed',
         b'whose lifetime has ended', b'whose lifetime has ended', b'whose lifetime has ended', b'Cannot free ',
         b'null pointer', b'whose lifetime has ended', b'Failed to immut _Borrow because has been mut borrowed',
         b'whose lifetime has ended', b'Failed to mut _Borrow because has been borrowed',
         None, b'whose lifetime has ended',
         b'whose lifetime has ended', b'Cannot free ',
         None, None, b'Read is out of bounds']
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run([sys.argv[1]] + ['probe'] * count,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30,
                            preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert (result.returncode != 0 and diagnostic in result.stderr) if diagnostic else result.returncode == 0, result
print('network query output/lifetime/borrow/native-contract checks: PASS (3 native + 15 diagnostic paths)')
