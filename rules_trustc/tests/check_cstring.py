"""CString wrappers retain pointer, buffer and C allocation diagnostics."""
import resource
import subprocess
import sys

cases = [
    b'null pointer', b'whose lifetime has ended', None,
    b'C allocation owner destroyed without free: 2 byte(s)',
    b'Error: Index out of bound', b'Cannot free ',
    b'null pointer', b'whose lifetime has ended',
    b'Failed to immut _Borrow because has been mut borrowed',
]
for count, diagnostic in enumerate(cases, 1):
    result = subprocess.run(
        [sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        timeout=30, preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
    if diagnostic is None:
        # 无 NUL 不再报错：整段缓冲视图，长度 2。
        assert result.returncode == 0, result
    else:
        assert result.returncode != 0 and diagnostic in result.stderr, result
print('cstring null/UAF/unterminated-view/leak/writeback/free/compare checks: PASS (9 paths)')
