BUILD_DIR ?= build
SOSOS_TARGET ?= x86_64-elf
CLANG ?= clang
CLANGXX ?= clang++
LD_LLD ?= ld.lld
READELF ?= readelf

CXXFLAGS := --target=$(SOSOS_TARGET) -std=c++20 -O2 -g -ffreestanding \
	-fno-exceptions -fno-rtti -fno-stack-protector -fno-pic -fno-pie \
	-fno-threadsafe-statics -fno-use-cxa-atexit -fno-unwind-tables \
	-fno-asynchronous-unwind-tables -mno-red-zone -mcmodel=kernel \
	-Wall -Wextra -Werror -ffile-prefix-map=$(CURDIR)=. -Ikernel/include
ASFLAGS := --target=$(SOSOS_TARGET) -ffreestanding -fno-pic -fno-pie
LDFLAGS := -nostdlib -static -z max-page-size=0x1000 --build-id=none \
	-T linker/x86_64.ld

KERNEL := $(BUILD_DIR)/sosos-kernel.elf
OBJECTS := $(BUILD_DIR)/entry.o $(BUILD_DIR)/main.o

.PHONY: all clean verify toolchain-info

all: $(KERNEL)

$(BUILD_DIR):
	mkdir -p $@

$(BUILD_DIR)/entry.o: kernel/arch/x86_64/entry.S | $(BUILD_DIR)
	$(CLANG) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/main.o: kernel/core/main.cpp kernel/include/sosos/boot_info.hpp | $(BUILD_DIR)
	$(CLANGXX) $(CXXFLAGS) -c $< -o $@

$(KERNEL): $(OBJECTS) linker/x86_64.ld
	$(LD_LLD) $(LDFLAGS) $(OBJECTS) -o $@

verify: $(KERNEL)
	sh tests/check_kernel_elf.sh $(KERNEL) $(READELF)

toolchain-info:
	$(CLANGXX) --version
	$(LD_LLD) --version
	$(READELF) --version

clean:
	rm -rf $(BUILD_DIR)
