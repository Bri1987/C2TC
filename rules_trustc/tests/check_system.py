"""Preserve native borrowing and upstream explicit ioctl rejection."""
import resource
import subprocess
import sys

cases = [b'null pointer', b'whose lifetime has ended',
         b'Failed to immut _Borrow because has been mut borrowed', b'Cannot free ',
         b'ioctl is not supported in the refcount model (fd=-9, request=18446744073709551615, varargs=2)',
         b'whose lifetime has ended', b'Failed to immut _Borrow because has been mut borrowed', None]
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run([sys.argv[1]] + ['probe'] * count,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30,
                            preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert (result.returncode != 0 and diagnostic in result.stderr) if diagnostic else result.returncode == 0, result
print('system interfaces null/UAF/borrow/literal/ioctl rejection/view: PASS (8 paths)')
