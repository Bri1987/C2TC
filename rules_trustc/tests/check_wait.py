"""Wait wrappers preserve the native descriptor results and checked borrow boundaries."""
import resource
import subprocess
import sys

cases = [
    b'offset is out of bounds', b'null pointer', b'whose lifetime has ended', None,
    b'Failed to mut _Borrow because has been borrowed', None,
    None, b'ub: fd_set bit index out of bounds',
]
for count, diagnostic in enumerate(cases, 1):
    def limits():
        resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
        if count == 8:
            # Linux SSH 默认软上限为 1024；本例需要真实取得 fd=FD_SETSIZE。
            soft, hard = resource.getrlimit(resource.RLIMIT_NOFILE)
            assert hard >= 1025, 'FD_SETSIZE probe needs a hard fd limit of at least 1025'
            resource.setrlimit(resource.RLIMIT_NOFILE, (max(soft, 1025), hard))
    result = subprocess.run(
        [sys.argv[1]] + ['probe'] * count, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        timeout=30, preexec_fn=limits)
    assert (result.returncode != 0 and diagnostic in result.stderr) if diagnostic else result.returncode == 0, result
print('poll/select bounds/native-fd/lifetime/borrow checks: PASS (8 paths)')
