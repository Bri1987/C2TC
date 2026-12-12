ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
TRUSTC_CLANG ?= $(ROOT)/../llvm-project/build/bin/clang
LIBTC ?= $(ROOT)/../llvm-project/libtc
PYTHON ?= python3
CFLAGS ?= -g -O0
override CFLAGS += -I"$(ROOT)/libc2tc-macros/include" \
    -I"$(LIBTC)/src/raw_table" -I"$(LIBTC)/src/hash" -I"$(LIBTC)/src/result"
RUNTIME_SOURCES := "$(ROOT)/libc2tc/src/field.tc" "$(ROOT)/libc2tc/src/heap_owner.tc" \
    "$(ROOT)/libc2tc/src/reinterpret.tc" "$(ROOT)/libc2tc/src/void.tc" \
    "$(LIBTC)/src/raw_table/raw_table.tc" "$(LIBTC)/src/hash/sip.tc"
STDIO_RUNTIME_SOURCES := $(RUNTIME_SOURCES) \
    "$(ROOT)/libc2tc/src/alloc.tc" "$(ROOT)/libc2tc/src/compat.tc" \
    "$(ROOT)/libc2tc/src/static_storage.tc" "$(ROOT)/libc2tc/src/io.tc" \
    "$(ROOT)/libc2tc/src/vsnprintf.tc" "$(ROOT)/libc2tc/src/va_args.tc" \
    "$(ROOT)/rules_trustc/stdio/shim.tc" "$(ROOT)/rules_trustc/stdio/tgt_refcount.tc"
OUT := $(ROOT)/build/rules-stage1
RULES_IR_DIR ?= $(ROOT)/build-trustc/rules_trustc
export RULES_IR_DIR

.PHONY: check check-basic
check: check-basic check-types check-errno check-builtin check-signal check-cstdlib check-cstring check-stdio check-fd check-fd-native check-wait check-time-core check-strftime check-records check-dirent check-system check-attributes check-addresses check-queries check-socket

check-basic:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/basic.tc" \
		$(RUNTIME_SOURCES) \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -lm -o "$(OUT)/basic"
	"$(OUT)/basic"
	@echo 'assert/math native targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_assert.py" "$(OUT)/basic"

.PHONY: check-types
check-types:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/type_defaults.py" "$(OUT)/type_defaults.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(OUT)/type_defaults.tc" $(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/static_storage.tc" "$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(OUT)/type_defaults"
	"$(OUT)/type_defaults"
	@echo 'builtin/C size type defaults: PASS'

.PHONY: check-errno
check-errno:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/errno.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" "$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(OUT)/errno"
	"$(OUT)/errno"
	@echo 'errno rule targets: PASS'

.PHONY: check-builtin
check-builtin:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/builtin.tc" \
		"$(ROOT)/rules_trustc/builtin/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread -lm -o "$(OUT)/builtin"
	"$(OUT)/builtin"
	@echo 'builtin target arithmetic/copy: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_builtin.py" "$(OUT)/builtin"

.PHONY: check-signal
check-signal:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" \
		"$(ROOT)/rules_trustc/tests/signal.tc" \
		-o "$(OUT)/signal"
	"$(OUT)/signal"
	@echo 'signal raw query target: PASS'

.PHONY: check-cstdlib
check-cstdlib:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/cstdlib.tc" \
		"$(ROOT)/rules_trustc/cstdlib/tgt_refcount.tc" \
		"$(ROOT)/libc2tc/src/alloc.tc" "$(ROOT)/libc2tc/src/compat.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/static_storage.tc" "$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(OUT)/cstdlib"
	"$(OUT)/cstdlib"
	@echo 'cstdlib allocation/sort/environment/path targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_cstdlib.py" "$(OUT)/cstdlib"

.PHONY: check-cstring
check-cstring:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/cstring.tc" "$(ROOT)/rules_trustc/tests/cstring_shim.c" \
		"$(ROOT)/rules_trustc/cstring/tgt_refcount.tc" \
		"$(ROOT)/libc2tc/src/alloc.tc" "$(ROOT)/libc2tc/src/compat.tc" $(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/static_storage.tc" "$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-Wl,--wrap=strerror_r -Wl,--wrap=tolower -lpthread -o "$(OUT)/cstring"
	"$(OUT)/cstring"
	@echo 'cstring search/memory/error/raw targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_cstring.py" "$(OUT)/cstring"

