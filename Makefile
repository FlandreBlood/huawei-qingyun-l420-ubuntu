# SPDX-License-Identifier: GPL-2.0-only
ARCH := arm64
CROSS_COMPILE ?= $(if $(filter aarch64 arm64,$(shell uname -m)),,aarch64-linux-gnu-)
KDIR ?= $(CURDIR)/build/out
JOBS ?= 4
HOSTCC ?= cc
KBUILD = $(MAKE) -C "$(KDIR)" ARCH=$(ARCH) CROSS_COMPILE="$(CROSS_COMPILE)" -j$(JOBS)
.PHONY: all modules kernel check-kernel probe test ufs clean

all: modules

kernel:
	JOBS="$(JOBS)" CROSS_COMPILE="$(CROSS_COMPILE)" ./tools/kernel-build "$(TARBALL)" "$(CURDIR)/build"

check-kernel:
	@test -s "$(KDIR)/Module.symvers" && grep -qx 6.18.68-l420-rc21 "$(KDIR)/include/config/kernel.release" || { echo "Build the patched Linux 6.18.68 tree first. See README.md"; exit 1; }

modules: check-kernel
	$(KBUILD) M="$(CURDIR)/drivers" modules

# Only for an independently verified target. The main build never includes UFS.
ufs: check-kernel
	@test -s private/newids.h || { echo "Missing local target profile. See docs/ufs.md"; exit 1; }
	$(KBUILD) M="$(CURDIR)/drivers/ufs" KCFLAGS="-I$(CURDIR)/private" modules

test:
	@python3 -B -m unittest discover -s tests -p 'test_*.py'
	@set -eu; t=$$(mktemp -d); trap 'rm -f "$$t/test"; rmdir "$$t"' EXIT; \
	for n in wifi ether/guard ether/tcu hotkeys; do \
	  $(HOSTCC) -Wall -Werror -O1 "drivers/$$n/test.c" -o "$$t/test"; "$$t/test"; \
	done

probe:
	@python3 -B tools/probe.py

clean:
	$(KBUILD) M="$(CURDIR)/drivers" clean
	$(KBUILD) M="$(CURDIR)/drivers/ufs" clean
