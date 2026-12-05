SHELL := /usr/bin/env bash
.DEFAULT_GOAL := help

CC ?= cc
CFLAGS ?= -O2
STRICT_CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror

ARM_CC ?= arm-none-eabi-gcc
ARM_OBJCOPY ?= arm-none-eabi-objcopy
ARM_SIZE ?= arm-none-eabi-size
ARM_FLAGS = -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard \
	-O2 -ffunction-sections -fdata-sections -DTARGET_STM32H723 $(STRICT_CFLAGS)
ARM_LDFLAGS = -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard \
	-T firmware/STM32H723VGTx_FLASH.ld -Wl,--gc-sections \
	--specs=nosys.specs --specs=nano.specs -u _printf_float -lm

INC_DIRS = -Ifirmware/core/inc -Ifirmware/bsp -Ifirmware/control \
	-Ifirmware/safety -Ifirmware/comm -Ifirmware/rtos

SHARED_SOURCES = \
	firmware/bsp/bsp_stm32h723.c \
	firmware/bsp/encoder.c \
	firmware/bsp/usb_cdc.c \
	firmware/comm/protocol.c \
	firmware/control/identification.c \
	firmware/control/pid_controller.c \
	firmware/control/root_locus.c \
	firmware/control/simulation.c \
	firmware/control/tustin.c \
	firmware/rtos/tasks.c \
	firmware/safety/safety_fsm.c \
	firmware/safety/supervisor.c

TARGET_SOURCES = $(SHARED_SOURCES) \
	firmware/core/src/startup_stm32h723vgtx.c \
	firmware/core/src/main.c

FIRMWARE_HEADERS = \
	firmware/bsp/bsp_hal.h \
	firmware/bsp/bsp_stm32h723.h \
	firmware/bsp/encoder.h \
	firmware/bsp/usb_cdc.h \
	firmware/comm/protocol.h \
	firmware/control/identification.h \
	firmware/control/pid_controller.h \
	firmware/control/root_locus.h \
	firmware/control/simulation.h \
	firmware/control/tustin.h \
	firmware/core/inc/board_config.h \
	firmware/core/inc/main.h \
	firmware/core/inc/stm32h723_regs.h \
	firmware/rtos/tasks.h \
	firmware/safety/safety_fsm.h \
	firmware/safety/supervisor.h

TEST_BINARY = build/control_math_tests
TARGET_ELF = build/firmware.elf
TARGET_BIN = build/firmware.bin

APT_PACKAGES = build-essential cmake ninja-build gcc-arm-none-eabi \
	libnewlib-arm-none-eabi dfu-util python3 python3-venv \
	python3-pip libusb-1.0-0-dev usbutils

.PHONY: help setup deps deps-system deps-web check-env \
	test-native test-cmake firmware flash dev diag-blink clean

help:
	@printf 'Comandos disponíveis:\n'
	@printf '  %-17s %s\n' 'make help' 'Exibe esta lista de comandos.'
	@printf '  %-17s %s\n' 'make setup' 'Instala dependências do sistema, dependências web e valida o ambiente.'
	@printf '  %-17s %s\n' 'make deps' 'Instala dependências do projeto sem usar APT/sudo.'
	@printf '  %-17s %s\n' 'make deps-system' 'Instala pacotes de sistema via APT (toolchain ARM, CMake, Ninja, dfu-util).'
	@printf '  %-17s %s\n' 'make deps-web' 'Instala dependências Node.js da interface web via pnpm.'
	@printf '  %-17s %s\n' 'make check-env' 'Verifica ferramentas e versões exigidas no ambiente.'
	@printf '  %-17s %s\n' 'make test-native' 'Compila e executa os testes unitários nativos em C.'
	@printf '  %-17s %s\n' 'make test-cmake' 'Configura, compila e executa os testes C via CMake/CTest.'
	@printf '  %-17s %s\n' 'make firmware' 'Compila e gera build/firmware.elf e build/firmware.bin para STM32H723VGT6.'
	@printf '  %-17s %s\n' 'make flash' 'Grava build/firmware.bin no STM32H723 via USB DFU (0483:df11).'
	@printf '  %-17s %s\n' 'make dev' 'Inicia a interface web em http://localhost:5173 (Web Serial).'
	@printf '  %-17s %s\n' 'make diag-blink' 'Compila imagem de diagnóstico do LED, sem gravá-la na placa.'
	@printf '  %-17s %s\n' 'make clean' 'Remove artefatos gerados em build/.'

setup: deps-system deps-web check-env

deps: deps-web

deps-system:
	@set -euo pipefail; \
	if ! command -v apt-get >/dev/null 2>&1; then \
		echo "Erro: apt-get não encontrado. Instale as dependências de sistema manualmente." >&2; \
		exit 1; \
	fi; \
	if [ -n "$(SUDO)" ]; then \
		sudo_cmd="$(SUDO)"; \
	elif [ "$$(id -u)" -eq 0 ]; then \
		sudo_cmd=""; \
	elif [ -n "$${SUDO_ASKPASS:-}" ]; then \
		sudo_cmd="sudo -A"; \
	else \
		sudo_cmd="sudo"; \
	fi; \
	$$sudo_cmd apt-get update; \
	$$sudo_cmd apt-get install -y --no-install-recommends $(APT_PACKAGES)

deps-web:
	@if ! command -v pnpm >/dev/null 2>&1; then \
		echo "Erro: pnpm não encontrado. Instale pnpm 11 e Node.js 22.12+ antes de executar make deps-web." >&2; \
		exit 1; \
	fi
	pnpm --dir web install --frozen-lockfile

