# Reuse the include/link recipe from cpp2trustc-rewrite/libc2tc/tests/Makefile.
# No dependency on its runtime sources, converter, or build products.
ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
LIBTC ?= $(abspath $(ROOT)/../llvm-project/libtc)
TRUSTC_CLANG ?= $(abspath $(ROOT)/../llvm-project/build/bin/clang)
BUILD ?= $(abspath $(ROOT)/..)/build/libc2tc/direct
OUT ?= $(BUILD)/library-stage0/toolchain-smoke
CFLAGS ?= -g -O0
override CFLAGS += -I"$(ROOT)/rules_trustc" -I"$(ROOT)/libc2tc-macros/include" -I"$(LIBTC)/src/vec" -I"$(LIBTC)/src/raw_vec" -I"$(LIBTC)/src/io" -I"$(LIBTC)/src/map" -I"$(LIBTC)/src/raw_table" -I"$(LIBTC)/src/hash" -I"$(LIBTC)/src/result"
FOUNDATION_OUT ?= $(BUILD)/library-stage1
PTR_OUT ?= $(BUILD)/library-stage2
FIELD_OUT ?= $(BUILD)/library-stage3
TRAITS_OUT ?= $(BUILD)/library-stage3
PYTHON ?= python3
FIELD_RUNTIME_SOURCES := "$(ROOT)/libc2tc/src/field.tc" "$(ROOT)/libc2tc/src/reinterpret.tc"
ALLOC_SOURCES := "$(ROOT)/libc2tc/src/alloc.tc" "$(ROOT)/libc2tc/src/compat.tc" \
    "$(ROOT)/libc2tc/src/static_storage.tc"
LIBTC_HASH_SOURCES := "$(LIBTC)/src/raw_table/raw_table.tc" "$(LIBTC)/src/hash/sip.tc"

ifeq ($(shell uname -s),Darwin)
SYSROOT ?= $(shell xcrun --show-sdk-path)
SYSROOT_FLAGS := -isysroot $(SYSROOT)
endif

.PHONY: check-smoke
check-smoke:
	@mkdir -p "$(dir $(OUT))"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/toolchain_smoke.tc" \
		"$(ROOT)/libc2tc/tests/toolchain_smoke_other.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(OUT)"
	"$(OUT)"

# 单独验证后续借用接口契约；实验类型不接入生产运行库，不改变现有访问路径。
.PHONY: check-borrow-contract
check-borrow-contract:
	@mkdir -p "$(FOUNDATION_OUT)/borrow-contract"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/borrow_contract.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-o "$(FOUNDATION_OUT)/borrow-contract/normal"
	"$(FOUNDATION_OUT)/borrow-contract/normal"
	@set -e; for mode in ESCAPE ESCAPE_READ MOVE_ROOT ESCAPE_PROJECTED; do \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			-DC2TC_$$mode -fsyntax-only "$(ROOT)/libc2tc/tests/borrow_contract.tc" \
			>"$(FOUNDATION_OUT)/borrow-contract/$$mode.log" 2>&1; then exit 1; fi; \
		if [ "$$mode" = MOVE_ROOT ]; then message='cannot move out of'; \
		else message='does not live long enough'; fi; \
		rg -Fq "$$message" "$(FOUNDATION_OUT)/borrow-contract/$$mode.log"; \
	done
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(FOUNDATION_OUT)/borrow-contract/normal" borrow-contract
	@echo 'external root, native guards, projection and lifetime rejections: PASS'

.PHONY: check-root-borrow
check-root-borrow:
	@mkdir -p "$(FOUNDATION_OUT)/root-borrow"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/root_borrow.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(FOUNDATION_OUT)/root-borrow/normal"
	"$(FOUNDATION_OUT)/root-borrow/normal"
	@set -e; for mode in ESCAPE ESCAPE_MAKE_READ ESCAPE_MAKE_WRITE ESCAPE_MAP_CONTEXT MOVE_ROOT \
		ESCAPE_PLACE ESCAPE_SLICE ESCAPE_ROOT_VALUE ESCAPE_FIXED_READ ESCAPE_FIXED_WRITE ESCAPE_METADATA ESCAPE_STRONG_FIELD ESCAPE_STRONG_NESTED FORGE_NESTED_PTR; do \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			-DC2TC_$$mode -fsyntax-only "$(ROOT)/libc2tc/tests/root_borrow.tc" \
			>"$(FOUNDATION_OUT)/root-borrow/$$mode.log" 2>&1; then exit 1; fi; \
		if [ "$$mode" = FORGE_NESTED_PTR ]; then message='_Unsafe function call is forbidden'; \
		elif [ "$$mode" = MOVE_ROOT ]; then message='cannot move out of'; \
		else message='does not live long enough'; fi; \
		rg -Fq "$$message" "$(FOUNDATION_OUT)/root-borrow/$$mode.log"; \
	done
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(FOUNDATION_OUT)/root-borrow/normal" borrow-contract
	@echo 'typed roots, projected borrows and native guards: PASS'

