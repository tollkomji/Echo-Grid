IMAGE ?= echogrid-c031:lab

.PHONY: image build clean

image:
	docker build -t $(IMAGE) docker

build: image
	docker run --rm -v "$(CURDIR):/workspace" -w /workspace \
		--user "$(shell id -u):$(shell id -g)" $(IMAGE) \
		make -j6 -C firmware $(if $(RATE),RATE=$(RATE)) $(if $(EXP),EXP=$(EXP)) REV=$(shell git log -1 --pretty=format:%h --abbrev=8 -- firmware Makefile) all

clean:
	$(MAKE) -C firmware clean

HOST_SOURCES = $(wildcard firmware/App/*.c firmware/Devices/*.c)
HOST_FLAGS = -std=c11 -Wall -Wextra -Werror -Ifirmware/App -Ifirmware/Devices
.PHONY: layers test coverage flash monitor
layers:
	@$(CC) $(HOST_FLAGS) -MM $(HOST_SOURCES) > /dev/null
	@! grep -Ein 'stm32|[.]\./|HAL_|GPIO[A-F]|#include.*(main|bench)[.]h' $(HOST_SOURCES) firmware/App/*.h firmware/Devices/*.h
	@! grep -En 'selection[.]h' firmware/Devices/*.[ch]

test: layers
	@set -e; d=$$(mktemp -d); trap 'rm -rf "$$d"' EXIT; \
	$(CC) $(HOST_FLAGS) $(HOST_SOURCES) tests/*.c -o "$$d/input"; "$$d/input"

coverage: layers
	@set -e; d=$$(mktemp -d); trap 'rm -rf "$$d"' EXIT; \
	clang $(HOST_FLAGS) -fprofile-instr-generate -fcoverage-mapping $(HOST_SOURCES) tests/*.c -o "$$d/input"; \
	LLVM_PROFILE_FILE="$$d/run.profraw" "$$d/input"; \
	xcrun llvm-profdata merge -sparse "$$d/run.profraw" -o "$$d/run.profdata"; \
	xcrun llvm-cov report "$$d/input" -instr-profile="$$d/run.profdata" $(HOST_SOURCES)

flash: build
	code --folder-uri "$$(python3 -c 'from pathlib import Path;print(Path.cwd().as_uri())')"
	@echo 'Wokwi: Start Simulator'

monitor:
	@python3 -c 'import socket,sys; s=socket.create_connection(("localhost",49731)); [sys.stdout.buffer.write(line) and sys.stdout.buffer.flush() for line in s.makefile("rb")]'
