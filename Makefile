BUILD_DIR ?= build
ACCOUNT_DB ?=
ACCOUNT_DB_ARG := $(if $(strip $(ACCOUNT_DB)),--file ACCOUNTS.DB=$(ACCOUNT_DB),)
-include $(wildcard $(BUILD_DIR)/*.d)
CXX_STD ?= c++20
CLANG ?= clang
CLANGXX ?= clang++
LD_LLD ?= ld.lld
OBJCOPY ?= llvm-objcopy
READELF ?= readelf
OBJDUMP ?= llvm-objdump
QEMU ?= qemu-system-x86_64
# Keep normal QEMU test logs small; opt into per-interrupt tracing only when diagnosing a failure.
QEMU_DEBUG ?= 0
QEMU_DEBUG_FLAGS = -d guest_errors,cpu_reset -D $(BUILD_DIR)/qemu-debug.log
ifeq ($(QEMU_DEBUG),1)
QEMU_DEBUG_FLAGS = -d int,cpu_reset -D $(BUILD_DIR)/qemu-debug.log
endif
CXXFLAGS := --target=x86_64-elf -std=$(CXX_STD) -O2 -g -MMD -MP -ffreestanding -fno-builtin -mgeneral-regs-only -fno-exceptions -fno-rtti -fno-stack-protector -fno-pic -fno-pie -fno-threadsafe-statics -fno-use-cxa-atexit -fno-unwind-tables -fno-asynchronous-unwind-tables -mno-red-zone -mcmodel=kernel -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Ikernel/include
ASFLAGS := --target=x86_64-elf -ffreestanding -fno-pic -fno-pie
USER_CXXFLAGS := --target=x86_64-elf -std=$(CXX_STD) -O2 -g -MMD -MP -ffreestanding -fno-builtin -fno-exceptions -fno-rtti -fno-stack-protector -fno-pic -fno-pie -fno-threadsafe-statics -fno-use-cxa-atexit -mgeneral-regs-only -mno-red-zone -mcmodel=large -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include -Ikernel/include -Ithird_party/argon2/include
KERNEL_OBJS := $(BUILD_DIR)/entry.o $(BUILD_DIR)/gdt.o $(BUILD_DIR)/interrupts.o $(BUILD_DIR)/keyboard.o $(BUILD_DIR)/usb_uhci.o $(BUILD_DIR)/tss.o $(BUILD_DIR)/main.o $(BUILD_DIR)/pmm.o $(BUILD_DIR)/idt.o $(BUILD_DIR)/pit.o $(BUILD_DIR)/scheduler.o $(BUILD_DIR)/vmm.o $(BUILD_DIR)/address_space.o $(BUILD_DIR)/process.o $(BUILD_DIR)/ipc.o $(BUILD_DIR)/syscall.o $(BUILD_DIR)/user_runtime.o $(BUILD_DIR)/sos_runtime.o $(BUILD_DIR)/ata_pio.o $(BUILD_DIR)/storage_service.o $(BUILD_DIR)/memory.o $(BUILD_DIR)/user_entry.o $(BUILD_DIR)/init_image.o $(BUILD_DIR)/graphics.o
.PHONY: test-desktop-shell-view test-desktop-environment test-desktop-chrome test-desktop-shell all clean verify test test-static test-qemu test-pmm-ranges test-boot-info test-vmm-paging test-interrupt-frame test-tss test-kernel-stack test-thread-handle test-user-abi test-address-space test-process-list test-resource-ownership test-shared-memory-policy test-process-handle test-ipc test-memory-runs test-buddy test-sos-image test-service-registry test-file-service-protocol test-file-authorization test-storage-foundation test-ata-flush-policy test-shell test-shell-runtime test-vfs test-fat32 test-keyboard-scancode test-argon2-verify test-input-protocol test-input-router test-graphics-format test-ui test-input-devices test-software-renderer test-accounts test-account-store test-login-throttle test-unicode-text test-font-service test-ui-runtime test-display-service test-window-manager test-window-manager-runtime test-window-manager-authority test-desktop-shell test-desktop-environment test-desktop-chrome test-desktop-shell-view test-service-stacking test-terminal-profiles test-desktop-protocol verify-user toolchain-info
all: $(BUILD_DIR)/sosos.img $(BUILD_DIR)/storage.img
$(BUILD_DIR):
	mkdir -p $@
$(BUILD_DIR)/entry.o: kernel/arch/x86_64/entry.S | $(BUILD_DIR)
	$(CLANG) $(ASFLAGS) -c $< -o $@
$(BUILD_DIR)/gdt.o: kernel/arch/x86_64/gdt.S | $(BUILD_DIR)
	$(CLANG) $(ASFLAGS) -c $< -o $@
$(BUILD_DIR)/interrupts.o: kernel/arch/x86_64/interrupts.S | $(BUILD_DIR)
	$(CLANG) $(ASFLAGS) -c $< -o $@
$(BUILD_DIR)/keyboard.o: kernel/arch/x86_64/keyboard.cpp kernel/include/sosos/keyboard.hpp | $(BUILD_DIR)
	$(CLANGXX) $(CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/usb_uhci.o: kernel/arch/x86_64/usb_uhci.cpp kernel/include/sosos/usb_uhci.hpp | $(BUILD_DIR)
	$(CLANGXX) $(CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/ata_pio.o: kernel/arch/x86_64/ata_pio.cpp kernel/include/sosos/ata_pio.hpp kernel/include/sosos/block_device.hpp | $(BUILD_DIR)
	$(CLANGXX) $(CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/user_entry.o: kernel/arch/x86_64/user_entry.S | $(BUILD_DIR)
	$(CLANG) $(ASFLAGS) -c $< -o $@
$(BUILD_DIR)/user_memory.o: user/runtime_memory.cpp | $(BUILD_DIR)
	$(CLANGXX) $(USER_CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/user_crt0.o: user/crt0.S | $(BUILD_DIR)
	$(CLANG) $(ASFLAGS) -c $< -o $@
$(BUILD_DIR)/sample.o: user/sample/main.cpp user/include/sosos/runtime.hpp user/include/sosos/desktop_protocol.hpp user/include/sosos/software_renderer.hpp user/include/sosos/input_protocol.hpp user/include/sosos/input_router.hpp kernel/include/sosos/vmm_paging.hpp kernel/include/sosos/user_abi.hpp | $(BUILD_DIR)
	$(CLANGXX) $(USER_CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/sample.elf: $(BUILD_DIR)/sample.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o user/linker/x86_64.ld
	$(LD_LLD) -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T user/linker/x86_64.ld $(BUILD_DIR)/sample.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o -o $@
$(BUILD_DIR)/sample.sos: $(BUILD_DIR)/sample.elf tools/mk_sos.py
	python3 tools/mk_sos.py $< $@ --stack-pages=8

$(BUILD_DIR)/window_manager.o: user/sample/main.cpp user/include/sosos/runtime.hpp user/include/sosos/desktop_protocol.hpp user/include/sosos/software_renderer.hpp user/include/sosos/input_protocol.hpp user/include/sosos/input_router.hpp user/include/sosos/window_manager_dispatcher.hpp user/include/sosos/window_manager_runtime.hpp user/include/sosos/window_manager.hpp user/include/sosos/window_recovery.hpp user/include/sosos/file_client.hpp user/include/sosos/file_service_protocol.hpp user/include/sosos/service_protocol.hpp kernel/include/sosos/vmm_paging.hpp kernel/include/sosos/user_abi.hpp | $(BUILD_DIR)
	$(CLANGXX) $(USER_CXXFLAGS) -DSOSOS_WINDOW_MANAGER_IMAGE=1 -c $< -o $@
$(BUILD_DIR)/window_manager.elf: $(BUILD_DIR)/window_manager.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o user/linker/x86_64.ld
	$(LD_LLD) -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T user/linker/x86_64.ld $(BUILD_DIR)/window_manager.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o -o $@
$(BUILD_DIR)/window_manager.sos: $(BUILD_DIR)/window_manager.elf tools/mk_sos.py
	python3 tools/mk_sos.py $< $@ --stack-pages=8
$(BUILD_DIR)/input.o: user/input/main.cpp user/include/sosos/runtime.hpp user/include/sosos/keyboard_scancode.hpp user/include/sosos/input_protocol.hpp user/include/sosos/input_router.hpp user/include/sosos/desktop_protocol.hpp user/include/sosos/service_protocol.hpp user/include/sosos/service_stacking.hpp | $(BUILD_DIR)
	$(CLANGXX) $(USER_CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/input.elf: $(BUILD_DIR)/input.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o user/linker/x86_64.ld
	$(LD_LLD) -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T user/linker/x86_64.ld $(BUILD_DIR)/input.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o -o $@
$(BUILD_DIR)/input.sos: $(BUILD_DIR)/input.elf tools/mk_sos.py
	python3 tools/mk_sos.py $< $@
$(BUILD_DIR)/console.o: user/console/main.cpp user/include/sosos/runtime.hpp user/include/sosos/service_protocol.hpp user/include/sosos/file_client.hpp user/include/sosos/file_service_protocol.hpp user/include/sosos/shell_runtime.hpp user/include/sosos/terminal_profiles.hpp user/include/sosos/input_protocol.hpp kernel/include/sosos/sos_image.hpp kernel/include/sosos/vfs.hpp | $(BUILD_DIR)
	$(CLANGXX) $(USER_CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/console.elf: $(BUILD_DIR)/console.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o user/linker/x86_64.ld
	$(LD_LLD) -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T user/linker/x86_64.ld $(BUILD_DIR)/console.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o -o $@
$(BUILD_DIR)/console.sos: $(BUILD_DIR)/console.elf tools/mk_sos.py
	python3 tools/mk_sos.py $< $@ --stack-pages=8
$(BUILD_DIR)/filesystem.o: user/filesystem/main.cpp user/include/sosos/runtime.hpp user/include/sosos/service_protocol.hpp user/include/sosos/file_service_protocol.hpp user/include/sosos/file_authorization.hpp kernel/include/sosos/ramfs_vfs.hpp kernel/include/sosos/vfs.hpp kernel/include/sosos/vmm_paging.hpp kernel/include/sosos/ramfs.hpp kernel/include/sosos/fat32.hpp kernel/include/sosos/block_device.hpp | $(BUILD_DIR)
	$(CLANGXX) $(USER_CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/filesystem.elf: $(BUILD_DIR)/filesystem.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o user/linker/x86_64.ld
	$(LD_LLD) -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T user/linker/x86_64.ld $(BUILD_DIR)/filesystem.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o -o $@
$(BUILD_DIR)/filesystem.sos: $(BUILD_DIR)/filesystem.elf tools/mk_sos.py
	python3 tools/mk_sos.py $< $@ --stack-pages=12
$(BUILD_DIR)/display.o: user/display/main.cpp user/include/sosos/runtime.hpp user/include/sosos/software_renderer.hpp user/include/sosos/display_service.hpp user/include/sosos/desktop_protocol.hpp user/include/sosos/service_protocol.hpp user/include/sosos/service_stacking.hpp kernel/include/sosos/vmm_paging.hpp | $(BUILD_DIR)
	$(CLANGXX) $(USER_CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/display.elf: $(BUILD_DIR)/display.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o user/linker/x86_64.ld
	$(LD_LLD) -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T user/linker/x86_64.ld $(BUILD_DIR)/display.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o -o $@
$(BUILD_DIR)/display.sos: $(BUILD_DIR)/display.elf tools/mk_sos.py
	python3 tools/mk_sos.py $< $@ --stack-pages=8
$(BUILD_DIR)/font.o: user/font/main.cpp user/include/sosos/runtime.hpp user/include/sosos/service_protocol.hpp user/include/sosos/font_service_protocol.hpp user/include/sosos/software_renderer.hpp user/include/sosos/unicode_text.hpp user/include/sosos/unicode_bidi_data.hpp user/include/sosos/unicode_grapheme_data.hpp kernel/include/sosos/vmm_paging.hpp third_party/amiri/ArabicFont_Amiri16.h third_party/amiri/ArabicFont.h | $(BUILD_DIR)
	$(CLANGXX) $(USER_CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/font.elf: $(BUILD_DIR)/font.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o user/linker/x86_64.ld
	$(LD_LLD) -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T user/linker/x86_64.ld $(BUILD_DIR)/font.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o -o $@
$(BUILD_DIR)/font.sos: $(BUILD_DIR)/font.elf tools/mk_sos.py
	python3 tools/mk_sos.py $< $@
$(BUILD_DIR)/init.o: user/init/main.cpp user/include/sosos/runtime.hpp user/include/sosos/service_protocol.hpp user/include/sosos/service_registry.hpp user/include/sosos/file_client.hpp user/include/sosos/file_service_protocol.hpp kernel/include/sosos/sos_image.hpp kernel/include/sosos/vmm_paging.hpp kernel/include/sosos/vfs.hpp user/include/sosos/account.hpp user/include/sosos/account_store.hpp user/include/sosos/argon2_verify.hpp user/include/sosos/desktop_protocol.hpp user/include/sosos/session.hpp third_party/argon2/include/argon2.h | $(BUILD_DIR)
	$(CLANGXX) $(USER_CXXFLAGS) -Oz -c $< -o $@
$(BUILD_DIR)/init_embedded_service.o: user/init/embedded_service.S $(BUILD_DIR)/console.sos $(BUILD_DIR)/filesystem.sos $(BUILD_DIR)/input.sos $(BUILD_DIR)/display.sos $(BUILD_DIR)/font.sos | $(BUILD_DIR)
	$(CLANG) $(ASFLAGS) -c $< -o $@
$(BUILD_DIR)/init-a2-argon2.o: third_party/argon2/src/argon2.c | $(BUILD_DIR)
	$(CLANG) -std=c11 -Os -mcmodel=large -ffunction-sections -fdata-sections -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mgeneral-regs-only -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c $< -o $@
$(BUILD_DIR)/init-a2-core.o: third_party/argon2/src/core.c | $(BUILD_DIR)
	$(CLANG) -std=c11 -Os -mcmodel=large -ffunction-sections -fdata-sections -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mgeneral-regs-only -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c $< -o $@
$(BUILD_DIR)/init-a2-ref.o: third_party/argon2/src/ref.c | $(BUILD_DIR)
	$(CLANG) -std=c11 -Os -mcmodel=large -ffunction-sections -fdata-sections -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mgeneral-regs-only -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c $< -o $@
$(BUILD_DIR)/init-a2-blake2.o: third_party/argon2/src/blake2/blake2b.c | $(BUILD_DIR)
	$(CLANG) -std=c11 -Os -mcmodel=large -ffunction-sections -fdata-sections -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mgeneral-regs-only -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c $< -o $@
$(BUILD_DIR)/init-a2-stubs.o: third_party/argon2/src/freestanding_stubs.c | $(BUILD_DIR)
	$(CLANG) -std=c11 -Os -mcmodel=large -ffunction-sections -fdata-sections -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mgeneral-regs-only -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c $< -o $@
$(BUILD_DIR)/init.elf: $(BUILD_DIR)/init.o $(BUILD_DIR)/init_embedded_service.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o $(BUILD_DIR)/init-a2-argon2.o $(BUILD_DIR)/init-a2-core.o $(BUILD_DIR)/init-a2-ref.o $(BUILD_DIR)/init-a2-blake2.o $(BUILD_DIR)/init-a2-stubs.o user/linker/x86_64.ld
	$(LD_LLD) -nostdlib -static --gc-sections -z max-page-size=0x1000 -z noexecstack -T user/linker/x86_64.ld $(BUILD_DIR)/init.o $(BUILD_DIR)/init_embedded_service.o $(BUILD_DIR)/user_crt0.o $(BUILD_DIR)/user_memory.o $(BUILD_DIR)/init-a2-argon2.o $(BUILD_DIR)/init-a2-core.o $(BUILD_DIR)/init-a2-ref.o $(BUILD_DIR)/init-a2-blake2.o $(BUILD_DIR)/init-a2-stubs.o -o $@
$(BUILD_DIR)/init.sos: $(BUILD_DIR)/init.elf tools/mk_sos.py
	python3 tools/mk_sos.py $< $@ --stack-pages=12
$(BUILD_DIR)/init_image.o: kernel/arch/x86_64/init_image.S $(BUILD_DIR)/init.sos | $(BUILD_DIR)
	$(CLANG) $(ASFLAGS) -c $< -o $@
$(BUILD_DIR)/%.o: kernel/core/%.cpp kernel/include/sosos/boot_info.hpp kernel/include/sosos/kernel.hpp kernel/include/sosos/pmm_ranges.hpp kernel/include/sosos/boot_validation.hpp kernel/include/sosos/vmm_paging.hpp kernel/include/sosos/interrupt_frame.hpp kernel/include/sosos/tss.hpp kernel/include/sosos/kernel_stack.hpp kernel/include/sosos/thread_handle.hpp kernel/include/sosos/user_abi.hpp kernel/include/sosos/address_space.hpp kernel/include/sosos/process_handle.hpp kernel/include/sosos/ipc.hpp kernel/include/sosos/process.hpp kernel/include/sosos/syscall.hpp kernel/include/sosos/user_runtime.hpp kernel/include/sosos/sos_image.hpp kernel/include/sosos/storage_service.hpp | $(BUILD_DIR)
	$(CLANGXX) $(CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/sosos-kernel.elf: $(KERNEL_OBJS) linker/x86_64.ld
	$(LD_LLD) -nostdlib -static -z max-page-size=0x1000 --build-id=none -z noexecstack -T linker/x86_64.ld $(KERNEL_OBJS) -o $@
$(BUILD_DIR)/kernel.bin: $(BUILD_DIR)/sosos-kernel.elf
	$(OBJCOPY) -O binary $< $@
$(BUILD_DIR)/stage1.bin: boot/bios/stage1.S boot/bios/stage1.ld | $(BUILD_DIR)
	$(CLANG) --target=i386-elf -m32 -DSTAGE2_SECTORS=32 -c $< -o $(BUILD_DIR)/stage1.o
	$(LD_LLD) -m elf_i386 -T boot/bios/stage1.ld $(BUILD_DIR)/stage1.o -o $(BUILD_DIR)/stage1.elf
	$(OBJCOPY) -O binary $(BUILD_DIR)/stage1.elf $@
$(BUILD_DIR)/layout.inc: $(BUILD_DIR)/kernel.bin $(BUILD_DIR)/sosos-kernel.elf tools/gen_layout.py
	python3 tools/gen_layout.py $(BUILD_DIR)/kernel.bin $(BUILD_DIR)/sosos-kernel.elf $@
$(BUILD_DIR)/stage2.bin: boot/bios/stage2.S boot/bios/stage2.ld $(BUILD_DIR)/layout.inc | $(BUILD_DIR)
	$(CLANG) --target=i386-elf -m32 -c $< -o $(BUILD_DIR)/stage2.o
	$(LD_LLD) -m elf_i386 -T boot/bios/stage2.ld $(BUILD_DIR)/stage2.o -o $(BUILD_DIR)/stage2.elf
	$(OBJCOPY) -O binary $(BUILD_DIR)/stage2.elf $@
$(BUILD_DIR)/sosos.img: $(BUILD_DIR)/stage1.bin $(BUILD_DIR)/stage2.bin $(BUILD_DIR)/kernel.bin tools/mkimage.py
	python3 tools/mkimage.py $(BUILD_DIR)/stage1.bin $(BUILD_DIR)/stage2.bin $(BUILD_DIR)/kernel.bin $@
$(BUILD_DIR)/storage.img: $(BUILD_DIR)/init.sos $(BUILD_DIR)/console.sos $(BUILD_DIR)/filesystem.sos $(BUILD_DIR)/sample.sos $(BUILD_DIR)/window_manager.sos tools/mkfat32.py
	python3 tools/mkfat32.py $@ --file INIT.SOS=$(BUILD_DIR)/init.sos --file CONSOLE.SOS=$(BUILD_DIR)/console.sos --file FILESYS.SOS=$(BUILD_DIR)/filesystem.sos --file SAMPLE.SOS=$(BUILD_DIR)/sample.sos --file WINMGR.SOS=$(BUILD_DIR)/window_manager.sos $(ACCOUNT_DB_ARG)
verify: $(BUILD_DIR)/sosos.img
	sh tests/check_image.sh $(BUILD_DIR)/sosos.img $(READELF)
	sh tests/check_kernel_elf.sh $(BUILD_DIR)/sosos-kernel.elf $(READELF)
$(BUILD_DIR)/test-pmm-ranges: tests/test_pmm_ranges.cpp kernel/include/sosos/pmm_ranges.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-pmm-ranges: $(BUILD_DIR)/test-pmm-ranges
	$(BUILD_DIR)/test-pmm-ranges
$(BUILD_DIR)/test-boot-info: tests/test_boot_validation.cpp kernel/include/sosos/boot_validation.hpp kernel/include/sosos/boot_info.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-boot-info: $(BUILD_DIR)/test-boot-info
	$(BUILD_DIR)/test-boot-info
$(BUILD_DIR)/test-vmm-paging: tests/test_vmm_paging.cpp kernel/include/sosos/vmm_paging.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-vmm-paging: $(BUILD_DIR)/test-vmm-paging
	$(BUILD_DIR)/test-vmm-paging
$(BUILD_DIR)/test-argon2-verify: tests/test_argon2_verify.cpp user/include/sosos/argon2_verify.hpp user/include/sosos/account_store.hpp third_party/argon2/include/argon2.h third_party/argon2/src/argon2.c third_party/argon2/src/core.c third_party/argon2/src/ref.c third_party/argon2/src/blake2/blake2b.c third_party/argon2/src/freestanding_stubs.c | $(BUILD_DIR)
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/argon2.c -o $(BUILD_DIR)/a2-argon2.o
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/core.c -o $(BUILD_DIR)/a2-core.o
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/ref.c -o $(BUILD_DIR)/a2-ref.o
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/blake2/blake2b.c -o $(BUILD_DIR)/a2-blake2.o
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/freestanding_stubs.c -o $(BUILD_DIR)/a2-stubs.o
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include -Ithird_party/argon2/include tests/test_argon2_verify.cpp $(BUILD_DIR)/a2-argon2.o $(BUILD_DIR)/a2-core.o $(BUILD_DIR)/a2-ref.o $(BUILD_DIR)/a2-blake2.o $(BUILD_DIR)/a2-stubs.o -o $@
test-argon2-verify: $(BUILD_DIR)/test-argon2-verify
	$(BUILD_DIR)/test-argon2-verify

$(BUILD_DIR)/test-unicode-text: tests/test_unicode_text.cpp tests/unicode_grapheme_conformance.hpp user/include/sosos/unicode_text.hpp user/include/sosos/unicode_bidi_data.hpp user/include/sosos/unicode_grapheme_data.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include -Ithird_party/amiri $< -o $@
test-unicode-text: $(BUILD_DIR)/test-unicode-text
	$(BUILD_DIR)/test-unicode-text

$(BUILD_DIR)/test-font-service: tests/test_font_service.cpp third_party/amiri/ArabicFont_Amiri16.h third_party/amiri/ArabicFont.h user/include/sosos/font_service_protocol.hpp user/include/sosos/psf2_font.hpp user/include/sosos/text_renderer.hpp user/include/sosos/unicode_text.hpp user/include/sosos/unicode_bidi_data.hpp user/include/sosos/unicode_grapheme_data.hpp user/include/sosos/software_renderer.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include -Ithird_party/amiri $< -o $@
test-font-service: $(BUILD_DIR)/test-font-service
	$(BUILD_DIR)/test-font-service

$(BUILD_DIR)/account-provisioner: tools/account_provisioner.cpp user/include/sosos/account_store.hpp third_party/argon2/include/argon2.h third_party/argon2/src/argon2.c third_party/argon2/src/core.c third_party/argon2/src/ref.c third_party/argon2/src/encoding.c third_party/argon2/src/blake2/blake2b.c | $(BUILD_DIR)
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/argon2.c -o $(BUILD_DIR)/prov-argon2.o
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/core.c -o $(BUILD_DIR)/prov-core.o
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/ref.c -o $(BUILD_DIR)/prov-ref.o
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/encoding.c -o $(BUILD_DIR)/prov-encoding.o
	$(CLANG) -std=c11 -O2 -DARGON2_NO_THREADS -Ithird_party/argon2/include -Ithird_party/argon2/src -c third_party/argon2/src/blake2/blake2b.c -o $(BUILD_DIR)/prov-blake2.o
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Iuser/include -Ithird_party/argon2/include tools/account_provisioner.cpp $(BUILD_DIR)/prov-argon2.o $(BUILD_DIR)/prov-core.o $(BUILD_DIR)/prov-ref.o $(BUILD_DIR)/prov-encoding.o $(BUILD_DIR)/prov-blake2.o -o $@
account-provisioner: $(BUILD_DIR)/account-provisioner

test-static: test-window-manager-ipc-backend test-window-manager-dispatcher test-desktop-environment test-desktop-chrome test-desktop-shell-view account-provisioner test-argon2-verify test-unicode-text test-font-service test-graphics-format test-ui test-input-devices test-software-renderer test-accounts test-account-store test-login-throttle test-ui-runtime test-display-service test-service-stacking test-terminal-profiles test-window-manager test-window-manager-runtime test-window-manager-authority test-window-recovery test-desktop-apps test-desktop-protocol test-desktop-shell verify-user test-keyboard-scancode test-input-protocol test-input-router test-service-registry test-file-service-protocol test-file-authorization test-storage-foundation test-ata-flush-policy test-shell test-shell-runtime test-vfs test-fat32 verify test-pmm-ranges test-boot-info test-vmm-paging test-interrupt-frame test-tss test-kernel-stack test-thread-handle test-user-abi test-address-space test-process-list test-resource-ownership test-shared-memory-policy test-process-handle test-ipc test-memory-runs test-buddy test-sos-image
	python3 -m unittest discover -s tests -p 'test_*.py' -v
test-qemu: $(BUILD_DIR)/sosos.img $(BUILD_DIR)/storage.img
	set -e; command -v $(QEMU) >/dev/null || { echo 'QEMU is required for test-qemu' >&2; exit 127; }; rm -f $(BUILD_DIR)/qmp.sock $(BUILD_DIR)/serial.log $(BUILD_DIR)/sosos.ppm $(BUILD_DIR)/qemu-debug.log; timeout 360s $(QEMU) -machine pc,accel=tcg -cpu qemu64,+rdrand -m 256M -usb -device usb-kbd,id=usb-kbd -device usb-mouse,id=usb-mouse -drive format=raw,file=$(BUILD_DIR)/sosos.img -drive if=ide,index=1,format=raw,file=$(BUILD_DIR)/storage.img -display none -monitor none -qmp unix:$(BUILD_DIR)/qmp.sock,server=on,wait=off -serial file:$(BUILD_DIR)/serial.log -no-reboot -no-shutdown $(QEMU_DEBUG_FLAGS) & qemu_pid=$$!; trap 'kill $$qemu_pid 2>/dev/null || true; wait $$qemu_pid 2>/dev/null || true' EXIT; python3 tests/qmp_keyboard.py $(BUILD_DIR)/qmp.sock $(BUILD_DIR)/serial.log $(BUILD_DIR)/sosos.ppm; python3 tests/check_screenshot.py $(BUILD_DIR)/sosos.ppm; sleep 0.3; kill $$qemu_pid 2>/dev/null || true; wait $$qemu_pid 2>/dev/null || true; trap - EXIT; sh tests/check_serial.sh $(BUILD_DIR)/serial.log
test: test-static test-qemu
toolchain-info:
	$(CLANGXX) --version
	$(LD_LLD) --version
	$(OBJCOPY) --version
	$(READELF) --version
clean:
	rm -rf $(BUILD_DIR)
$(BUILD_DIR)/test-interrupt-frame: tests/test_interrupt_frame.cpp kernel/include/sosos/interrupt_frame.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-interrupt-frame: $(BUILD_DIR)/test-interrupt-frame
	$(BUILD_DIR)/test-interrupt-frame
$(BUILD_DIR)/test-tss: tests/test_tss.cpp kernel/include/sosos/tss.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-tss: $(BUILD_DIR)/test-tss
	$(BUILD_DIR)/test-tss
$(BUILD_DIR)/test-kernel-stack: tests/test_kernel_stack.cpp kernel/include/sosos/kernel_stack.hpp kernel/include/sosos/vmm_paging.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-kernel-stack: $(BUILD_DIR)/test-kernel-stack
	$(BUILD_DIR)/test-kernel-stack
$(BUILD_DIR)/test-thread-handle: tests/test_thread_handle.cpp kernel/include/sosos/thread_handle.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-thread-handle: $(BUILD_DIR)/test-thread-handle
	$(BUILD_DIR)/test-thread-handle
$(BUILD_DIR)/test-keyboard-scancode: tests/test_keyboard_scancode.cpp user/include/sosos/keyboard_scancode.hpp user/include/sosos/input_protocol.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Ikernel/include -Iuser/include $< -o $@
test-keyboard-scancode: $(BUILD_DIR)/test-keyboard-scancode
	$(BUILD_DIR)/test-keyboard-scancode

$(BUILD_DIR)/test-input-protocol: tests/test_input_protocol.cpp user/include/sosos/input_protocol.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-input-protocol: $(BUILD_DIR)/test-input-protocol
	$(BUILD_DIR)/test-input-protocol


$(BUILD_DIR)/test-input-router: tests/test_input_router.cpp user/include/sosos/input_router.hpp user/include/sosos/input_protocol.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-input-router: $(BUILD_DIR)/test-input-router
	$(BUILD_DIR)/test-input-router

$(BUILD_DIR)/test-user-abi: tests/test_user_abi.cpp kernel/include/sosos/user_abi.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-user-abi: $(BUILD_DIR)/test-user-abi
	$(BUILD_DIR)/test-user-abi

$(BUILD_DIR)/test-address-space: tests/test_address_space.cpp kernel/include/sosos/address_space.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-address-space: $(BUILD_DIR)/test-address-space
	$(BUILD_DIR)/test-address-space
$(BUILD_DIR)/test-process-list: tests/test_process_list.cpp kernel/include/sosos/process_list.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-process-list: $(BUILD_DIR)/test-process-list
	$(BUILD_DIR)/test-process-list

$(BUILD_DIR)/test-resource-ownership: tests/test_resource_ownership.cpp kernel/include/sosos/resource_ownership.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-resource-ownership: $(BUILD_DIR)/test-resource-ownership
	$(BUILD_DIR)/test-resource-ownership
$(BUILD_DIR)/test-shared-memory-policy: tests/test_shared_memory_policy.cpp kernel/include/sosos/shared_memory_policy.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-shared-memory-policy: $(BUILD_DIR)/test-shared-memory-policy
	$(BUILD_DIR)/test-shared-memory-policy
$(BUILD_DIR)/test-process-handle: tests/test_process_handle.cpp kernel/include/sosos/process_handle.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-process-handle: $(BUILD_DIR)/test-process-handle
	$(BUILD_DIR)/test-process-handle
$(BUILD_DIR)/test-ipc: tests/test_ipc.cpp kernel/include/sosos/ipc.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-ipc: $(BUILD_DIR)/test-ipc
	$(BUILD_DIR)/test-ipc

$(BUILD_DIR)/test-memory-runs: tests/test_memory_runs.cpp kernel/include/sosos/pmm_ranges.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-memory-runs: $(BUILD_DIR)/test-memory-runs
	$(BUILD_DIR)/test-memory-runs

$(BUILD_DIR)/test-buddy: tests/test_buddy_allocator.cpp kernel/include/sosos/buddy_allocator.hpp kernel/include/sosos/kernel_heap.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-buddy: $(BUILD_DIR)/test-buddy
	$(BUILD_DIR)/test-buddy

$(BUILD_DIR)/test-sos-image: tests/test_sos_image.cpp kernel/include/sosos/sos_image.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-sos-image: $(BUILD_DIR)/test-sos-image
	$(BUILD_DIR)/test-sos-image

$(BUILD_DIR)/test-ata-flush-policy: tests/test_ata_flush_policy.cpp kernel/include/sosos/ata_flush_policy.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-ata-flush-policy: $(BUILD_DIR)/test-ata-flush-policy
	$(BUILD_DIR)/test-ata-flush-policy

$(BUILD_DIR)/test-storage-foundation: tests/test_storage_foundation.cpp kernel/include/sosos/block_device.hpp kernel/include/sosos/ramfs.hpp kernel/include/sosos/fat32.hpp kernel/include/sosos/service_supervisor.hpp user/include/sosos/shell.hpp user/include/sosos/service_protocol.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Ikernel/include -Iuser/include $< -o $@
test-storage-foundation: $(BUILD_DIR)/test-storage-foundation
	$(BUILD_DIR)/test-storage-foundation

$(BUILD_DIR)/test-file-authorization: tests/test_file_authorization.cpp user/include/sosos/file_authorization.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-file-authorization: $(BUILD_DIR)/test-file-authorization
	$(BUILD_DIR)/test-file-authorization
$(BUILD_DIR)/test-shell: tests/test_shell.cpp user/include/sosos/shell.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-shell: $(BUILD_DIR)/test-shell
	$(BUILD_DIR)/test-shell
$(BUILD_DIR)/test-vfs: tests/test_vfs.cpp kernel/include/sosos/vfs.hpp kernel/include/sosos/ramfs_vfs.hpp kernel/include/sosos/ramfs.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Ikernel/include $< -o $@
test-vfs: $(BUILD_DIR)/test-vfs
	$(BUILD_DIR)/test-vfs

$(BUILD_DIR)/test-fat32: tests/test_fat32.cpp kernel/include/sosos/fat32.hpp kernel/include/sosos/block_device.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Ikernel/include $< -o $@
test-fat32: $(BUILD_DIR)/test-fat32
	$(BUILD_DIR)/test-fat32

$(BUILD_DIR)/test-file-service-protocol: tests/test_file_service_protocol.cpp user/include/sosos/file_service_protocol.hpp user/include/sosos/service_protocol.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-file-service-protocol: $(BUILD_DIR)/test-file-service-protocol
	$(BUILD_DIR)/test-file-service-protocol

$(BUILD_DIR)/test-service-registry: tests/test_service_registry.cpp user/include/sosos/service_registry.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-service-registry: $(BUILD_DIR)/test-service-registry
	$(BUILD_DIR)/test-service-registry

$(BUILD_DIR)/test-shell-runtime: tests/test_shell_runtime.cpp user/include/sosos/shell_runtime.hpp user/include/sosos/shell.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-shell-runtime: $(BUILD_DIR)/test-shell-runtime
	$(BUILD_DIR)/test-shell-runtime

.PHONY: verify-user
verify-user: $(BUILD_DIR)/init.elf $(BUILD_DIR)/console.elf $(BUILD_DIR)/filesystem.elf $(BUILD_DIR)/input.elf $(BUILD_DIR)/display.elf $(BUILD_DIR)/font.elf $(BUILD_DIR)/sample.elf $(BUILD_DIR)/window_manager.elf
	sh tests/check_user_elf.sh $(OBJDUMP) $(BUILD_DIR)/init.elf $(BUILD_DIR)/console.elf $(BUILD_DIR)/filesystem.elf $(BUILD_DIR)/input.elf $(BUILD_DIR)/display.elf $(BUILD_DIR)/sample.elf $(BUILD_DIR)/window_manager.elf

$(BUILD_DIR)/test-graphics-format: tests/test_graphics_format.cpp kernel/include/sosos/graphics_format.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Ikernel/include $< -o $@
test-graphics-format: $(BUILD_DIR)/test-graphics-format
	$(BUILD_DIR)/test-graphics-format
$(BUILD_DIR)/test-ui: tests/test_ui.cpp user/include/sosos/ui.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include $< -o $@
test-ui: $(BUILD_DIR)/test-ui
	$(BUILD_DIR)/test-ui

$(BUILD_DIR)/test-window-manager: tests/test_window_manager.cpp user/include/sosos/window_manager.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-window-manager: $(BUILD_DIR)/test-window-manager
	$(BUILD_DIR)/test-window-manager

$(BUILD_DIR)/test-window-manager-ipc-backend: tests/test_window_manager_ipc_backend.cpp user/include/sosos/window_manager_ipc_backend.hpp user/include/sosos/window_manager_dispatcher.hpp user/include/sosos/window_manager_runtime.hpp user/include/sosos/window_manager_authority.hpp user/include/sosos/window_manager.hpp user/include/sosos/desktop_protocol.hpp user/include/sosos/input_router.hpp user/include/sosos/input_protocol.hpp user/include/sosos/service_protocol.hpp user/include/sosos/runtime.hpp kernel/include/sosos/vmm_paging.hpp kernel/include/sosos/user_abi.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Ikernel/include -Iuser/include $< -o $@
test-window-manager-ipc-backend: $(BUILD_DIR)/test-window-manager-ipc-backend
	$(BUILD_DIR)/test-window-manager-ipc-backend

$(BUILD_DIR)/test-window-manager-dispatcher: tests/test_window_manager_dispatcher.cpp user/include/sosos/window_manager_dispatcher.hpp user/include/sosos/window_recovery.hpp user/include/sosos/window_manager_runtime.hpp user/include/sosos/window_manager_authority.hpp user/include/sosos/window_manager.hpp user/include/sosos/input_protocol.hpp user/include/sosos/input_router.hpp user/include/sosos/service_protocol.hpp kernel/include/sosos/user_abi.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Ikernel/include -Iuser/include $< -o $@
test-window-manager-dispatcher: $(BUILD_DIR)/test-window-manager-dispatcher
	$(BUILD_DIR)/test-window-manager-dispatcher

$(BUILD_DIR)/test-window-manager-runtime: tests/test_window_manager_runtime.cpp user/include/sosos/window_manager_runtime.hpp user/include/sosos/window_manager.hpp user/include/sosos/input_protocol.hpp user/include/sosos/input_router.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-window-manager-runtime: $(BUILD_DIR)/test-window-manager-runtime
	$(BUILD_DIR)/test-window-manager-runtime
$(BUILD_DIR)/test-window-recovery: tests/test_window_recovery.cpp user/include/sosos/window_recovery.hpp user/include/sosos/window_manager_runtime.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-window-recovery: $(BUILD_DIR)/test-window-recovery
	$(BUILD_DIR)/test-window-recovery

$(BUILD_DIR)/test-window-manager-authority: tests/test_window_manager_authority.cpp user/include/sosos/window_manager_authority.hpp user/include/sosos/window_manager.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-window-manager-authority: $(BUILD_DIR)/test-window-manager-authority
	$(BUILD_DIR)/test-window-manager-authority
$(BUILD_DIR)/test-desktop-apps: tests/test_desktop_apps.cpp user/include/sosos/desktop_apps.hpp user/include/sosos/desktop_environment.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-desktop-apps: $(BUILD_DIR)/test-desktop-apps
	$(BUILD_DIR)/test-desktop-apps

$(BUILD_DIR)/test-desktop-protocol: tests/test_desktop_protocol.cpp user/include/sosos/desktop_protocol.hpp user/include/sosos/service_protocol.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-desktop-protocol: $(BUILD_DIR)/test-desktop-protocol
	$(BUILD_DIR)/test-desktop-protocol

$(BUILD_DIR)/test-desktop-shell: tests/test_desktop_shell.cpp user/include/sosos/desktop_shell.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-desktop-shell: $(BUILD_DIR)/test-desktop-shell
	$(BUILD_DIR)/test-desktop-shell

$(BUILD_DIR)/test-desktop-environment: tests/test_desktop_environment.cpp user/include/sosos/desktop_environment.hpp user/include/sosos/desktop_shell.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-desktop-environment: $(BUILD_DIR)/test-desktop-environment
	$(BUILD_DIR)/test-desktop-environment
$(BUILD_DIR)/test-desktop-chrome: tests/test_desktop_chrome.cpp user/include/sosos/desktop_chrome.hpp user/include/sosos/desktop_environment.hpp user/include/sosos/software_renderer.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-desktop-chrome: $(BUILD_DIR)/test-desktop-chrome
	$(BUILD_DIR)/test-desktop-chrome

$(BUILD_DIR)/test-desktop-shell-view: tests/test_desktop_shell_view.cpp user/include/sosos/desktop_shell_view.hpp user/include/sosos/desktop_environment.hpp user/include/sosos/desktop_shell.hpp user/include/sosos/software_renderer.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-desktop-shell-view: $(BUILD_DIR)/test-desktop-shell-view
	$(BUILD_DIR)/test-desktop-shell-view

$(BUILD_DIR)/test-input-devices: tests/test_input_devices.cpp user/include/sosos/input_devices.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include $< -o $@
test-input-devices: $(BUILD_DIR)/test-input-devices
	$(BUILD_DIR)/test-input-devices

$(BUILD_DIR)/test-software-renderer: tests/test_software_renderer.cpp user/include/sosos/software_renderer.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include $< -o $@
test-software-renderer: $(BUILD_DIR)/test-software-renderer
	$(BUILD_DIR)/test-software-renderer
$(BUILD_DIR)/test-accounts: tests/test_accounts.cpp user/include/sosos/account.hpp user/include/sosos/session.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include $< -o $@
test-accounts: $(BUILD_DIR)/test-accounts
	$(BUILD_DIR)/test-accounts

$(BUILD_DIR)/test-account-store: tests/test_account_store.cpp user/include/sosos/account_store.hpp user/include/sosos/account.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include $< -o $@
test-account-store: $(BUILD_DIR)/test-account-store
	$(BUILD_DIR)/test-account-store
$(BUILD_DIR)/test-login-throttle: tests/test_login_throttle.cpp user/include/sosos/login_throttle.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include $< -o $@
test-login-throttle: $(BUILD_DIR)/test-login-throttle
	$(BUILD_DIR)/test-login-throttle

$(BUILD_DIR)/test-ui-runtime: tests/test_ui_runtime.cpp user/include/sosos/ui_runtime.hpp user/include/sosos/ui.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include $< -o $@
test-ui-runtime: $(BUILD_DIR)/test-ui-runtime
	$(BUILD_DIR)/test-ui-runtime

$(BUILD_DIR)/test-display-service: tests/test_display_service.cpp user/include/sosos/display_service.hpp user/include/sosos/software_renderer.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Iuser/include $< -o $@
test-display-service: $(BUILD_DIR)/test-display-service
	$(BUILD_DIR)/test-display-service

$(BUILD_DIR)/test-service-stacking: tests/test_service_stacking.cpp user/include/sosos/service_stacking.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-service-stacking: $(BUILD_DIR)/test-service-stacking
	$(BUILD_DIR)/test-service-stacking

$(BUILD_DIR)/test-terminal-profiles: tests/test_terminal_profiles.cpp user/include/sosos/terminal_profiles.hpp | $(BUILD_DIR)
	$(CLANGXX) -std=$(CXX_STD) -O2 -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow -Iuser/include $< -o $@
test-terminal-profiles: $(BUILD_DIR)/test-terminal-profiles
	$(BUILD_DIR)/test-terminal-profiles

