#include "sosos/kernel.hpp"
#include "sosos/boot_validation.hpp"
#include "sosos/syscall.hpp"
#include "sosos/process.hpp"
#include "sosos/vmm_paging.hpp"
#include "sosos/user_runtime.hpp"
#include "sosos/ata_pio.hpp"
#include "sosos/fat32.hpp"
#include "sosos/storage_service.hpp"
#include "sosos/sos_image.hpp"
#include "sosos/usb_uhci.hpp"
#include "sosos/graphics.hpp"

extern "C" const uint8_t sosos_init_image_start[];
extern "C" const uint8_t sosos_init_image_end[];


namespace sosos {
namespace {
inline void out8(uint16_t port, uint8_t value) noexcept {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}
inline uint8_t in8(uint16_t port) noexcept {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}
void serial_char(char value) noexcept {
    for (uint32_t i = 0; i < 100000U; ++i) {
        if ((in8(0x3FD) & 0x20U) != 0U) {
            out8(0x3F8, static_cast<uint8_t>(value));
            return;
        }
    }
}
[[noreturn]] void halt_forever() noexcept {
    for (;;) __asm__ volatile("cli; hlt");
}
}
void serial_init() noexcept {
    out8(0x3F9, 0);
    out8(0x3FB, 0x80);
    out8(0x3F8, 3);
    out8(0x3F9, 0);
    out8(0x3FB, 3);
    out8(0x3FA, 0xC7);
    out8(0x3FC, 0x0B);
}
void serial_write(const char* text) noexcept {
    while (*text != '\0') {
        if (*text == '\n') serial_char('\r');
        serial_char(*text++);
    }
}
uint32_t serial_read(char* output,uint32_t capacity) noexcept {
    if(output==nullptr||capacity==0U)return 0U;
    uint32_t count=0U;
    while(count<capacity&&(in8(0x3FD)&0x01U)!=0U){
        output[count++]=static_cast<char>(in8(0x3F8));
    }
    return count;
}
void serial_write_hex(uint64_t value) noexcept {
    static constexpr char digits[] = "0123456789ABCDEF";
    serial_write("0x");
    for (int shift = 60; shift >= 0; shift -= 4) {
        serial_char(digits[(value >> static_cast<uint32_t>(shift)) & 0xFU]);
    }
}
}