.PHONY: check-stdio
check-stdio:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/stdio.tc" \
		$(STDIO_RUNTIME_SOURCES) \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread -lm -o "$(OUT)/stdio"
	"$(OUT)/stdio"
	@echo 'stdio stream/format/native-fd/raw targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_stdio.py" "$(OUT)/stdio"

.PHONY: check-fd
check-fd:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/fd.tc" \
		"$(ROOT)/rules_trustc/fcntl/tgt_refcount.tc" "$(ROOT)/rules_trustc/unistd/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" "$(ROOT)/libc2tc/src/va_args.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread -o "$(OUT)/fd"
	"$(OUT)/fd"
	@echo 'fcntl/unistd file/pipe/native-fd/raw targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_fd.py" "$(OUT)/fd"

# 原生 fd 与受检缓冲/集合可以混用，不要求先进入自定义资源登记表。
.PHONY: check-fd-native
check-fd-native:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" -I"$(ROOT)/libc2tc-macros/include" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/fd_native_contract.tc" \
		"$(ROOT)/rules_trustc/unistd/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/poll/tgt_refcount.tc" "$(ROOT)/rules_trustc/poll/shim.tc" \
		"$(ROOT)/rules_trustc/select/tgt_refcount.tc" \
		$(STDIO_RUNTIME_SOURCES) "$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -lm -o "$(OUT)/fd_native_contract"
	"$(OUT)/fd_native_contract"
	@echo 'native fd/EBADF/POLLNVAL with checked buffers and sets: PASS'

.PHONY: check-wait
check-wait:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/wait_defaults.py" "$(OUT)/wait_defaults.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/wait.tc" "$(OUT)/wait_defaults.tc" "$(ROOT)/rules_trustc/tests/wait_interrupt.c" \
		"$(ROOT)/rules_trustc/unistd/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/poll/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/select/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/eventfd/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/rules_trustc/poll/shim.tc" "$(ROOT)/rules_trustc/time/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread -o "$(OUT)/wait"
	"$(OUT)/wait"
	@echo 'poll/select/eventfd native descriptors and checked writeback: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_wait.py" "$(OUT)/wait"

.PHONY: check-time-core
check-time-core:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/time_defaults.py" "$(OUT)/time_defaults.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/time_core.tc" "$(OUT)/time_defaults.tc" \
		"$(ROOT)/rules_trustc/time/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" "$(ROOT)/rules_trustc/time/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread -o "$(OUT)/time_core"
	"$(OUT)/time_core"
	@echo 'time clocks/calendar/range/utimes/ABI targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_time_core.py" "$(OUT)/time_core"

.PHONY: check-strftime
check-strftime:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/strftime_cases.py" "$(OUT)/strftime_cases.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" -I"$(ROOT)/rules_trustc/tests" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/strftime.tc" "$(OUT)/strftime_cases.tc" \
		"$(ROOT)/rules_trustc/time/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" "$(ROOT)/rules_trustc/time/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread -o "$(OUT)/strftime"
	"$(OUT)/strftime"
	@echo 'strftime native fields/format/bytes/writeback: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_strftime.py" "$(OUT)/strftime"

.PHONY: check-records
check-records:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/records_defaults.py" "$(OUT)/records_defaults.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/records.tc" "$(OUT)/records_defaults.tc" "$(ROOT)/rules_trustc/tests/pwd_query_shim.c" \
		"$(ROOT)/rules_trustc/stat/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/pwd/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/rules_trustc/stat/shim.tc" "$(ROOT)/rules_trustc/time/shim.tc" "$(ROOT)/rules_trustc/pwd/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread \
		-Wl,--wrap=getpwuid_r -Wl,--wrap=getpwuid -o "$(OUT)/records"
	"$(OUT)/records"
	@echo 'stat/passwd fields/lookup/aliases/raw targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_records.py" "$(OUT)/records"