check-env:
	@set -euo pipefail; \
	missing_required=0; \
	check_required() { \
		local command_name="$$1"; \
		if command -v "$$command_name" >/dev/null 2>&1; then \
			printf 'OK       %s: %s\n' "$$command_name" "$$(command -v "$$command_name")"; \
		else \
			printf 'AUSENTE  %s (obrigatório para verificações no host)\n' "$$command_name"; \
			missing_required=1; \
		fi; \
	}; \
	check_optional() { \
		local command_name="$$1"; \
		if command -v "$$command_name" >/dev/null 2>&1; then \
			printf 'OK       %s: %s\n' "$$command_name" "$$(command -v "$$command_name")"; \
		else \
			printf 'AUSENTE  %s (opcional para depuração via SWD)\n' "$$command_name"; \
		fi; \
	}; \
	check_required gcc; \
	check_required make; \
	check_required node; \
	check_required pnpm; \
	check_required cmake; \
	check_required ninja; \
	check_required arm-none-eabi-gcc; \
	check_required arm-none-eabi-objcopy; \
	check_required arm-none-eabi-size; \
	check_required dfu-util; \
	check_required lsusb; \
	check_optional arm-none-eabi-gdb; \
	if command -v arm-none-eabi-gcc >/dev/null 2>&1; then \
		libc_path="$$(arm-none-eabi-gcc -print-file-name=libc.a)"; \
		if [[ -f "$$libc_path" ]]; then \
			printf 'OK       newlib: %s\n' "$$libc_path"; \
		else \
			printf 'AUSENTE  newlib (instale libnewlib-arm-none-eabi)\n'; \
			missing_required=1; \
		fi; \
	fi; \
	if command -v node >/dev/null 2>&1; then \
		if node -e 'const [major, minor] = process.versions.node.split(".").map(Number); process.exit((major === 22 && minor >= 12) || major > 22 ? 0 : 1)'; then \
			printf 'OK       Node.js: %s\n' "$$(node --version)"; \
		else \
			printf 'AUSENTE  Node.js 22.12+\n'; \
			missing_required=1; \
		fi; \
	fi; \
	if command -v pnpm >/dev/null 2>&1; then \
		pnpm_version="$$(pnpm --version)"; \
		if [[ "$$pnpm_version" == 11.* ]]; then \
			printf 'OK       pnpm: %s\n' "$$pnpm_version"; \
		else \
			printf 'AUSENTE  pnpm 11 (encontrado: %s)\n' "$$pnpm_version"; \
			missing_required=1; \
		fi; \
	fi; \
	exit "$$missing_required"

test-native: $(TEST_BINARY)
	./$(TEST_BINARY)

$(TEST_BINARY): $(SHARED_SOURCES) $(FIRMWARE_HEADERS) firmware/tests/test_firmware.c
	mkdir -p build
	$(CC) $(CFLAGS) $(STRICT_CFLAGS) $(INC_DIRS) \
		$(SHARED_SOURCES) firmware/tests/test_firmware.c -lm -o $@

test-cmake:
	cmake -S . -B build/cmake-host -G Ninja
	cmake --build build/cmake-host
	ctest --test-dir build/cmake-host --output-on-failure

firmware: $(TARGET_BIN)

$(TARGET_ELF): $(TARGET_SOURCES) $(FIRMWARE_HEADERS) firmware/STM32H723VGTx_FLASH.ld
	mkdir -p build
	$(ARM_CC) $(ARM_FLAGS) $(INC_DIRS) $(TARGET_SOURCES) $(ARM_LDFLAGS) -o $@
	$(ARM_SIZE) $@

$(TARGET_BIN): $(TARGET_ELF)
	$(ARM_OBJCOPY) -O binary $< $@

flash: firmware
	@set -euo pipefail; \
	if ! lsusb -d 0483:df11 >/dev/null 2>&1; then \
		echo "Erro: STM32H723 em modo DFU (0483:df11) não encontrado via USB." >&2; \
		echo "Coloque a placa em modo DFU: segure BOOT0 -> aperte e solte NR -> solte BOOT0" >&2; \
		echo "(ou desconecte o USB-C, segure BOOT0, reconecte direto no PC e solte BOOT0)." >&2; \
		exit 1; \
	fi; \
	if [ -n "$(SUDO)" ]; then \
		sudo_cmd="$(SUDO)"; \
	elif [ "$$(id -u)" -eq 0 ]; then \
		sudo_cmd=""; \
	elif [ -n "$${SUDO_ASKPASS:-}" ]; then \
		sudo_cmd="sudo -A"; \
	else \
		sudo_cmd="sudo"; \
	fi; \
	set +e; \
	$$sudo_cmd dfu-util -a 0 -s 0x08000000:leave -D $(TARGET_BIN); \
	rc=$$?; \
	set -e; \
	if [ "$$rc" -eq 0 ]; then \
		exit 0; \
	fi; \
	if [ "$$rc" -eq 74 ] && ! lsusb -d 0483:df11 >/dev/null 2>&1; then \
		echo "Gravação DFU concluída e STM32H723 reiniciado fora do modo DFU."; \
		exit 0; \
	fi; \
	exit "$$rc"

dev:
	pnpm --dir web dev

diag-blink:
	mkdir -p build
	$(ARM_CC) -mcpu=cortex-m7 -mthumb -O1 -nostartfiles -nostdlib \
		-T firmware/STM32H723VGTx_FLASH.ld firmware/diag/blink_diag.c -o build/diag.elf
	$(ARM_OBJCOPY) -O binary build/diag.elf build/diag.bin

clean:
	rm -rf build
