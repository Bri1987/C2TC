"""Run the small error-path probe once per case, without rebuilding it."""
import pathlib
import resource
import subprocess
import sys

binary = pathlib.Path(sys.argv[1]).resolve()
out = binary.parent
resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
cases = (
    ('null', 'null pointer'),
    ('stack-lifetime', 'whose lifetime has ended'),
    ('heap-uaf', 'whose lifetime has ended'),
    ('bounds', 'Error: Index out of bound'),
    ('double-delete', 'has expired or is still in use'),
    ('borrow-conflict', 'Failed to mut _Borrow because has been borrowed'),
    ('stack-vec-delete', 'does not identify a heap allocation'),
    ('delete-live-guard', 'has expired or is still in use'),
    ('indexed-slot-null', 'null pointer'),
    ('indexed-slot-dangling', 'whose lifetime has ended'),
    ('indexed-slot-bounds', 'Error: Index out of bound'),
    ('indexed-target-write-conflict', 'Failed to immut _Borrow because has been mut borrowed'),
    ('indexed-slot-write-conflict', 'Failed to immut _Borrow because has been mut borrowed'),
    ('array-write-bounds', 'Error: Index out of bound'),
    ('array-write-conflict', 'Failed to mut _Borrow because has been borrowed'),
)
if len(sys.argv) == 3 and sys.argv[2] == 'borrow-contract':
    cases = (
        ('native-write-conflict', 'Failed to mut _Borrow', 'write'),
        ('native-read-conflict', 'Failed to immut _Borrow', 'read', 'conflict'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'extern-boundary':
    cases = (
        ('extern-before-begin', 'native boundary borrow group has not begun'),
        ('extern-write-on-read-lease', 'native boundary borrow is not available'),
        ('extern-repeat-begin', 'native boundary borrow group is already active'),
        ('extern-register-after-begin', 'native boundary borrow group is already active'),
        ('extern-cached-before-begin', 'native boundary borrow group has not begun'),
        ('extern-native-span-bounds', 'out of bounds for this native buffer'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'access':
    cases = (
        ('access-null', 'null pointer', 'n'),
        ('access-dangling', 'whose lifetime has ended', 'd'),
        ('access-read-dangling', 'whose lifetime has ended', 'D'),
        ('access-write-while-read', 'Failed to mut _Borrow', 'r'),
        ('access-read-while-write', 'Failed to immut _Borrow', 'w'),
        ('access-free-active', 'Cannot free ', 'f'),
        ('access-bounds', 'Index out of bound', 'o'),
        ('access-single-offset', 'offset is out of bounds', 'i'),
        ('access-snapshot-free-before-writeback', 'Cannot free ', 's'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'heap-owner-registry':
    cases = (
        ('heap-owner-registry-reentry', 'Failed to mut _Borrow'),
        ('heap-owner-cleanup-reentry', 'C allocation owner cleanup during registry access'),
        ('heap-owner-small-pool-duplicate', 'ub: duplicate heap allocation'),
        ('heap-owner-consumed-reinsert', 'ub: invalid heap allocation owner'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'field':
    cases = (
        ('field-stack-lifetime', 'whose lifetime has ended'),
        ('field-heap-uaf', 'whose lifetime has ended'),
        ('field-root-borrow', 'Failed to mut _Borrow because has been borrowed'),
        ('field-mut-borrow', 'Failed to immut _Borrow because has been mut borrowed'),
        ('field-wrong-type', 'Cannot access a field at this offset with the requested type.'),
        ('field-invalid-offset', 'Cannot access a field at this offset with the requested type.'),
        ('field-array-bounds', 'Error: Index out of bound'),
        ('field-delete', 'does not identify a heap allocation'),
        ('field-zero-record-stride', 'nonzero record stride'),
        ('native-field-read-bounds', 'Error: Index out of bound'),
        ('native-field-write-bounds', 'Error: Index out of bound'),
        ('native-field-borrow-conflict', 'Failed to mut _Borrow because has been borrowed'),
        ('shared-field-first-after-delete', 'whose lifetime has ended'),
        ('shared-field-second-after-delete', 'whose lifetime has ended'),
        ('vec-field-read-after-shrink', 'Error: Index out of bound'),
        ('vec-field-write-after-shrink', 'Error: Index out of bound'),
        ('adjacent-array-one-past-read', 'Error: Index out of bound'),
        ('adjacent-array-before-begin-write', 'Error: Index out of bound'),
        ('adjacent-array-byte-one-past-read', 'Read is out of bounds'),
        ('adjacent-array-byte-before-begin-write', 'Read is out of bounds'),
        ('nested-coordinates-byte-one-past-read', 'Read is out of bounds'),
        ('nested-coordinates-byte-before-begin-write', 'Read is out of bounds'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'callbacks':
    cases = (
        ('callback-write-while-read', 'Failed to mut _Borrow because has been borrowed'),
        ('callback-read-while-write', 'Failed to immut _Borrow because has been mut borrowed'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'library-callbacks':
    cases = (
        ('string-void-callback-write', 'Failed to mut _Borrow because has been borrowed', 's'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'time':
    cases = (
        ('tm-encode-UNSUPPORTED', 'ByteRepr'),
        ('tm-decode-UNSUPPORTED', 'ByteRepr'),
        ('timespec-field-uaf', 'whose lifetime has ended'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'termios':
    cases = (
        ('termios-array-bounds', 'Error: Index out of bound'),
        ('termios-oversized-array', 'Error: Index out of bound'),
        ('termios-array-field-uaf', 'whose lifetime has ended'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'pwd':
    cases = (
        ('passwd-shared-name-uaf', 'whose lifetime has ended'),
        ('passwd-encode-UNSUPPORTED', 'ByteRepr'),
        ('passwd-decode-UNSUPPORTED', 'ByteRepr'),
        ('passwd-field-uaf', 'whose lifetime has ended'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'select':
    cases = (
        ('select-borrow-conflict', 'Failed to mut _Borrow because has been borrowed'),
        ('select-byte-repr-UNSUPPORTED', 'ByteRepr'),
        ('select-native-bit-bounds', 'ub: fd_set bit index out of bounds'),
        ('select-native-set-capacity', 'ub: select fd_set capacity exceeded'),
        ('select-negative-bit-index', 'ub: fd_set bit index out of bounds'),
        ('select-read-bit-bounds', 'ub: fd_set bit index out of bounds'),
        ('select-zero-null', 'null pointer'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'stat':
    cases = (
        ('stat-short-source', 'Error: Index out of bound'),
        ('stat-field-uaf', 'whose lifetime has ended'),
        ('stat-short-target', 'Error: Index out of bound'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'poll':
    cases = (
        ('poll-field-uaf', 'whose lifetime has ended'),
        ('poll-field-borrow', 'Failed to immut _Borrow because has been mut borrowed'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'nested':
    cases = (
        ('nested-stack-lifetime', 'whose lifetime has ended'),
        ('nested-heap-uaf', 'whose lifetime has ended'),
        ('nested-read-write', 'Failed to mut _Borrow because has been borrowed'),
        ('nested-write-read', 'Failed to immut _Borrow because has been mut borrowed'),
        ('nested-container-bounds', 'Error: Index out of bound'),
        ('nested-single-bounds', 'Error: Index out of bound'),
        ('nested-delete', 'Cannot free this projected field or buffer independently.'),
        ('place-bounds', 'Error: Index out of bound'),
        ('place-borrow-conflict', 'Failed to mut _Borrow because has been borrowed'),
        ('place-heap-uaf', 'whose lifetime has ended'),
        ('nested-wrong-type', 'Cannot access a field at this offset with the requested type.'),
        ('nested-delete-live-guard', 'Cannot free an allocation that has expired or is still in use.'),
        ('place-mut-read-conflict', 'Failed to immut _Borrow because has been mut borrowed'),
        ('place-stack-lifetime', 'whose lifetime has ended'),
        ('nested-replaced-container-bounds', 'Error: Index out of bound'),
        ('nested-shrunk-vector-read', 'Error: Index out of bound'),
        ('nested-shrunk-vector-repr-write', 'Error: Index out of bound'),
        ('nested-shrunk-vector-length', 'Error: Index out of bound'),
        ('nested-shared-record-wrong-type', 'Cannot access a field at this offset with the requested type.'),
        ('nested-shared-record-dangling-source', 'whose lifetime has ended'),
        ('nested-fixed-array-sibling-boundary', 'Error: Index out of bound'),
        ('nested-inner-array-sibling-boundary', 'Error: Index out of bound'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'original':
    cases = (
        ('original-dangling-length', 'whose lifetime has ended'),
        ('original-read-bounds', 'Error: Index out of bound'),
        ('original-write-overflow', 'Error: Index out of bound'),
        ('original-read-write', 'Failed to mut _Borrow because has been borrowed'),
        ('original-write-read', 'Failed to immut _Borrow because has been mut borrowed'),
        ('original-stack-delete', 'was not allocated on the heap'),
        ('original-heap-uaf', 'whose lifetime has ended'),
        ('original-double-delete', 'Cannot free an allocation that has expired or is still in use.'),
        ('original-missing-encoder', 'has no encoder for this output'),
        ('original-wrong-repr-type', 'The byte representation does not match the requested type.'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'projected':
    cases = (
        ('projected-dangling-length', 'whose lifetime has ended'),
        ('projected-heap-uaf', 'whose lifetime has ended'),
        ('projected-read-write', 'Failed to mut _Borrow because has been borrowed'),
        ('projected-write-read', 'Failed to immut _Borrow because has been mut borrowed'),
        ('projected-read-bounds', 'Error: Index out of bound'),
        ('projected-write-overflow', 'Error: Index out of bound'),
        ('projected-invalid-delete', 'Cannot free this projected field or buffer independently.'),
        ('projected-field-uaf', 'whose lifetime has ended'),
        ('projected-field-delete', 'Cannot free a field independently of its containing object.'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'reinterpret':
    cases = (
        ('reinterpret-stack-lifetime', 'whose lifetime has ended', 'd'),
        ('reinterpret-bounds', 'Read is out of bounds', 'o'),
        ('reinterpret-borrow-conflict', 'Failed to mut _Borrow because has been borrowed', 'm'),
        ('reinterpret-stack-delete', 'Cannot free storage that was not allocated on the heap.', 's'),
        ('reinterpret-heap-uaf', 'whose lifetime has ended', 'h'),
        ('reinterpret-interior-delete', 'nonzero allocation offset', 'i'),
        ('reinterpret-double-delete', 'Cannot free an allocation that has expired or is still in use.', 'f'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'reinterpreted-callbacks':
    cases = (
        ('snapshot-write-while-read', 'Failed to mut _Borrow because has been borrowed', 'r'),
        ('snapshot-read-while-write', 'Failed to immut _Borrow because has been mut borrowed', 'w'),
        ('snapshot-freed-before-writeback', 'Cannot free an allocation that has expired or is still in use.', 'f'),
        ('snapshot-offset-bounds', 'Read is out of bounds', 'o'),
        ('native-byte-write-while-mut-borrowed', 'Failed to immut _Borrow because has been mut borrowed', 'v'),
        ('native-byte-write-out-of-bounds', 'Read is out of bounds', 'b'),
        ('native-byte-custom-source-missing-encoder', 'The byte representation has no encoder for this output.', 'e'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'net-records':
    cases = (
        ('ifaddrs-child-uaf', 'whose lifetime has ended'),
        ('addrinfo-node-uaf', 'whose lifetime has ended'),
        ('ifaddrs-field-uaf', 'whose lifetime has ended'),
        ('ifaddrs-field-borrow', 'Failed to immut _Borrow because has been mut borrowed'),
        ('ifaddrs-field-type', 'field'),
        ('ifaddrs-field-delete', 'Cannot free '),
        ('ifaddrs-encode-UNSUPPORTED', 'ByteRepr'),
        ('addrinfo-encode-UNSUPPORTED', 'ByteRepr'),
        ('ifaddrs-decode-UNSUPPORTED', 'ByteRepr'),
        ('addrinfo-decode-UNSUPPORTED', 'ByteRepr'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'socket-options':
    cases = (
        ('socket-option-zero-length-native-error', None),
        ('socket-option-null-native-error', None),
        ('socket-option-value-uaf', 'whose lifetime has ended'),
        ('socket-option-bad-fd', None),
        ('socket-option-value-borrow', 'Failed to immut _Borrow because has been mut borrowed'),
        ('socket-option-value-capacity', 'The requested slice extends beyond the byte view.'),
        ('socket-option-zero-expired', None),
        ('socket-option-zero-borrowed', None),
        ('socket-option-get-zero-expired', None),
        ('socket-option-get-capacity', 'The requested slice extends beyond the byte view.'),
        ('socket-option-get-length-uaf', 'whose lifetime has ended'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'socket':
    cases = (
        ('socket-wrong-repr-type', 'byte representation'),
        ('socket-nested-field-uaf', 'whose lifetime has ended'),
        ('socket-nested-borrow', 'Failed to mut _Borrow because has been borrowed'),
        ('socket-nested-bounds', 'Error: Index out of bound'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'ip':
    cases = (
        ('ip-oversized-ipv6', 'Error: Index out of bound'),
        ('ip-wrong-repr-type', 'byte representation'),
        ('ip-view-uaf', 'whose lifetime has ended'),
        ('ip-view-write-conflict', 'Failed to mut _Borrow because has been borrowed'),
        ('ip-view-read-conflict', 'Failed to immut _Borrow because has been mut borrowed'),
        ('ip-view-bounds', 'Read is out of bounds'),
        ('ip-field-delete', 'Cannot free '),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'dirent':
    cases = (
        ('dirent-name-bounds', 'Error: Index out of bound'),
        ('dirent-field-uaf', 'whose lifetime has ended'),
        ('dirent-read-write-conflict', 'Failed to mut _Borrow because has been borrowed'),
        ('dirent-write-read-conflict', 'Failed to immut _Borrow because has been mut borrowed'),
        ('dirent-field-type', 'field'),
        ('dirent-record-prefix', 'Error: Index out of bound'),
        ('dirent-field-delete', 'Cannot free '),
        ('dirent-cdir-byte-UNSUPPORTED', 'ByteRepr'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'entry':
    cases = (
        ('entry-expired-array', 'whose lifetime has ended'),
        ('entry-expired-string', 'whose lifetime has ended'),
        ('entry-array-bounds', 'Error: Index out of bound'),
        ('entry-string-bounds', 'Error: Index out of bound'),
        ('entry-invalid-delete', 'Cannot free '),
        ('entry-shared-buffer-borrow', 'Failed to mut _Borrow because has been borrowed'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'io':
    cases = (
        ('io-null-buffer', 'null pointer'),
        ('io-null-stream', 'null pointer'),
        ('io-dangling-stream', 'whose lifetime has ended'),
        ('io-shared-stream-pointer', None),
        ('io-source-borrow-conflict', 'Failed to immut _Borrow because has been mut borrowed'),
        ('io-target-borrow-conflict', 'Failed to mut _Borrow because has been borrowed'),
        ('io-buffer-bounds', 'Error: Index out of bound'),
        ('io-byte-capacity-overflow', 'ub: byte length overflow'),
        ('io-buffer-before-stream', 'Error: Index out of bound'),
        ('io-invalid-whence', None),
        ('io-invalid-mode', None),
        ('io-read-close-conflict', 'Failed to mut _Borrow because has been borrowed'),
        ('io-read-reopen-conflict', 'Failed to mut _Borrow because has been borrowed'),
        ('io-write-close-conflict', 'Failed to mut _Borrow because has been borrowed'),
        ('io-write-reopen-conflict', 'Failed to mut _Borrow because has been borrowed'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'format':
    cases = (
        ('format-incomplete', 'format_c: cannot parse format'),
        ('format-missing', 'Error: Index out of bound'),
        ('format-integer-type', 'integer conversion expects an integer argument'),
        ('format-string-type', '%s expects a string argument'),
        ('format-raw-string-type', '%s expects a string argument'),
        ('format-raw-decimal-type', 'integer conversion expects an integer argument'),
        ('format-unsigned-float', None),
        ('format-dynamic-width', 'format_c: cannot format'),
        ('format-dynamic-float-width', 'format_c: cannot format'),
        ('format-dangling-string', 'whose lifetime has ended'),
        ('format-parse-before-access', 'format_c: cannot parse format'),
        ('format-record-type', 'integer conversion expects an integer argument'),
        ('format-object-pointer-UNSUPPORTED', 'ByteRepr'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'compat':
    cases = (
        ('errno-thread-uaf', 'whose lifetime has ended'),
        ('errno-delete', 'Cannot free '),
        ('errno-read-write', 'Failed to mut _Borrow because has been borrowed'),
        ('errno-write-read', 'Failed to immut _Borrow because has been mut borrowed'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'cstr-bytes':
    cases = (
        ('cbytes-read-reenter-write', 'Failed to mut _Borrow because has been borrowed'),
        ('cbytes-mut-read', 'Failed to immut _Borrow because has been mut borrowed'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'literals':
    cases = (
        ('literal-delete', 'Cannot free '),
        ('literal-bounds', 'Error: Index out of bound'),
        ('literal-thread-uaf', 'whose lifetime has ended'),
        ('literal-wide-thread-uaf', 'whose lifetime has ended'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'static-storage':
    cases = (
        ('static-before-declaration', 'static storage: object accessed before declaration'),
        ('static-recursive-init', 'static storage: recursive initialization'),
        ('static-unpublished', 'static storage: unavailable object'),
        ('static-wrong-type', 'static storage: owner type mismatch'),
        ('static-publish-twice', 'static storage: owner published twice'),
        ('static-complete-twice', 'static storage: invalid initialization completion'),
        ('static-cache-exit', None),
        ('static-publish-wrong-type', 'static storage: owner type mismatch'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'va-args':
    cases = (
        ('va-integer-kind', None),
        ('va-unsigned-as-float', None),
        ('va-pointer-kind', 'null pointer'),
        ('va-address-kind', None),
        ('va-record-type', 'VaArgGet: record type mismatch'),
        ('va-record-kind', 'VaArgGet: expected record'),
        ('va-empty-cursor', 'Error: Index out of bound'),
        ('va-cursor-uaf', 'whose lifetime has ended'),
        ('va-root-borrow', 'Failed to immut _Borrow because has been mut borrowed'),
        ('va-raw-kind', None),
        ('va-raw-address-kind', None),
        ('va-pointee-uaf', 'whose lifetime has ended'),
        ('va-end-cursor', 'Error: Index out of bound'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'cstr':
    cases = (
        ('cstr-null', 'null pointer'),
        ('cstr-dangling', 'whose lifetime has ended'),
        ('cstr-unterminated', None),
        ('cstr-empty-allocation', None),
        ('cstr-view-unterminated', 'Read is out of bounds'),
        ('cstr-empty-root-callback-write', 'Failed to mut _Borrow because has been borrowed'),
        ('cstr-root-mut-read', 'Failed to immut _Borrow because has been mut borrowed'),
        ('cstr-nested-mut-read', 'Failed to immut _Borrow because has been mut borrowed'),
        ('strdup-empty-missing-free', 'C allocation owner destroyed without free: 1 byte(s)'),
        ('strdup-uaf', 'whose lifetime has ended'),
        ('strdup-double-free', 'Cannot free an allocation that has expired or is still in use.'),
        ('cstr-view-free-during-read', 'Cannot free an allocation that has expired or is still in use.'),
        ('cstr-view-write-during-read', 'Failed to mut _Borrow because has been borrowed'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'slice-views':
    cases = (
        ('slice-root-read-reenter-write', 'Failed to mut _Borrow because has been borrowed'),
        ('slice-root-write-reenter-read', 'Failed to immut _Borrow because has been mut borrowed'),
        ('slice-field-vec-bounds', 'Index out of bound'),
        ('slice-nested-bounds', 'Index out of bound'),
        ('slice-single-field-bounds', 'Index out of bound'),
        ('slice-view-free-during-write', 'Cannot free an allocation that has expired or is still in use.'),
        ('slice-empty-view-free-during-write', 'Cannot free an allocation that has expired or is still in use.'),
        ('slice-empty-view-read-borrow', 'Failed to immut _Borrow because has been mut borrowed'),
        ('slice-empty-view-write-borrow', 'Failed to mut _Borrow because has been borrowed'),
        ('slice-view-free-during-read', 'Cannot free an allocation that has expired or is still in use.'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'native-slice-ranges':
    cases = (
        ('native-bytes-read-bounds', 'Index out of bound', 'r'),
        ('native-bytes-write-bounds', 'Index out of bound', 'w'),
        ('native-bytes-offset-overflow', 'Index out of bound', 'o'),
        ('native-slice-negative-offset', 'Index out of bound', 'p'),
        ('native-slice-length-overflow', 'Index out of bound', 'l'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'security-alloc':
    cases = (
        ('L01-error-path-leak', 'C allocation owner destroyed without free: 256 byte(s)', 'l'),
        ('T01-ticket-uaf', 'whose lifetime has ended', 't'),
        ('L02-stack-payload-leak', 'C allocation owner destroyed without free: 32 byte(s)', 's'),
        ('L02-heap-normal-UNSUPPORTED', 'byte reinterpretation requires ByteRepr operations', 'h'),
        ('L02-heap-bug-UNSUPPORTED', 'byte reinterpretation requires ByteRepr operations', 'b'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'alloc':
    cases = (
        ('c-owner-missing-free', 'C allocation owner destroyed without free: 13 byte(s)'),
        ('c-i8-owner-missing-free', 'C allocation owner destroyed without free: 2 byte(s)'),
        ('c-double-free', 'Cannot free an allocation that has expired or is still in use.'),
        ('c-free-live-guard', 'Cannot free an allocation that has expired or is still in use.'),
        ('c-i8-uaf', 'whose lifetime has ended'),
        ('c-realloc-old-alias', 'whose lifetime has ended'),
        ('c-interior-free', 'Cannot free a pointer with a nonzero allocation offset.'),
        ('c-zero-sized-missing-free', 'C allocation owner destroyed without free: 0 byte(s)'),
        ('c-grown-owner-missing-free', 'C allocation owner destroyed without free: 13 byte(s)'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'alloc-dangling':
    cases = (('c-u8-uaf', 'whose lifetime has ended'),)
elif len(sys.argv) == 3 and sys.argv[2] == 'byte-memory':
    cases = (
        ('memset-bounds', 'Error: Index out of bound', 'm'),
        ('memcpy-bounds', 'offset is out of bounds', 'c'),
        ('memcmp-bounds', 'offset is out of bounds', 'q'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'bulk-set':
    cases = (
        ('set-null', 'null pointer', 'n'),
        ('set-uaf', 'whose lifetime has ended', 'u'),
        ('set-bounds', 'Error: Index out of bound', 'b'),
        ('set-shared-borrow', 'Failed to mut _Borrow because has been borrowed', 'r'),
        ('set-mut-borrow', 'Failed to mut _Borrow because has been borrowed', 'w'),
        ('set-view-bounds', 'Error: Index out of bound: len is 4 but index is 5', 'v'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'bulk-copy':
    cases = (
        # 逐元素访问直接由实际容器的原生索引拒绝越界。
        ('copy-source-bounds', 'Error: Index out of bound', 's'),
        ('copy-target-bounds', 'Error: Index out of bound', 'd'),
        ('copy-offset-source-bounds', 'Error: Index out of bound', 'a'),
        ('copy-offset-target-bounds', 'Error: Index out of bound', 'b'),
        ('compare-offset-bounds', 'Error: Index out of bound', 'c'),
        ('copy-source-borrow', 'Failed to immut _Borrow because has been mut borrowed', 'r'),
        ('copy-target-borrow', 'Failed to mut _Borrow because has been borrowed', 'w'),
        ('copy-source-uaf', 'whose lifetime has ended', 'u'),
        ('copy-target-uaf', 'whose lifetime has ended', 'v'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'memory':
    cases = (
        ('char-write-borrow', 'Failed to mut _Borrow because has been borrowed'),
        ('char-heap-uaf', 'whose lifetime has ended'),
        ('char-read-borrow', 'Failed to immut _Borrow because has been mut borrowed'),
        ('any-copy-null', 'null pointer'),
        ('any-set-null', 'null pointer'),
        ('any-compare-null', 'null pointer'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'any':
    cases = (
        ('any-invalid-source-repr', 'The byte representation does not match the requested type.'),
        ('any-invalid-target-repr', 'The byte representation does not match the requested type.'),
        ('any-byte-view-requires-repr', 'byte reinterpretation requires ByteRepr operations'),
        ('any-heap-uaf', 'whose lifetime has ended'),
        ('any-type-recovery-mismatch', 'ub: AnyPtr type mismatch'),
        ('any-interior-view-delete', 'Cannot free a pointer with a nonzero allocation offset.'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'any-dangling':
    cases = (('any-stack-uaf', 'whose lifetime has ended'),)
elif len(sys.argv) == 3 and sys.argv[2] == 'codecs':
    cases = (
        ('codec-partial-array', 'Error: Index out of bound'),
        ('codec-array-length', 'Error: Index out of bound'),
        ('codec-wrong-inner-type', 'The byte representation does not match the requested type.'),
        ('codec-unsupported-vec-UNSUPPORTED', 'byte reinterpretation requires ByteRepr operations'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'byte-prefix':
    cases = (
        ('scalar-short-input', 'Error: Index out of bound'),
        ('scalar-short-output', 'Error: Index out of bound'),
        ('bool-empty-input', 'Error: Index out of bound'),
        ('bool-empty-output', 'Error: Index out of bound'),
        ('erased-metadata-wrong-type', 'The byte representation does not match the requested type.'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'byte-repr-safe':
    cases = (
        ('byte-repr-short-input', 'Error: Index out of bound'),
        ('byte-repr-short-output', 'Error: Index out of bound'),
        ('byte-repr-direct-decoder-short-input', 'Error: Index out of bound'),
        ('byte-repr-direct-encoder-short-output', 'Error: Index out of bound'),
    )
elif len(sys.argv) == 3 and sys.argv[2] == 'views':
    cases = (
        ('view-shared-read-guards', None),
        ('view-source-mut-borrow', 'Failed to immut _Borrow because has been mut borrowed'),
        ('view-free-during-write-guard', 'Cannot free an allocation that has expired or is still in use.'),
        ('view-missing-record-decoder', 'has no decoder for this input'),
        ('view-field-delete', 'Cannot free a field independently of its containing object.'),
    )
elif len(sys.argv) != 2:
    sys.exit('unknown probe suite')
for count, case in enumerate(cases, 1):
    name, message = case[:2]
    args = [case[2]] if len(case) == 3 else ['case'] * count
    result = subprocess.run([str(binary)] + args, capture_output=True, text=True)
    (out / f'{name}.log').write_text(result.stdout + result.stderr)
    if message is None:
        if result.returncode != 0:
            sys.exit(f'{name}: native result assertion failed: {result.returncode}\n{result.stderr}')
        print(f'{name}: PASS (native C result/errno)')
        continue
    messages = (message,) if isinstance(message, str) else message
    if result.returncode == 0 or not any(text in result.stderr for text in messages):
        sys.exit(f'{name}: expected {message!r}, got {result.returncode}\n{result.stderr}')
    label = 'UNSUPPORTED (expected boundary)' if name.endswith('-UNSUPPORTED') else 'PASS'
    print(f'{name}: {label}')
