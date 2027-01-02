HIRSEL ?= hirsel
ROOT ?= /

.PHONY: build test
build:
	mkdir -p target
	$(HIRSEL) build . --grant Stdin --grant Stdout --grant Stderr --dir "$(ROOT)" -o target/hgrep

test:
	$(HIRSEL) test .
	$(HIRSEL) test lib --all

.PHONY: compare
compare: build
	$(HIRSEL) build tests --grant Exec=host -o target/differential
	target/differential