extern "C" [[noreturn]] void kernel_main(const sosos::BootInfoV1* info) noexcept {
    sosos::serial_init();
    sosos::serial_write("SOSOS: BIOS bootloader entered x86_64 kernel\n");
    const uint64_t info_address = reinterpret_cast<uint64_t>(info);
    if (!sosos::boot::valid_boot_info(info, info_address)) {
        sosos::serial_write("SOSOS: FATAL: invalid boot information\n");
        sosos::halt_forever();
    }
    const auto* entries = reinterpret_cast<const sosos::E820Entry*>(info->memory_map_address);
    if (!sosos::boot::valid_e820_entries(entries, info->memory_map_count)) {
        sosos::serial_write("SOSOS: FATAL: invalid E820 memory map\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: boot handoff and E820 map validated\n");
    sosos::pmm_init(*info);
    const uint64_t free_before = sosos::pmm_free_pages();
    const uint64_t page = sosos::pmm_alloc_page();
    if (page == 0U || sosos::pmm_free_pages() + 1U != free_before ||
        sosos::pmm_free_page(0x100000U) || !sosos::pmm_free_page(page) ||
        sosos::pmm_free_page(page)) {
        sosos::serial_write("SOSOS: FAIL: physical allocator self-test\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PMM self-test PASS, free pages=");
    sosos::serial_write_hex(sosos::pmm_free_pages());
    sosos::serial_write("\n");
    const uint64_t run_free_before=sosos::pmm_free_pages();
    const uint64_t run_base=sosos::pmm_alloc_contiguous_pages(4U,4U,0x40000000ULL);
    if(run_base==0U||(run_base%(4U*4096U))!=0U||
       sosos::pmm_free_pages()+4U!=run_free_before||
       !sosos::pmm_free_page(run_base+4096U)||
       sosos::pmm_free_contiguous_pages(run_base,4U)||
       !sosos::pmm_free_contiguous_pages(run_base,1U)||
       !sosos::pmm_free_contiguous_pages(run_base+8192U,2U)||
       sosos::pmm_free_pages()!=run_free_before){
        sosos::serial_write("SOSOS: FATAL: contiguous PMM allocation/free validation failed\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: contiguous PMM allocation and all-or-nothing free validation\n");
    if (!sosos::pmm_buddy_ready()) {
        sosos::serial_write("SOSOS: FAIL: buddy allocator arena initialization\n");
        sosos::halt_forever();
    }
    const uint64_t heap_free_before = sosos::pmm_free_pages();
    void* heap_probe = sosos::pmm_heap_allocate(7000U);
    if (heap_probe == nullptr) {
        sosos::serial_write("SOSOS: FAIL: kernel heap allocation\n");
        sosos::halt_forever();
    }
    auto* heap_bytes = static_cast<uint8_t*>(heap_probe);
    for (uint32_t i = 0U; i < 7000U; ++i) heap_bytes[i] = static_cast<uint8_t>(i & 0xFFU);
    if (!sosos::pmm_heap_release(heap_probe) ||
        sosos::pmm_heap_release(heap_probe) ||
        sosos::pmm_free_pages() != heap_free_before) {
        sosos::serial_write("SOSOS: FAIL: kernel heap release or double-free rejection\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: buddy allocator and kernel heap allocation/free\n");

    const uint64_t slab_free_before = sosos::pmm_free_pages();
    void* slab_probe[130U];
    for (uint32_t i = 0U; i < 130U; ++i) {
        slab_probe[i] = sosos::pmm_heap_allocate(16U);
        if (slab_probe[i] == nullptr ||
            (reinterpret_cast<uintptr_t>(slab_probe[i]) & 0x0FU) != 0U) {
            sosos::serial_write("SOSOS: FAIL: kernel slab allocation or alignment\n");
            sosos::halt_forever();
        }
    }
    if (sosos::pmm_free_pages() + 2U != slab_free_before ||
        sosos::pmm_heap_release(static_cast<uint8_t*>(slab_probe[0]) + 1U)) {
        sosos::serial_write("SOSOS: FAIL: kernel slab page accounting or invalid free\n");
        sosos::halt_forever();
    }
    for (void* object : slab_probe) {
        if (!sosos::pmm_heap_release(object)) {
            sosos::serial_write("SOSOS: FAIL: kernel slab release\n");
            sosos::halt_forever();
        }
    }
    if (sosos::pmm_heap_release(slab_probe[0]) ||
        sosos::pmm_free_pages() != slab_free_before) {
        sosos::serial_write("SOSOS: FAIL: kernel slab reclamation or double-free rejection\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: kernel slab allocation, alignment, reclamation, and PMM accounting\n");

    sosos::serial_write("SOSOS: installing kernel GDT and TSS\n");
    if (!sosos::tss_init() || !sosos::tss_self_test()) {
        sosos::serial_write("SOSOS: FATAL: TSS initialization or descriptor validation failed\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: kernel GDT and TSS installed\n");
    sosos::serial_write("SOSOS: PASS: TSS descriptor and TR validated\n");
    sosos::serial_write("SOSOS: initializing IDT\n");
    sosos::idt_init();
    if (!sosos::idt_self_test()) {
        sosos::serial_write("SOSOS: FATAL: IDT IST configuration failed\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: IDT initialized\n");
    if(!sosos::keyboard_init()){
        sosos::serial_write("SOSOS: FATAL: PS/2 keyboard controller initialization failed\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: PS/2 keyboard controller and IRQ1 input path initialized\n");
    sosos::serial_write("SOSOS: PASS: IDT IST assignments validated\n");
    sosos::serial_write("SOSOS: initializing dynamic VMM\n");
    // Capture the BootInfo framebuffer descriptor before VMM removes the low identity map.
    if (!sosos::graphics::initialize(*info)) {
        sosos::serial_write("SOSOS: FATAL: invalid framebuffer descriptor\n");
        sosos::halt_forever();
    }
    if (!sosos::vmm_init()) {
        sosos::serial_write("SOSOS: FATAL: dynamic VMM initialization failed\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: dynamic VMM initialized\n");
    if (!sosos::vmm_self_test()) {
        sosos::serial_write("SOSOS: FAIL: dynamic VMM permissions or page-fault self-test\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: dynamic VMM map/unmap, W^X, NX and page-fault recovery\n");
    sosos::graphics::draw_core_desktop();
    sosos::serial_write("SOSOS: PASS: VBE framebuffer initialized and core desktop rendered\n");

    if(sosos::usb_uhci_init()){
        sosos::serial_write("SOSOS: PASS: PCI UHCI USB host controller initialized\n");
        if(sosos::usb_uhci_keyboard_present())sosos::serial_write("SOSOS: PASS: USB HID boot keyboard enumerated\n");
        if(sosos::usb_uhci_mouse_present())sosos::serial_write("SOSOS: PASS: USB HID boot mouse enumerated\n");
    }else{
        sosos::serial_write("SOSOS: USB UHCI controller unavailable; PS/2 input remains enabled\n");
    }

    sosos::pit_init(100U);
    sosos::serial_write("SOSOS: IDT + PIC + PIT initialized\n");
    if (!sosos::scheduler_init()) {
        sosos::serial_write("SOSOS: FATAL: guarded kernel-stack allocation failed\n");
        sosos::halt_forever();
    }
    if (!sosos::scheduler_stack_self_test()) {
        sosos::serial_write("SOSOS: FATAL: guarded kernel-stack or TSS.RSP0 self-test failed\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: per-thread kernel stacks, guard pages, and TSS.RSP0\n");
    if (!sosos::scheduler_thread_lifecycle_self_test()) {
        sosos::serial_write("SOSOS: FATAL: dynamic thread lifecycle self-test failed\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: dynamic thread create/suspend/resume/terminate\n");
    sosos::serial_write("SOSOS: preemptive scheduler self-test starting\n");
    sosos::scheduler_start();
    if (sosos::timer_ticks() < 3U || !sosos::scheduler_self_test()) {
        sosos::serial_write("SOSOS: FAIL: timer or scheduler self-test\n");
    } else {
        sosos::serial_write("SOSOS: PASS: timer IRQs observed, ticks=");
        sosos::serial_write_hex(sosos::timer_ticks());
        sosos::serial_write("\nSOSOS: PASS: preemptive scheduler switched tasks\nSOSOS: PASS: scheduler tasks completed\n");
    }
    if (!sosos::address_space_init()) {
        sosos::serial_write("SOSOS: FATAL: address-space manager initialization failed\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: isolated address-space manager initialized\n");
    const uint64_t as_free_before=sosos::pmm_free_pages();
    const sosos::AddressSpaceHandle as_probe=sosos::address_space_create();
    uint64_t as_frame=0U,as_translated=0U;
    const uint64_t as_permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
    if(as_probe==0U){
        sosos::serial_write("SOSOS: FAIL: address-space create self-test\n");
        sosos::halt_forever();
    }
    if(!sosos::address_space_allocate_page(as_probe,sosos::kUserCodeAddress,as_permissions,&as_frame)){
        sosos::serial_write("SOSOS: FAIL: address-space allocate self-test\n");
        sosos::halt_forever();
    }
    if(!sosos::address_space_translate(as_probe,sosos::kUserCodeAddress,&as_translated)||
       as_translated!=as_frame){
        sosos::serial_write("SOSOS: FAIL: address-space translate self-test frame=");
        sosos::serial_write_hex(as_frame);
        sosos::serial_write(" translated=");
        sosos::serial_write_hex(as_translated);
        sosos::serial_write("\n");
        sosos::halt_forever();
    }
    if(!sosos::address_space_unmap_page(as_probe,sosos::kUserCodeAddress)){
        sosos::serial_write("SOSOS: FAIL: address-space unmap self-test\n");
        sosos::halt_forever();
    }
    if(sosos::address_space_translate(as_probe,sosos::kUserCodeAddress,&as_translated)){
        sosos::serial_write("SOSOS: FAIL: address-space stale translation self-test\n");
        sosos::halt_forever();
    }
    if(!sosos::address_space_destroy(as_probe)){
        sosos::serial_write("SOSOS: FAIL: address-space destroy self-test\n");
        sosos::halt_forever();
    }
    if(sosos::pmm_free_pages()!=as_free_before){
        sosos::serial_write("SOSOS: FAIL: address-space resource reclamation before=");
        sosos::serial_write_hex(as_free_before);
        sosos::serial_write(" after=");
        sosos::serial_write_hex(sosos::pmm_free_pages());
        sosos::serial_write("\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: address-space mapping ownership, unmap, and reclamation\n");
    {
        sosos::AddressSpaceHandle stress_spaces[10U]{};
        bool stress_ok=true;
        for(uint32_t i=0U;i<10U&&stress_ok;++i){
            stress_spaces[i]=sosos::address_space_create();
            if(stress_spaces[i]==0U){stress_ok=false;break;}
            for(uint32_t page_index=0U;page_index<70U;++page_index){
                const uint64_t address=0x1000000000ULL+0x100000ULL+
                    static_cast<uint64_t>(page_index)*sosos::vmm::kPageSize;
                if(!sosos::address_space_allocate_page(stress_spaces[i],address,as_permissions)){
                    stress_ok=false;break;
                }
            }
        }
        for(uint32_t i=0U;i<10U;++i)
            if(stress_spaces[i]!=0U&&!sosos::address_space_destroy(stress_spaces[i]))stress_ok=false;
        if(!stress_ok){
            sosos::serial_write("SOSOS: FAIL: growable address-space/mapping stress\n");
            sosos::halt_forever();
        }
    }
    sosos::serial_write("SOSOS: PASS: growable address-space slots and mapping records\n");
    {
        const uint8_t process_probe_image[]={0xB8U,0x00U,0x00U,0x00U,0x00U,0xC3U};
        sosos::ProcessHandle process_probes[6U]{};
        bool process_growth_ok=true;
        for(uint32_t i=0U;i<6U;++i){
            process_probes[i]=sosos::process_create(process_probe_image,
                sizeof(process_probe_image),false,false);
            if(process_probes[i]==0U){process_growth_ok=false;break;}
        }
        for(uint32_t i=0U;i<6U;++i)
            if(process_probes[i]!=0U&&!sosos::process_destroy(process_probes[i]))
                process_growth_ok=false;
        if(!process_growth_ok){
            sosos::serial_write("SOSOS: FAIL: growable process table stress\n");
            sosos::halt_forever();
        }
    }
    sosos::serial_write("SOSOS: PASS: process table growth beyond four slots\n");
    if (!sosos::user_process_ipc_self_test()) {
        sosos::serial_write("SOSOS: FAIL: Ring 3, syscall, isolation, or IPC self-test\n");
        sosos::halt_forever();
    }
    if (!sosos::user_process_sos_self_test()) {
        sosos::serial_write("SOSOS: FAIL: native .sos loader/runtime self-test\n");
        sosos::halt_forever();
    }
    sosos::storage::ata::Device primary_disk{};
    if(sosos::storage::ata::identify(0U,&primary_disk)){
        uint8_t boot_sector[512U];
        const auto block=sosos::storage::ata::as_block_device(primary_disk);
        if(sosos::storage::read(block,0U,1U,boot_sector)&&
           boot_sector[510U]==0x55U&&boot_sector[511U]==0xAAU)
            sosos::serial_write("SOSOS: PASS: ATA PIO IDENTIFY and boot-sector read\n");
        else
            sosos::serial_write("SOSOS: WARN: ATA PIO disk found but boot-sector validation failed\n");
    }else{
        sosos::serial_write("SOSOS: WARN: no primary-master ATA device detected\n");
    }
    const uint8_t* init_image=sosos_init_image_start;
    uint64_t init_size=reinterpret_cast<uint64_t>(sosos_init_image_end)-
                       reinterpret_cast<uint64_t>(sosos_init_image_start);
    uint8_t* disk_init_buffer=nullptr;
    if(sosos::storage::service::initialize()){
        disk_init_buffer=static_cast<uint8_t*>(sosos::pmm_heap_allocate(sosos::sos_image::kMaxImageBytes));
        uint32_t loaded_size=0U;
        if(disk_init_buffer!=nullptr&&
           sosos::storage::service::read_boot_file("/INIT.SOS",disk_init_buffer,
                                                   sosos::sos_image::kMaxImageBytes,&loaded_size)&&
           loaded_size>=sizeof(sosos::sos_image::Header)){
            init_image=disk_init_buffer;
            init_size=loaded_size;
            sosos::serial_write("SOSOS: PASS: FAT32 INIT.SOS loaded from ATA PIO disk\n");
        }else{
            if(disk_init_buffer!=nullptr){(void)sosos::pmm_heap_release(disk_init_buffer);disk_init_buffer=nullptr;}
            sosos::serial_write("SOSOS: WARN: secondary ATA disk found but FAT32 INIT.SOS load failed\n");
        }
    }else{
        sosos::serial_write("SOSOS: WARN: no secondary ATA disk; using embedded Init image\n");
    }
    const char* init_argv[1U]={"init"};
    const char* init_env[1U]={"MODE=boot"};
    const sosos::ProcessHandle init_process=sosos::process_spawn_sos(
        init_image,init_size,init_argv,1U,init_env,1U);
    if(disk_init_buffer!=nullptr)(void)sosos::pmm_heap_release(disk_init_buffer);
    if(init_process==0U||!sosos::process_set_supervisor(init_process)){
        sosos::serial_write("SOSOS: FAIL: Ring 3 Init process could not be created or authorized as supervisor\n");
        sosos::halt_forever();
    }
    sosos::scheduler_start();
    int64_t init_status=-1;
    if(!sosos::process_is_exited(init_process)){
        sosos::serial_write("SOSOS: FAIL: Init process did not exit after boot test\n");
        sosos::halt_forever();
    }
    if(!sosos::process_exit_code(init_process,&init_status)){
        sosos::serial_write("SOSOS: FAIL: Init process exit status unavailable\n");
        sosos::halt_forever();
    }
    if(init_status!=0){
        sosos::serial_write("SOSOS: FAIL: Init process exit code=");
        sosos::serial_write_hex(static_cast<uint64_t>(init_status));
        sosos::serial_write("\n");
        sosos::halt_forever();
    }
    if(!sosos::process_reap(init_process,0U,&init_status)||init_status!=0){
        sosos::serial_write("SOSOS: FAIL: Init process reap failed\n");
        sosos::halt_forever();
    }
    sosos::serial_write("SOSOS: PASS: Ring 3 Init spawned input and console services, waited, and reaped children\n");
    sosos::serial_write("SOSOS: BOOT TEST COMPLETE\n");
    sosos::halt_forever();
}

extern "C" sosos::InterruptFrame* interrupt_dispatch(
    sosos::InterruptFrame* frame, uint64_t vector) noexcept {
    if (vector == 128U) {
        return sosos::syscall_dispatch(frame);
    }
    if (vector == 33U) {
        sosos::keyboard_interrupt();
        __asm__ volatile("outb %0, %1" : : "a"(static_cast<uint8_t>(0x20)), "Nd"(static_cast<uint16_t>(0x20)));
        return frame;
    }
    if (vector == 32U) {
        sosos::InterruptFrame* next_frame = sosos::scheduler_timer_interrupt(frame);
        __asm__ volatile("outb %0, %1"
                         :
                         : "a"(static_cast<uint8_t>(0x20)),
                           "Nd"(static_cast<uint16_t>(0x20)));
        return next_frame;
    }
    return frame;
}

extern "C" void exception_dispatch(uint64_t vector, uint64_t error_code,
                                  uint64_t* saved_instruction_pointer) noexcept {
    if (vector != 14U && vector != 2U && vector != 8U && vector != 18U &&
        saved_instruction_pointer != nullptr &&
        (saved_instruction_pointer[1] & 3ULL) == 3ULL &&
        sosos::process_handle_user_fault(0U, error_code, saved_instruction_pointer)) {
        return;
    }
    if (vector == 14U) {
        uint64_t fault_address;
        __asm__ volatile("mov %%cr2, %0" : "=r"(fault_address));
        if (sosos::process_handle_user_fault(fault_address, error_code,
                                             saved_instruction_pointer)) return;
        sosos::serial_write("SOSOS: page-fault dispatch address=");
        sosos::serial_write_hex(fault_address);
        sosos::serial_write(" error=");
        sosos::serial_write_hex(error_code);
        sosos::serial_write("\n");
        if (sosos::vmm_handle_page_fault(fault_address, error_code,
                                         saved_instruction_pointer)) return;
        sosos::serial_write("SOSOS: FATAL: page fault address=");
        sosos::serial_write_hex(fault_address);
    } else {
        sosos::serial_write("SOSOS: FATAL: CPU exception vector=");
        sosos::serial_write_hex(vector);
    }
    sosos::serial_write(" error=");
    sosos::serial_write_hex(error_code);
    sosos::serial_write(" rip=");
    sosos::serial_write_hex(saved_instruction_pointer == nullptr
                                ? 0U
                                : *saved_instruction_pointer);
    sosos::serial_write("\n");
    sosos::halt_forever();
}