# Duplicate and consumed-allocation paths through the process owner registry.
.PHONY: check-heap-owner-registry
check-heap-owner-registry:
	@mkdir -p "$(FOUNDATION_OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/heap_owner_registry.tc" \
		$(FIELD_RUNTIME_SOURCES) $(LIBTC_HASH_SOURCES) \
		"$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(FOUNDATION_OUT)/heap_owner_registry"
	"$(FOUNDATION_OUT)/heap_owner_registry"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(FOUNDATION_OUT)/heap_owner_registry" heap-owner-registry

# Small daily check: reuse two old tests, add one foundation probe, compile once
# per source. No Rust rebuild, converter, optimization matrix, or full regression.
.PHONY: check-foundation
check-foundation:
	@mkdir -p "$(FOUNDATION_OUT)"
	@set -e; for name in value_core rc_raw_core foundation_core; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" "$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(FOUNDATION_OUT)/$$name"; \
		"$(FOUNDATION_OUT)/$$name"; \
		echo "$$name: PASS"; \
	done
	@ulimit -c 0; \
		if "$(FOUNDATION_OUT)/foundation_core" read >"$(FOUNDATION_OUT)/borrow-write.log" 2>&1; then exit 1; fi; \
		rg -Fq 'Failed to mut _Borrow because has been borrowed' "$(FOUNDATION_OUT)/borrow-write.log"
	@ulimit -c 0; \
		if "$(FOUNDATION_OUT)/foundation_core" read write >"$(FOUNDATION_OUT)/borrow-read.log" 2>&1; then exit 1; fi; \
		rg -Fq 'Failed to immut _Borrow because has been mut borrowed' "$(FOUNDATION_OUT)/borrow-read.log"
	@ulimit -c 0; \
		if "$(FOUNDATION_OUT)/foundation_core" dead weak upgrade >"$(FOUNDATION_OUT)/dangling.log" 2>&1; then exit 1; fi; \
		rg -Fq 'whose lifetime has ended' "$(FOUNDATION_OUT)/dangling.log"
	@ulimit -c 0; \
		if "$(FOUNDATION_OUT)/foundation_core" leak heap owner pending >"$(FOUNDATION_OUT)/heap-owner.log" 2>&1; then exit 1; fi; \
		rg -Fq 'C allocation owner destroyed without free: 1 byte(s)' "$(FOUNDATION_OUT)/heap-owner.log"
	@ulimit -c 0; \
		if "$(FOUNDATION_OUT)/foundation_core" reject mismatched allocation payload type >"$(FOUNDATION_OUT)/allocation-type.log" 2>&1; then exit 1; fi; \
		rg -Fq 'Cannot recover the expected value from this storage.' "$(FOUNDATION_OUT)/allocation-type.log"
	@ulimit -c 0; \
		if "$(FOUNDATION_OUT)/foundation_core" reject metadata from another projection family >"$(FOUNDATION_OUT)/metadata-family.log" 2>&1; then exit 1; fi; \
		rg -Fq 'Cannot recover the expected value from this storage.' "$(FOUNDATION_OUT)/metadata-family.log"
	@echo 'borrow conflicts, dangling upgrade, allocation type, HeapOwner: PASS'

.PHONY: check-ptr
check-ptr:
	@mkdir -p "$(PTR_OUT)"
	@set -e; for name in ptr_single_core ptr_borrow_owner ptr_callback_lifetime ptr_plain; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" "$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) \
			"$(ROOT)/libc2tc/src/void.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(PTR_OUT)/$$name"; \
		"$(PTR_OUT)/$$name"; \
		echo "$$name: PASS"; \
	done
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(PTR_OUT)/ptr_plain"

# Record/Root/Field uses one executable for normal paths and all error probes.
.PHONY: check-field
check-field:
	@mkdir -p "$(FIELD_OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/field_core.tc" "$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(FIELD_OUT)/field_core"
	"$(FIELD_OUT)/field_core"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(FIELD_OUT)/field_core" field

