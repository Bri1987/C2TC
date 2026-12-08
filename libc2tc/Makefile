ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/..)

.DEFAULT_GOAL := check

.PHONY: check check-foundation check-ptr check-field check-trustc
check: check-foundation check-ptr check-field check-nested check-original check-projected check-reinterpret check-codecs check-any check-memory check-alloc check-security-alloc check-slices check-cstr check-extern check-va-args check-literals check-cstr-bytes check-numeric-compat check-io check-entry check-dirent check-ip check-socket check-socket-options check-net-records check-poll check-stat check-select check-pwd check-termios check-time

check-foundation:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-foundation

check-ptr:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-ptr

.PHONY: check-borrow-contract
check-borrow-contract:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-borrow-contract

.PHONY: check-root-borrow
check-root-borrow:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-root-borrow

check-field:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-field

check-trustc:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-smoke

.PHONY: check-nested
check-nested:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-nested

.PHONY: check-original
check-original:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-original

.PHONY: check-projected
check-projected:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-projected

.PHONY: check-reinterpret
check-reinterpret:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-reinterpret

.PHONY: check-codecs
check-codecs:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-codecs

.PHONY: check-any
check-any:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-any

.PHONY: check-memory
check-memory:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-memory

.PHONY: check-alloc
check-alloc:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-alloc

.PHONY: check-security-alloc
check-security-alloc:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-security-alloc

.PHONY: check-extern
check-extern:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-extern

.PHONY: check-slices
check-slices:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-slices

.PHONY: check-cstr
check-cstr:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-cstr

.PHONY: check-va-args
check-va-args:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-va-args

.PHONY: check-literals
check-literals:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-literals

.PHONY: check-cstr-bytes
check-cstr-bytes:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-cstr-bytes

.PHONY: check-numeric-compat
check-numeric-compat:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-numeric-compat

.PHONY: check-format
check-format:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-format

.PHONY: check-io
check-io:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-io

.PHONY: check-entry
check-entry:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-entry

.PHONY: check-dirent
check-dirent:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-dirent

.PHONY: check-ip
check-ip:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-ip

.PHONY: check-socket
check-socket:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-socket

.PHONY: check-socket-options
check-socket-options:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-socket-options

.PHONY: check-net-records
check-net-records:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-net-records

.PHONY: check-poll
check-poll:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-poll

.PHONY: check-stat
check-stat:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-stat

.PHONY: check-select
check-select:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-select

.PHONY: check-pwd
check-pwd:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-pwd

.PHONY: check-termios
check-termios:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-termios

.PHONY: check-time
check-time:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-time

.PHONY: check-ptr-debug
check-ptr-debug:
	$(MAKE) -C "$(ROOT)/libc2tc/tests" check-ptr-debug