.PHONY: check-dirent
check-dirent:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/directory_defaults.py" "$(OUT)/directory_defaults.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/directory.tc" "$(OUT)/directory_defaults.tc" \
		"$(ROOT)/rules_trustc/dirent/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" "$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/rules_trustc/dirent/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread -o "$(OUT)/directory"
	"$(OUT)/directory"
	@echo 'directory live-stream/entries/raw targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_directory.py" "$(OUT)/directory"

.PHONY: check-system
check-system:
	@mkdir -p "$(OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/system.tc" \
		"$(ROOT)/rules_trustc/ioctl/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/locale/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/net_if/tgt_refcount.tc" \
		"$(ROOT)/libc2tc/src/va_args.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" "$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread -o "$(OUT)/system"
	"$(OUT)/system"
	@echo 'fnmatch/locale/interface-index/native ioctl: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_system.py" "$(OUT)/system"

.PHONY: check-attributes
check-attributes:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/attributes_defaults.py" "$(OUT)/attributes_defaults.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/attributes.tc" "$(OUT)/attributes_defaults.tc" "$(ROOT)/rules_trustc/tests/attributes_shim.c" \
		"$(ROOT)/rules_trustc/termios/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/xattr/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" "$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/rules_trustc/termios/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread \
		-Wl,--wrap=tcgetattr -Wl,--wrap=tcsetattr -Wl,--wrap=fsetxattr -o "$(OUT)/attributes"
	"$(OUT)/attributes"
	@echo 'termios private-PTY and xattr registered-fd contracts: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_attributes.py" "$(OUT)/attributes"

.PHONY: check-addresses
check-addresses:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/addresses_defaults.py" "$(OUT)/addresses_defaults.tc"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/addresses_cases.py" "$(OUT)/addresses_cases.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/addresses.tc" "$(OUT)/addresses_defaults.tc" "$(OUT)/addresses_cases.tc" \
		"$(ROOT)/rules_trustc/arpa_inet/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" "$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/rules_trustc/ip/shim.tc" \
		"$(ROOT)/rules_trustc/socket/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread -o "$(OUT)/addresses"
	"$(OUT)/addresses"
	@echo 'IP parsing/display/records/overlap/raw targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_addresses.py" "$(OUT)/addresses"

.PHONY: check-queries
check-queries:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/queries_defaults.py" "$(OUT)/queries_defaults.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/queries.tc" "$(OUT)/queries_defaults.tc" "$(ROOT)/rules_trustc/tests/queries_shim.c" \
		"$(ROOT)/rules_trustc/ifaddrs/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/netdb/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" "$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/rules_trustc/ip/shim.tc" \
		"$(ROOT)/rules_trustc/socket/shim.tc" \
		"$(ROOT)/rules_trustc/ifaddrs/shim.tc" "$(ROOT)/rules_trustc/netdb/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread \
		-Wl,--wrap=getifaddrs -Wl,--wrap=freeifaddrs -Wl,--wrap=getaddrinfo -Wl,--wrap=freeaddrinfo -o "$(OUT)/queries"
	"$(OUT)/queries"
	@echo 'interface/DNS snapshots/lists/filtering/raw targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_queries.py" "$(OUT)/queries"

.PHONY: check-socket
check-socket:
	@mkdir -p "$(OUT)"
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/socket_defaults.py" "$(OUT)/socket_defaults.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc/src" \
		-I"$(LIBTC)/src" -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/vec" \
		-I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/rules_trustc/tests/socket.tc" "$(OUT)/socket_defaults.tc" "$(ROOT)/rules_trustc/tests/socket_shim.c" \
		"$(ROOT)/rules_trustc/socket/tgt_refcount.tc" \
		"$(ROOT)/rules_trustc/unistd/tgt_refcount.tc" \
		$(RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/compat.tc" "$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/rules_trustc/ip/shim.tc" \
		"$(ROOT)/rules_trustc/socket/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread \
		-Wl,--wrap=send -Wl,--wrap=recv -Wl,--wrap=sendto -Wl,--wrap=recvfrom \
		-Wl,--wrap=getsockname -Wl,--wrap=getpeername -Wl,--wrap=getsockopt -o "$(OUT)/socket"
	"$(OUT)/socket"
	@echo 'socket pairs/TCP/UDP/options/alias/order/raw targets: PASS'
	"$(PYTHON)" "$(ROOT)/rules_trustc/tests/check_socket.py" "$(OUT)/socket"