# One nested/Place executable, normal paths and focused lifetime failures.
.PHONY: check-nested
check-nested:
	@mkdir -p "$(FIELD_OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/nested_place.tc" "$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) \
		"$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(FIELD_OUT)/nested_place"
	"$(FIELD_OUT)/nested_place"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(FIELD_OUT)/nested_place" nested

.PHONY: check-callbacks
check-callbacks:
	@mkdir -p "$(FIELD_OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/place_callbacks.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(FIELD_OUT)/place_callbacks"
	"$(FIELD_OUT)/place_callbacks"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(FIELD_OUT)/place_callbacks" callbacks
	@if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/place_callback_escape.tc" \
		>"$(FIELD_OUT)/callback-escape.log" 2>&1; then exit 1; fi
	@rg -Fq 'does not live long enough' "$(FIELD_OUT)/callback-escape.log"
	@if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -DC2TC_MUT_ESCAPE -fsyntax-only \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/place_callback_escape.tc" \
		>"$(FIELD_OUT)/callback-mut-escape.log" 2>&1; then exit 1; fi
	@rg -Fq 'does not live long enough' "$(FIELD_OUT)/callback-mut-escape.log"

.PHONY: check-library-callbacks
check-library-callbacks:
	@mkdir -p "$(FIELD_OUT)"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/library_callbacks.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		$(CALLBACK_LIBS) -lpthread -o "$(FIELD_OUT)/library_callbacks"
	"$(FIELD_OUT)/library_callbacks"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(FIELD_OUT)/library_callbacks" library-callbacks

# Reused byte operations: one executable and focused failure cases.
.PHONY: check-original
check-original:
	@mkdir -p "$(BUILD)/library-stage4"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/original_alloc.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage4/original_alloc"
	"$(BUILD)/library-stage4/original_alloc"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/original_alloc" original
	@set -e; for mode in FORGE MUTATE RAW_CREATE PROJECTED_READ PROJECTED_MUT; do \
		message='_Unsafe function call is forbidden'; case "$$mode" in FORGE|MUTATE) message='private';; esac; \
		log="$(BUILD)/library-stage4/original-boundary-$$mode.log"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only -D$$mode \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/original_alloc_boundary_invalid.tc" >"$$log" 2>&1; then exit 1; fi; \
		rg -Fq "$$message" "$$log"; echo "OriginalAlloc $$mode: REJECTED"; \
	done

.PHONY: check-native-array-copy
check-native-array-copy:
	@mkdir -p "$(BUILD)/library-stage4"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/native_array_copy.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage4/native_array_copy"
	"$(BUILD)/library-stage4/native_array_copy"
	@if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only -DOWNED_ELEMENT \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/native_array_copy.tc" >"$(BUILD)/library-stage4/array-owned.log" 2>&1; then exit 1; fi
	@rg -q 'error:.*(move|copy|_Owned)' "$(BUILD)/library-stage4/array-owned.log"

.PHONY: check-projected
check-projected:
	@mkdir -p "$(BUILD)/library-stage4"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/projected_alloc.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage4/projected_alloc"
	"$(BUILD)/library-stage4/projected_alloc"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/projected_alloc" projected

.PHONY: check-reinterpret
check-reinterpret:
	@mkdir -p "$(BUILD)/library-stage4"
	@set -e; for name in ptr_reinterpret ptr_reinterpret_invalid reinterpret_views reinterpreted_read; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage4/$$name"; \
	done
	"$(BUILD)/library-stage4/ptr_reinterpret"
	"$(BUILD)/library-stage4/reinterpret_views"
	"$(BUILD)/library-stage4/reinterpreted_read"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/reinterpreted_read" reinterpreted-callbacks
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/ptr_reinterpret_invalid" reinterpret
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/reinterpret_views" views

# ByteRepr：标量所需容量、原生借用与表示边界。
.PHONY: check-codecs
check-codecs:
	@mkdir -p "$(BUILD)/library-stage4"
	@set -e; for name in byte_codecs byte_repr_safe byte_prefix; do \
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/$$name.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage4/$$name"; \
	done
	"$(BUILD)/library-stage4/byte_codecs"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/byte_codecs" codecs
	"$(BUILD)/library-stage4/byte_repr_safe"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/byte_repr_safe" byte-repr-safe
	"$(BUILD)/library-stage4/byte_prefix"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/byte_prefix" byte-prefix
	@set -e; for mode in repr callback private; do \
		flag=""; message='error:.*(C2TCByte|_Borrow function pointer)'; \
		case "$$mode" in \
			callback) flag="-DBAD_CALLBACK" ;; \
			private) flag="-DPRIVATE_CALLBACKS"; message='error:.*callbacks.*private' ;; \
		esac; \
		log="$(BUILD)/library-stage4/byte-repr-$$mode.log"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only $$flag \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/byte_repr_type_invalid.tc" >"$$log" 2>&1; then \
			echo "unexpected ByteRepr type mismatch accepted"; exit 1; \
		fi; \
		rg -q "$$message" "$$log"; \
		echo "ByteRepr $$mode: REJECTED"; \
	done

