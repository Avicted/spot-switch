VERSION := $(shell cat VERSION)
CC      := cc
CFLAGS  ?= -O2
JOBS    ?= $(shell n=$$(nproc); [ $$n -gt 3 ] && echo $$((n - 2)) || echo 1)
PREFIX  ?= $(HOME)/.local
MAKEFLAGS += -j$(JOBS)

PLATFORM ?= linux/amd64
COVERAGE_MINIMUM ?= 90

BASE_CFLAGS := -std=c11 -D_XOPEN_SOURCE=700 -Iinclude -isystem vendor/jsmn -isystem vendor/va_test \
	-DSPOT_SWITCH_VERSION='"$(VERSION)"'
WARN_CFLAGS := -Wall -Wextra -Werror -Wshadow -Wvla -Wstrict-prototypes -Wconversion -Wsign-conversion \
	-Wformat=2 -Wcast-qual -Wmissing-prototypes -Wundef
HARDEN_CFLAGS := -fstack-protector-strong -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2
ASAN_FLAGS := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g -O1

ifdef STATIC
LINK_FLAGS := -static -s
CURL_LIBS  := $(shell pkg-config --static --libs libcurl) -lm
else
CURL_LIBS  := $(shell pkg-config --libs libcurl) -lm
endif

LIB_SRC := $(filter-out src/main.c src/fetch.c,$(wildcard src/*.c))
BIN_SRC := src/main.c src/fetch.c $(LIB_SRC)
HEADERS := $(wildcard include/*.h src/*.h vendor/*/*.h)

.DEFAULT_GOAL := help
## help@Help: show this menu
.PHONY: help
help:
	@grep -hE '^## [^@: ]+@[^:]+: ' $(MAKEFILE_LIST) | sed -E 's/^## ([^@]+)@([^:]+): (.*)/\2\t\1\t\3/' | LC_ALL=C sort | \
		awk -F'\t' '$$1 != category { category = $$1; printf "\n%s\n", category } { printf "  %-24s %s\n", $$2, $$3 }'

include Makefile.pre-commit

## build@Build: compile build/spot-switch (needs the libcurl headers)
.PHONY: build
build: build/spot-switch

build/spot-switch: $(BIN_SRC) $(HEADERS) VERSION Makefile
	@mkdir -p build
	$(CC) $(BASE_CFLAGS) $(WARN_CFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) $(LINK_FLAGS) -o $@ $(BIN_SRC) $(LDFLAGS) $(CURL_LIBS)

build/spot-switch-asan: $(BIN_SRC) $(HEADERS) VERSION Makefile
	@mkdir -p build
	$(CC) $(BASE_CFLAGS) $(WARN_CFLAGS) $(ASAN_FLAGS) -o $@ $(BIN_SRC) $(CURL_LIBS)

build/unit-tests: tests/unit_tests.c $(LIB_SRC) $(HEADERS) Makefile
	@mkdir -p build
	$(CC) $(BASE_CFLAGS) $(WARN_CFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) -o $@ tests/unit_tests.c $(LIB_SRC)

build/unit-tests-asan: tests/unit_tests.c $(LIB_SRC) $(HEADERS) Makefile
	@mkdir -p build
	$(CC) $(BASE_CFLAGS) $(WARN_CFLAGS) $(ASAN_FLAGS) -o $@ tests/unit_tests.c $(LIB_SRC)

## build-static@Build: build a static binary for Home Assistant in build/static (PLATFORM=linux/arm64 for a Pi)
.PHONY: build-static
build-static:
	docker build --platform $(PLATFORM) -f docker/Dockerfile.static --output build/static .

## install@Build: install spot-switch into PREFIX/bin (default ~/.local, no sudo needed)
.PHONY: install
install: build
	install -D -m 0755 build/spot-switch $(DESTDIR)$(PREFIX)/bin/spot-switch

## try-home-assistant@Test: run the guide in a throwaway Home Assistant on http://localhost:8123 (Ctrl+C deletes it)
.PHONY: try-home-assistant
try-home-assistant: build-static
	scripts/try-home-assistant.sh

## clean@Build: remove build/
.PHONY: clean
clean:
	rm -rf build

## test@Test: run the unit and command line tests, without network
.PHONY: test
test: build/unit-tests build/spot-switch
	build/unit-tests
	tests/cli.sh build/spot-switch

build/coverage/unit-tests: tests/unit_tests.c $(LIB_SRC) $(HEADERS) Makefile
	@mkdir -p build/coverage
	$(CC) $(BASE_CFLAGS) $(WARN_CFLAGS) --coverage -O0 -o $@ tests/unit_tests.c $(LIB_SRC)

build/coverage/spot-switch: $(BIN_SRC) $(HEADERS) VERSION Makefile
	@mkdir -p build/coverage
	$(CC) $(BASE_CFLAGS) $(WARN_CFLAGS) --coverage -O0 -o $@ $(BIN_SRC) $(CURL_LIBS)

.PHONY: coverage-in-image
coverage-in-image: build/coverage/unit-tests build/coverage/spot-switch
	find build/coverage -name '*.gcda' -delete
	build/coverage/unit-tests
	tests/cli.sh build/coverage/spot-switch
	gcovr --filter src/ --object-directory build/coverage --print-summary --txt \
		--html-details build/coverage/index.html --fail-under-line $(COVERAGE_MINIMUM)

## test-live@Test: ask the real price sources for every area
.PHONY: test-live
test-live: build/spot-switch
	tests/live.sh build/spot-switch

## test-asan@Test: run the same tests under AddressSanitizer and UBSan
.PHONY: test-asan
test-asan: build/unit-tests-asan build/spot-switch-asan
	build/unit-tests-asan
	tests/cli.sh build/spot-switch-asan
