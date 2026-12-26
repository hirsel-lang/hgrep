HIRSEL ?= hirsel
ROOT ?= /

.PHONY: build test
build:
	mkdir -p target
	$(HIRSEL) build . --release --grant Stdin --grant Stdout --grant Stderr --dir "$(ROOT)" -o target/hgrep

test:
	$(HIRSEL) test lib --all

.PHONY: compare
compare: build
	$(HIRSEL) build tests --release --grant Exec=host -o target/differential
	target/differential