# AnyPtr 擦除/恢复：复用旧测试及第二编译单元；内存操作另组迁移。
.PHONY: check-any
check-any:
	@mkdir -p "$(BUILD)/library-stage4"
	@set -e; for name in any_ptr any_ptr_views any_ptr_invalid; do \
		extra=""; if [ "$$name" = any_ptr ]; then extra="$(ROOT)/libc2tc/tests/any_ptr_other.tc"; fi; \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" $$extra \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage4/$$name"; \
	done
	"$(BUILD)/library-stage4/any_ptr"
	"$(BUILD)/library-stage4/any_ptr_views"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/any_ptr_views" any
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/any_ptr_invalid" any-dangling
	@set -e; for mode in RAW_RECOVER RAW_STATE PRIVATE_RELEASE RAW_ESCAPE REPR_ESCAPE PAYLOAD_ESCAPE; do \
		message='does not live long enough'; \
		case "$$mode" in RAW_RECOVER|RAW_STATE) message='_Unsafe function call is forbidden';; \
			PRIVATE_RELEASE) message='is a private member';; \
			RAW_ESCAPE) message='conversion from type';; esac; \
		log="$(BUILD)/library-stage4/any-boundary-$$mode.log"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only -D$$mode \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/any_ptr_boundary_invalid.tc" >"$$log" 2>&1; then \
			echo "unexpected AnyPtr boundary $$mode accepted"; exit 1; \
		fi; \
		rg -Fq "$$message" "$$log"; \
		echo "AnyPtr boundary $$mode: REJECTED"; \
	done

# d2eeabe4：变长 ByteRepr 保留行长度；只复制半行按上游契约报错。
.PHONY: check-variable-bytes
check-variable-bytes:
	@mkdir -p "$(BUILD)/library-stage4"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/variable_bytes.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" -lpthread \
		-o "$(BUILD)/library-stage4/variable_bytes"
	"$(BUILD)/library-stage4/variable_bytes"
	@ulimit -c 0; if "$(BUILD)/library-stage4/variable_bytes" partial \
		>"$(BUILD)/library-stage4/variable-partial.log" 2>&1; then exit 1; fi
	@rg -Fq 'ub: memcpy of part of an array' "$(BUILD)/library-stage4/variable-partial.log"

