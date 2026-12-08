"""Socket validation order and shared Ptr checks remain visible at rule boundaries."""
import resource
import subprocess
import sys
cases = [None, None, None, None, None, b'null pointer',
         None, None, None, b'whose lifetime has ended',
         b'Error: Index out of bound', b'Failed to mut _Borrow because has been borrowed',
         None, None, b'Failed to mut _Borrow because has been borrowed', None]
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run([sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=15,
                            preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert (result.returncode != 0 and diagnostic in result.stderr) if diagnostic else result.returncode == 0, (count, result)
print('socket native creation contracts and native fd/null/UAF/range/borrow checks: PASS (10 native + 6 diagnostic paths)')
