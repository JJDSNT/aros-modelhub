# Passarela Express builds and checks. The compiler and SDK come from the
# qualified pair (~/aros-sdk); set AROS_SDK to use another pair.
AROS_SDK ?= $(HOME)/aros-sdk/hosted-x86_64/current
export AROS_SDK
HOST := .passarela-build/host
CORE := src/core/text.c src/core/manifest.c src/core/index.c
SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: all hosted-x86_64 check check-host check-hosted-x86_64 clean
all: hosted-x86_64

hosted-x86_64:
	sh build_support/build.sh

$(HOST)/core_test: $(CORE) src/core/core.h src/core/textio.h tests/host/core_test.c \
		tests/host/sha256_openssl.c tests/common/sha256_vectors.h
	@mkdir -p $(HOST)
	cc -std=c11 -O1 -g -Wall -Wextra -Werror $(SANITIZE) $(CORE) tests/host/sha256_openssl.c \
	    tests/host/core_test.c -lcrypto -o $@

check-host: $(HOST)/core_test
	$(HOST)/core_test

check-hosted-x86_64: hosted-x86_64
	python3 tests/hosted.py

check: check-host check-hosted-x86_64

clean:
	rm -rf .passarela-build/host .passarela-build/hosted-x86_64 .passarela-build/checks
