"""Stream and formatter wrappers keep the current Ptr/RefCell diagnostics."""
import resource
import subprocess
import sys

cases = [
    b'null pointer',
    b'whose lifetime has ended',
    b'Failed to immut _Borrow because has been mut borrowed',
    b'whose lifetime has ended',     # alias after a heap stream is closed
    b'ub: closed stdio stream',  # fflush after a failed reopen
    b'ub: closed stdio stream',  # closed standard stream retains its root
    b'whose lifetime has ended',     # fclose returned EOF but consumed the stream
]
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run(
        [sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        timeout=30, preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    assert result.returncode != 0 and diagnostic in result.stderr, result
print(f'stdio lifetime and borrow checks: PASS ({len(cases)} paths)')
