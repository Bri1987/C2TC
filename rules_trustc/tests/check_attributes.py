"""Zero-length xattr skips value access; nonzero capacity and borrow errors remain."""
import resource
import subprocess
import sys

cases = [b'null pointer', b'null pointer', None,
         b'whose lifetime has ended', b'Failed to mut _Borrow because has been borrowed',
         b'Failed to immut _Borrow because has been mut borrowed',
         b'null pointer', None, None, None, b'Error: Index out of bound', None,
         None, b'null pointer', b'whose lifetime has ended',
         b'Failed to immut _Borrow because has been mut borrowed']
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run([sys.argv[1]] + ['probe'] * count,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30,
                            preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert (result.returncode != 0 and diagnostic in result.stderr) if diagnostic else result.returncode == 0, result
print('termios/xattr action/fd/lifetime/bounds/borrow checks: PASS (16 paths)')