# 内存接口：旧字节复制测试加字符/擦除/记录路径，编译后仅分进程测错误。
.PHONY: check-memory
check-memory:
	@mkdir -p "$(BUILD)/library-stage4"
	@set -e; for name in ptr_byte_ops ptr_byte_ops_invalid memory_ops bulk_copy bulk_set; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) $(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage4/$$name"; \
	done
	"$(BUILD)/library-stage4/ptr_byte_ops"
	"$(BUILD)/library-stage4/memory_ops"
	"$(BUILD)/library-stage4/bulk_copy"
	"$(BUILD)/library-stage4/bulk_set"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/ptr_byte_ops_invalid" byte-memory
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/memory_ops" memory
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/bulk_copy" bulk-copy
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/bulk_set" bulk-set

# C 分配与实际 HeapOwner：复用旧分配检查，补充进程根与 i8 释放。
.PHONY: check-alloc
check-alloc: check-heap-owner-registry check-allocation-failure
	@mkdir -p "$(BUILD)/library-stage4"
	@set -e; for name in alloc_refcount alloc_refcount_invalid alloc_owners; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" $(ALLOC_SOURCES) \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage4/$$name"; \
	done
	"$(BUILD)/library-stage4/alloc_refcount"
	"$(BUILD)/library-stage4/alloc_owners"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/alloc_owners" alloc
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/alloc_refcount_invalid" alloc-dangling

# Rename only the target's allocators; the native helper calls the real libc.
.PHONY: check-allocation-failure
check-allocation-failure:
	@mkdir -p "$(BUILD)/library-stage4"
	$(CC) -std=c11 -c "$(ROOT)/libc2tc/tests/allocation_faults.c" \
		-o "$(BUILD)/library-stage4/allocation_faults.o"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-Dmalloc=c2tc_test_malloc -Dcalloc=c2tc_test_calloc -Drealloc=c2tc_test_realloc \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/allocation_failure.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" $(ALLOC_SOURCES) \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		"$(BUILD)/library-stage4/allocation_faults.o" \
		-lpthread -o "$(BUILD)/library-stage4/allocation_failure"
	"$(BUILD)/library-stage4/allocation_failure"

# 源业务流程的库层复验；手写 Record/调用，不使用 converter。
.PHONY: check-security-alloc
check-security-alloc:
	@mkdir -p "$(BUILD)/library-stage4"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/security_alloc.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" $(ALLOC_SOURCES) \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage4/security_alloc"
	"$(BUILD)/library-stage4/security_alloc"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/security_alloc" security-alloc

# 字节和元素切片 guard 的借用与范围检查。
.PHONY: check-slices
check-slices:
	@mkdir -p "$(BUILD)/library-stage4"
	@set -e; for name in slice_views native_slice_ranges composed_slices; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" $(ALLOC_SOURCES) \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage4/$$name"; \
	done
	"$(BUILD)/library-stage4/slice_views"
	"$(BUILD)/library-stage4/native_slice_ranges"
	"$(BUILD)/library-stage4/composed_slices"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/slice_views" slice-views
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/native_slice_ranges" native-slice-ranges
	$(MAKE) check-slice-escape

.PHONY: check-slice-escape
check-slice-escape:
	@set -e; for mode in read mut; do \
		flag=""; if [ "$$mode" = mut ]; then flag="-DTEST_MUT"; fi; \
		log="$(BUILD)/library-stage4/slice-escape-$$mode.log"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only $$flag \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/slice_escape_invalid.tc" >"$$log" 2>&1; then \
			echo "unexpected $$mode slice escape accepted"; exit 1; \
		fi; \
		rg -Fq 'does not live long enough' "$$log"; \
		echo "slice escape $$mode: REJECTED"; \
	done

# 外部视图的正常用例和参数守卫的借用期检查。
.PHONY: check-extern
check-extern:
	@mkdir -p "$(BUILD)/library-stage4"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/extern_views.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage4/extern_views"
	"$(BUILD)/library-stage4/extern_views"
	@echo 'extern views: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/extern_views" extern-boundary
	@set -e; for mode in ESCAPE RAW; do \
		log="$(BUILD)/library-stage4/extern-argument-$$mode.log"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only -DBOUNDARY_ARG_$$mode \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/extern_views.tc" >"$$log" 2>&1; then exit 1; fi; \
		if [ "$$mode" = ESCAPE ]; then message='does not live long enough'; \
		else message='_Unsafe function call is forbidden'; fi; \
		rg -Fq "$$message" "$$log"; \
	done

.PHONY: check-cstr
check-cstr:
	@mkdir -p "$(BUILD)/library-stage4"
	@set -e; for name in cstr_core cstr_views; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" $(ALLOC_SOURCES) \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage4/$$name"; \
		"$(BUILD)/library-stage4/$$name"; \
		echo "$$name: PASS"; \
	done
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage4/cstr_views" cstr
	@set -e; log="$(BUILD)/library-stage4/cstr-escape.log"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/cstr_escape_invalid.tc" >"$$log" 2>&1; then \
			echo "unexpected C string slice escape accepted"; exit 1; \
		fi; \
		rg -Fq 'does not live long enough' "$$log"; \
		echo "C string slice escape: REJECTED"
.PHONY: check-macro-records
check-macro-records:
	@mkdir -p "$(BUILD)/macros-stage1"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc-macros/tests/record_macros.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(ROOT)/libc2tc/src/va_args.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/macros-stage1/record_macros"
	"$(BUILD)/macros-stage1/record_macros"
	@echo 'record_macros: PASS'

.PHONY: check-va-args
check-va-args:
	@mkdir -p "$(BUILD)/library-stage5"
	@set -e; for name in va_args_basic va_args_invalid; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" "$(ROOT)/libc2tc/tests/va_args_other.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
			"$(ROOT)/libc2tc/src/va_args.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage5/$$name"; \
	done
	"$(BUILD)/library-stage5/va_args_basic"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage5/va_args_invalid" va-args
	@set -e; for mode in pointer slice cursor raw-borrow raw-owned; do \
		flag=""; message="contains '_Borrow' type"; \
		if [ "$$mode" = pointer ]; then flag="-DDIRECT_BORROW"; fi; \
		if [ "$$mode" = cursor ]; then flag="-DCURSOR_ESCAPE"; message="does not live long enough"; fi; \
		if [ "$$mode" = raw-borrow ]; then flag="-DRAW_POINTER"; message="VaArg raw pointer requires a raw pointer"; fi; \
		if [ "$$mode" = raw-owned ]; then flag="-DOWNED_RAW_POINTER"; message="VaArg raw pointer requires a raw pointer"; fi; \
		log="$(BUILD)/library-stage5/va-borrow-$$mode.log"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only $$flag \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/va_args_borrow_invalid.tc" >"$$log" 2>&1; then \
			echo "unexpected VaArg borrow $$mode accepted"; exit 1; \
		fi; \
		rg -Fq "$$message" "$$log"; \
		echo "VaArg borrow $$mode: REJECTED"; \
	done

# 驻留与 TLS 的正常/错误路径各复用同一可执行文件。
.PHONY: check-literals
check-literals:
	@mkdir -p "$(BUILD)/library-stage6"
	@set -e; for name in string_literal native_string_literal static_storage; do \
		extra=""; if [ "$$name" = string_literal ]; then extra="$(ROOT)/libc2tc/tests/string_literal_other.tc"; fi; \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" $$extra \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
			"$(ROOT)/libc2tc/src/static_storage.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage6/$$name"; \
		"$(BUILD)/library-stage6/$$name"; echo "$$name: PASS"; \
	done
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage6/string_literal" literals
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage6/static_storage" static-storage
	@set -e; for mode in input target; do \
		flag=""; message="string literal input type mismatch"; \
		if [ "$$mode" = target ]; then flag="-DBAD_TARGET"; message="unsupported string literal code unit"; fi; \
		log="$(BUILD)/library-stage6/literal-invalid-$$mode.log"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only $$flag \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/string_literal_invalid.tc" >"$$log" 2>&1; then \
			echo "unexpected literal $$mode type accepted"; exit 1; \
		fi; \
		rg -Fq "$$message" "$$log"; echo "literal $$mode type: REJECTED"; \
	done

.PHONY: check-cstr-bytes
check-cstr-bytes:
	@mkdir -p "$(BUILD)/library-stage6"
	@set -e; for name in cchar_bytes cstr_utf8; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
			"$(ROOT)/libc2tc/src/static_storage.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage6/$$name"; \
		"$(BUILD)/library-stage6/$$name"; echo "$$name: PASS"; \
	done
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage6/cstr_utf8" cstr-bytes

.PHONY: check-numeric-compat
check-numeric-compat:
	@mkdir -p "$(BUILD)/library-stage6"
	@set -e; for name in inc_dec compat; do \
		extra=""; if [ "$$name" = compat ]; then extra="$(ROOT)/libc2tc/tests/compat_other.tc"; fi; \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" $$extra \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" "$(ROOT)/libc2tc/src/compat.tc" \
			"$(ROOT)/libc2tc/src/static_storage.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage6/$$name"; \
		"$(BUILD)/library-stage6/$$name"; echo "$$name: PASS"; \
	done
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage6/compat" compat
	@set -e; for mode in bool nonnumeric; do \
		flag=""; message="prefix_inc requires a numeric type"; \
		if [ "$$mode" = nonnumeric ]; then flag="-DBAD_NONNUMERIC"; message="prefix_dec requires a numeric type"; fi; \
		log="$(BUILD)/library-stage6/numeric-invalid-$$mode.log"; \
		if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only $$flag \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/inc_dec_invalid.tc" >"$$log" 2>&1; then \
			echo "unexpected numeric $$mode accepted"; exit 1; \
		fi; \
		rg -Fq "$$message" "$$log"; echo "numeric $$mode: REJECTED"; \
	done

# 正常/错误各编译一次；正常程序复用跨文件读写和 TLS 探针。
.PHONY: check-io
check-io:
	@mkdir -p "$(BUILD)/library-stage6"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/io_invalid.tc" \
		"$(ROOT)/libc2tc/tests/io_test_shim.c" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/libc2tc/src/compat.tc" \
		"$(ROOT)/libc2tc/src/io.tc" "$(ROOT)/rules_trustc/stdio/shim.tc" \
		"$(ROOT)/rules_trustc/stdio/tgt_refcount.tc" "$(ROOT)/libc2tc/src/va_args.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-Wl,--wrap=fread -Wl,--wrap=fwrite -lpthread -o "$(BUILD)/library-stage6/io_invalid"
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage6/io_invalid" io

.PHONY: check-entry
check-entry:
	@mkdir -p "$(BUILD)/library-stage6"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/entry.tc" "$(ROOT)/libc2tc/tests/entry_other.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" "$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage6/entry"
	"$(BUILD)/library-stage6/entry"
	"$(BUILD)/library-stage6/entry" x x x x x x x
	@echo 'entry: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage6/entry" entry
	@if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/entry_private_invalid.tc" >"$(BUILD)/library-stage6/entry-private.log" 2>&1; then \
		echo 'unexpected private argv owner accepted'; exit 1; fi
	@rg -Fq 'private field' "$(BUILD)/library-stage6/entry-private.log"
	@echo 'entry private: REJECTED'

.PHONY: check-dirent
check-dirent:
	@mkdir -p "$(BUILD)/library-stage7"
	@set -e; for name in dirent_basic dirent_invalid; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" "$(ROOT)/libc2tc/tests/dirent_basic_other.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" "$(ROOT)/rules_trustc/dirent/shim.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage7/$$name"; \
	done
	"$(BUILD)/library-stage7/dirent_basic"
	@echo 'dirent_basic: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/dirent_invalid" dirent
	@if "$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) -fsyntax-only \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/dirent_private_invalid.tc" >"$(BUILD)/library-stage7/dirent-private.log" 2>&1; then \
		echo 'unexpected private Dir handle accepted'; exit 1; fi
	@rg -Fq 'private field' "$(BUILD)/library-stage7/dirent-private.log"
	@echo 'dirent private: REJECTED'

.PHONY: check-ip
check-ip:
	@mkdir -p "$(BUILD)/library-stage7"
	@set -e; for name in ip_basic ip_invalid; do \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" "$(ROOT)/libc2tc/tests/ip_basic_other.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" "$(ROOT)/rules_trustc/ip/shim.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage7/$$name"; \
	done
	"$(BUILD)/library-stage7/ip_basic"
	@echo 'ip_basic: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/ip_invalid" ip

# 原表示和原生 ABI 合并验证；已删除的地址解码协议不再单独测试。
.PHONY: check-socket
check-socket:
	@mkdir -p "$(BUILD)/library-stage7"
	@set -e; for name in socket_basic socket_invalid; do \
		extra="socket_repr_basic"; \
		if [ "$$name" = socket_invalid ]; then extra="socket_repr_invalid"; fi; \
		sources=""; for unit in $$extra; do sources="$$sources $(ROOT)/libc2tc/tests/$$unit.tc"; done; \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" $$sources "$(ROOT)/libc2tc/tests/socket_repr_basic_other.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
			"$(ROOT)/libc2tc/src/static_storage.tc" \
			"$(ROOT)/libc2tc/src/compat.tc" "$(ROOT)/rules_trustc/ip/shim.tc" \
			"$(ROOT)/rules_trustc/socket/shim.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage7/$$name"; \
	done
	"$(BUILD)/library-stage7/socket_basic"
	@echo 'socket_basic: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/socket_invalid" socket

.PHONY: check-socket-options
check-socket-options:
	@mkdir -p "$(BUILD)/library-stage7"
	"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/socket_options.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/libc2tc/src/compat.tc" \
		"$(ROOT)/rules_trustc/ip/shim.tc" "$(ROOT)/rules_trustc/socket/shim.tc" \
		"$(ROOT)/rules_trustc/socket/tgt_refcount.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage7/socket_options"
	"$(BUILD)/library-stage7/socket_options"
	@echo 'socket_options: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/socket_options" socket-options

.PHONY: check-net-records
check-net-records:
	@mkdir -p "$(BUILD)/library-stage7"
	@set -e; for name in net_records net_records_invalid; do \
		extra="ifaddrs_basic netdb_basic"; \
		if [ "$$name" = net_records_invalid ]; then extra="ifaddrs_dangling_invalid netdb_dangling_invalid"; fi; \
		sources=""; for unit in $$extra; do sources="$$sources $(ROOT)/libc2tc/tests/$$unit.tc"; done; \
		"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
			-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
			-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
			"$(ROOT)/libc2tc/tests/$$name.tc" $$sources \
			"$(ROOT)/libc2tc/tests/ifaddrs_basic_other.tc" "$(ROOT)/libc2tc/tests/netdb_basic_other.tc" \
			"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
			$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" \
			"$(ROOT)/libc2tc/src/static_storage.tc" \
			"$(ROOT)/libc2tc/src/compat.tc" \
			"$(ROOT)/rules_trustc/ip/shim.tc" "$(ROOT)/rules_trustc/socket/shim.tc" \
			"$(ROOT)/rules_trustc/ifaddrs/shim.tc" "$(ROOT)/rules_trustc/netdb/shim.tc" \
			"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
			-lpthread -o "$(BUILD)/library-stage7/$$name"; \
	done
	"$(BUILD)/library-stage7/net_records"
	@echo 'net_records: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/net_records_invalid" net-records

.PHONY: check-poll
check-poll:
	@mkdir -p "$(BUILD)/library-stage7"
	@"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/poll_record.tc" \
		"$(ROOT)/libc2tc/tests/poll_basic.tc" "$(ROOT)/libc2tc/tests/poll_basic_other.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" "$(ROOT)/rules_trustc/poll/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage7/poll_record"
	"$(BUILD)/library-stage7/poll_record"
	@echo 'poll_record: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/poll_record" poll

.PHONY: check-stat
check-stat:
	@mkdir -p "$(BUILD)/library-stage7"
	@"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/stat_record.tc" \
		"$(ROOT)/libc2tc/tests/stat_basic.tc" "$(ROOT)/libc2tc/tests/stat_basic_other.tc" \
		"$(ROOT)/libc2tc/tests/stat_test_shim.c" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" "$(ROOT)/rules_trustc/stat/shim.tc" "$(ROOT)/rules_trustc/time/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage7/stat_record"
	"$(BUILD)/library-stage7/stat_record"
	@echo 'stat_record: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/stat_record" stat

.PHONY: check-select
check-select:
	@mkdir -p "$(BUILD)/library-stage7"
	@"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/select_set.tc" \
		"$(ROOT)/libc2tc/tests/select_basic.tc" "$(ROOT)/libc2tc/tests/select_basic_other.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" "$(ROOT)/libc2tc/src/compat.tc" \
		"$(ROOT)/libc2tc/src/static_storage.tc" \
		"$(ROOT)/rules_trustc/select/tgt_refcount.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage7/select_set"
	"$(BUILD)/library-stage7/select_set"
	@echo 'select_set: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/select_set" select


.PHONY: check-pwd
check-pwd:
	@mkdir -p "$(BUILD)/library-stage7"
	@"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/pwd_record.tc" \
		"$(ROOT)/libc2tc/tests/pwd_basic.tc" "$(ROOT)/libc2tc/tests/pwd_basic_other.tc" \
		"$(ROOT)/libc2tc/tests/pwd_dangling_invalid.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		"$(ROOT)/libc2tc/src/static_storage.tc" \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" "$(ROOT)/rules_trustc/pwd/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage7/pwd_record"
	"$(BUILD)/library-stage7/pwd_record"
	@echo 'pwd_record: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/pwd_record" pwd

.PHONY: check-termios
check-termios:
	@mkdir -p "$(BUILD)/library-stage7"
	@"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/termios_record.tc" \
		"$(ROOT)/libc2tc/tests/termios_basic.tc" "$(ROOT)/libc2tc/tests/termios_basic_other.tc" "$(ROOT)/libc2tc/tests/termios_invalid.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" "$(ROOT)/rules_trustc/termios/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage7/termios_record"
	"$(BUILD)/library-stage7/termios_record"
	@echo 'termios_record: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/termios_record" termios

.PHONY: check-time
check-time:
	@mkdir -p "$(BUILD)/library-stage7"
	@"$(TRUSTC_CLANG)" $(CFLAGS) $(SYSROOT_FLAGS) \
		-I"$(ROOT)/libc2tc/src" -I"$(LIBTC)/src" \
		-I"$(LIBTC)/src/option" -I"$(LIBTC)/src/trustc_safety" \
		"$(ROOT)/libc2tc/tests/time_record.tc" \
		"$(ROOT)/libc2tc/tests/time_basic.tc" "$(ROOT)/libc2tc/tests/time_basic_other.tc" \
		"$(ROOT)/libc2tc/src/heap_owner.tc" $(LIBTC_HASH_SOURCES) \
		"$(ROOT)/libc2tc/src/static_storage.tc" \
		$(FIELD_RUNTIME_SOURCES) "$(ROOT)/libc2tc/src/void.tc" "$(ROOT)/rules_trustc/time/shim.tc" \
		"$(LIBTC)/src/trustc_safety/trustc_safety.tc" \
		-lpthread -o "$(BUILD)/library-stage7/time_record"
	"$(BUILD)/library-stage7/time_record"
	@echo 'time_record: PASS'
	"$(PYTHON)" "$(ROOT)/libc2tc/tests/check_ptr_failures.py" "$(BUILD)/library-stage7/time_record" time

