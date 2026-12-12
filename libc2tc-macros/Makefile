ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/..)
LIBTC ?= $(abspath $(ROOT)/../llvm-project/libtc)
TRUSTC_CLANG ?= $(abspath $(ROOT)/../llvm-project/build/bin/clang)
PYTHON ?= python3
CFLAGS ?= -g -O0
.DEFAULT_GOAL := check
INCLUDES := -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc-macros/include" -I"$(ROOT)/libc2tc/src" \
    -I"$(LIBTC)/src" -I"$(LIBTC)/src/vec" -I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" \
    -I"$(LIBTC)/src/option" -I"$(LIBTC)/src/result" -I"$(LIBTC)/src/map" \
    -I"$(LIBTC)/src/raw_table" -I"$(LIBTC)/src/hash" -I"$(LIBTC)/src/trustc_safety"
BASE_SOURCES := "$(ROOT)/libc2tc/src/field.tc" "$(ROOT)/libc2tc/src/heap_owner.tc" \
    "$(ROOT)/libc2tc/src/reinterpret.tc" \
    "$(ROOT)/libc2tc/src/void.tc" \
    "$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
    "$(LIBTC)/src/raw_table/raw_table.tc" \
    "$(LIBTC)/src/hash/sip.tc"

# 复用已有跨文件、负载析构和类型/借用检查，宏自身另验泛型记录展开。
.PHONY: check
check:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-macro-records check-va-args \
		"TRUSTC_CLANG=$(TRUSTC_CLANG)" "LIBTC=$(LIBTC)" "CFLAGS=$(CFLAGS)"
	$(MAKE) check-record "TRUSTC_CLANG=$(TRUSTC_CLANG)" "LIBTC=$(LIBTC)" "CFLAGS=$(CFLAGS)"
	$(MAKE) check-bytes "TRUSTC_CLANG=$(TRUSTC_CLANG)" "LIBTC=$(LIBTC)" "CFLAGS=$(CFLAGS)"
	$(MAKE) check-control "TRUSTC_CLANG=$(TRUSTC_CLANG)" "LIBTC=$(LIBTC)" "CFLAGS=$(CFLAGS)"
	$(MAKE) check-access "TRUSTC_CLANG=$(TRUSTC_CLANG)" "LIBTC=$(LIBTC)" "CFLAGS=$(CFLAGS)"

.PHONY: check-access
check-access:
	@mkdir -p "$(ROOT)/build/macros-access"
	"$(TRUSTC_CLANG)" $(CFLAGS) -Wno-nullability-completeness $(INCLUDES) \
		"$(ROOT)/libc2tc-macros/tests/scoped_access.tc" $(BASE_SOURCES) -pthread \
		-lm \
		-o "$(ROOT)/build/macros-access/scoped_access"
	"$(ROOT)/build/macros-access/scoped_access"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(ROOT)/build/macros-access/scoped_access" access
	@for mode in BODY INDEX; do \
		if "$(TRUSTC_CLANG)" $(CFLAGS) -Wno-nullability-completeness $(INCLUDES) \
			-DC2TC_UNSAFE_$$mode -fsyntax-only "$(ROOT)/libc2tc-macros/tests/scoped_access_invalid.tc" \
			> "$(ROOT)/build/macros-access/unsafe-$$mode.log" 2>&1; then exit 1; fi; \
		rg -q 'error:.*Unsafe' "$(ROOT)/build/macros-access/unsafe-$$mode.log" || exit 1; \
	done

.PHONY: check-record
check-record:
	@mkdir -p "$(ROOT)/build/macros-record"
	$(CXX) -std=c++17 -I"$(ROOT)/libc2tc-macros" \
		"$(ROOT)/libc2tc-macros/tests/record_generator.cpp" \
		"$(ROOT)/libc2tc-macros/generator/record.cpp" -o "$(ROOT)/build/macros-record/generator"
	"$(ROOT)/build/macros-record/generator" > "$(ROOT)/build/macros-record/reordered.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -Wno-nullability-completeness $(INCLUDES) \
		"$(ROOT)/build/macros-record/reordered.tc" $(BASE_SOURCES) -pthread \
		-o "$(ROOT)/build/macros-record/reordered"
	"$(ROOT)/build/macros-record/reordered"

.PHONY: check-bytes
check-bytes:
	@mkdir -p "$(ROOT)/build/macros-bytes"
	"$(TRUSTC_CLANG)" $(CFLAGS) -Wno-nullability-completeness $(INCLUDES) \
		"$(ROOT)/libc2tc-macros/tests/byte_derives.tc" $(BASE_SOURCES) -pthread \
		-o "$(ROOT)/build/macros-bytes/byte_derives"
	"$(ROOT)/build/macros-bytes/byte_derives"
	@for mode in read write empty-read empty-write; do \
		case $$mode in read) args=x;; write) args='x y';; empty-read) args='x y z';; empty-write) args='x y z w';; esac; \
		if "$(ROOT)/build/macros-bytes/byte_derives" $$args > "$(ROOT)/build/macros-bytes/short-$$mode.log" 2>&1; then exit 1; fi; \
		rg -q 'Index out of bound' "$(ROOT)/build/macros-bytes/short-$$mode.log" || exit 1; \
	done
	@for mode in MISSING_SIZE MISSING_OFFSET WRONG_WIDTH UNION_INPUT RECORD_UNION; do \
		if "$(TRUSTC_CLANG)" $(CFLAGS) -Wno-nullability-completeness $(INCLUDES) \
			-D$$mode -fsyntax-only "$(ROOT)/libc2tc-macros/tests/derive_invalid.tc" \
			> "$(ROOT)/build/macros-bytes/$$mode.log" 2>&1; then exit 1; fi; \
		rg -q 'error:' "$(ROOT)/build/macros-bytes/$$mode.log" || exit 1; \
	done

.PHONY: check-control
check-control:
	@mkdir -p "$(ROOT)/build/macros-control"
	$(CXX) -std=c++17 -I"$(ROOT)/libc2tc-macros" \
		"$(ROOT)/libc2tc-macros/tests/state_machine_generator.cpp" \
		"$(ROOT)/libc2tc-macros/generator/state_machine.cpp" \
		"$(ROOT)/libc2tc-macros/generator/goto.cpp" \
		"$(ROOT)/libc2tc-macros/generator/switch.cpp" -o "$(ROOT)/build/macros-control/generator"
	"$(ROOT)/build/macros-control/generator" > "$(ROOT)/build/macros-control/control.tc"
	"$(TRUSTC_CLANG)" $(CFLAGS) -Wno-nullability-completeness $(INCLUDES) \
		"$(ROOT)/build/macros-control/control.tc" $(BASE_SOURCES) -pthread \
		-o "$(ROOT)/build/macros-control/control"
	"$(ROOT)/build/macros-control/control"
	@for mode in goto continue; do \
		args=x; if test "$$mode" = continue; then args='x y'; fi; \
		"$(ROOT)/build/macros-control/generator" $$args > "$(ROOT)/build/macros-control/invalid-$$mode.tc"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) -Wno-nullability-completeness $(INCLUDES) \
			-fsyntax-only "$(ROOT)/build/macros-control/invalid-$$mode.tc" \
			> "$(ROOT)/build/macros-control/invalid-$$mode.log" 2>&1; then exit 1; fi; \
		rg -q 'error:' "$(ROOT)/build/macros-control/invalid-$$mode.log" || exit 1; \
	done
