#include "sosos/user_runtime.hpp"
#include "sosos/process.hpp"
#include "sosos/sos_image.hpp"
#include "sosos/kernel.hpp"
#include "sosos/user_abi.hpp"

namespace sosos {
namespace {
constexpr uint64_t kTestSosDataAddress=64ULL*1024ULL*1024ULL*1024ULL+32ULL*1024ULL*1024ULL;
void emit8(uint8_t* code,uint32_t& size,uint8_t value) noexcept { code[size++]=value; }
void emit32(uint8_t* code,uint32_t& size,uint32_t value) noexcept {
    for(uint32_t i=0U;i<4U;++i)emit8(code,size,static_cast<uint8_t>(value>>(i*8U)));
}
void emit64(uint8_t* code,uint32_t& size,uint64_t value) noexcept {
    for(uint32_t i=0U;i<8U;++i)emit8(code,size,static_cast<uint8_t>(value>>(i*8U)));
}
void mov_rax(uint8_t* code,uint32_t& size,uint32_t value) noexcept {
    emit8(code,size,0x48U);emit8(code,size,0xC7U);emit8(code,size,0xC0U);emit32(code,size,value);
}
void mov_imm64(uint8_t* code,uint32_t& size,uint8_t opcode,uint64_t value) noexcept {
    emit8(code,size,0x48U);emit8(code,size,opcode);emit64(code,size,value);
}
void store64(uint8_t* destination,uint64_t value) noexcept {
    for(uint32_t i=0U;i<8U;++i)destination[i]=static_cast<uint8_t>(value>>(i*8U));
}
}

bool user_process_sos_self_test() noexcept {
    uint8_t image[167U];
    for(uint32_t i=0U;i<167U;++i)image[i]=0U;
    sos_image::Header header;
    auto* header_zero=reinterpret_cast<uint8_t*>(&header);
    for(uint32_t i=0U;i<sizeof(header);++i)header_zero[i]=0U;
    for (uint32_t i = 0U; i < sizeof(sos_image::kMagic); ++i)
        header.magic[i] = sos_image::kMagic[i];
    header.version = sos_image::kVersion;
    header.header_size = static_cast<uint16_t>(sizeof(sos_image::Header));
    header.machine = sos_image::kMachineX86_64;
    header.abi_version = sos_image::kAbiVersion;
    header.image_size = static_cast<uint32_t>(sizeof(image));
    header.entry_offset = 0U;
    header.text_offset = static_cast<uint32_t>(sizeof(sos_image::Header));
    header.text_size = 101U;
    header.rodata_offset = 165U;
    header.rodata_size = 1U;
    header.data_offset = 166U;
    header.data_size = 1U;
    header.bss_size = 1U;
    header.stack_pages = 2U;
    auto* raw_header = reinterpret_cast<const uint8_t*>(&header);
    for (uint32_t i = 0U; i < sizeof(header); ++i) image[i] = raw_header[i];

    // The test program validates argc, argv[0], and envp[0] on its initial
    // stack, then exits with 0. Any mismatch exits with 42.
    const uint8_t code[101U] = {
        0x48U,0x83U,0x3CU,0x24U,0x01U, 0x75U,0x4BU,
        0x48U,0x8BU,0x5CU,0x24U,0x08U, 0x80U,0x3BU,0x73U, 0x75U,0x41U,
        0x48U,0x8BU,0x5CU,0x24U,0x18U, 0x80U,0x3BU,0x4DU, 0x75U,0x37U,
        0x48U,0xBBU,0x00U,0x00U,0x00U,0x01U,0x10U,0x00U,0x00U,0x00U,
        0x80U,0x3BU,0x52U, 0x75U,0x28U,
        0x48U,0xBBU,0x00U,0x00U,0x00U,0x02U,0x10U,0x00U,0x00U,0x00U,
        0x80U,0x3BU,0x44U, 0x75U,0x19U,
        0x80U,0x7BU,0x01U,0x00U, 0x75U,0x13U,
        0xB8U,0x00U,0x00U,0x00U,0x00U,
        0x48U,0xBFU,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0xCDU,0x80U,0x0FU,0x0BU,
        0xB8U,0x00U,0x00U,0x00U,0x00U,
        0x48U,0xBFU,0x2AU,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0xCDU,0x80U,0x0FU,0x0BU
    };
    for (uint32_t i = 0U; i < sizeof(code); ++i)
        image[sizeof(header) + i] = code[i];
    image[165U] = static_cast<uint8_t>('R');
    image[166U] = static_cast<uint8_t>('D');

    const char* arguments[1U] = {"sos-selftest"};
    const char* environment[1U] = {"MODE=test"};
    const ProcessHandle process = process_spawn_sos(
        image, sizeof(image), arguments, 1U, environment, 1U);
    if (process == 0U) {
        serial_write("SOSOS: FAIL: native .sos process creation failed\n");
        return false;
    }
    scheduler_start();
    int64_t exit_code = -1;
    if (!process_is_exited(process) ||
        !process_exit_code(process, &exit_code) || exit_code != 0 ||
        !process_reap(process, 0U, &exit_code) || exit_code != 0) {
        serial_write("SOSOS: FAIL: native .sos execution, initial stack, or reap failed\n");
        return false;
    }
    serial_write("SOSOS: PASS: native .sos validation, W^X segments, Ring 3 entry, argv/envp stack, and reap\n");

    // Exercise ProcessSpawnSos through the user-visible syscall ABI.
    uint8_t launch_data[512U];
    for(uint32_t i=0U;i<512U;++i)launch_data[i]=0U;
    for(uint32_t i=0U;i<sizeof(image);++i)launch_data[i]=image[i];
    constexpr uint64_t argv_vector=kTestSosDataAddress+0x100U;
    constexpr uint64_t env_vector=kTestSosDataAddress+0x110U;
    constexpr uint64_t argv_string=kTestSosDataAddress+0x180U;
    constexpr uint64_t env_string=kTestSosDataAddress+0x1A0U;
    store64(&launch_data[0x100U],argv_string);
    store64(&launch_data[0x110U],env_string);
    const char syscall_argument[]="sos-syscall";
    const char syscall_environment[]="MODE=syscall";
    for(uint32_t i=0U;i<sizeof(syscall_argument);++i)
        launch_data[0x180U+i]=static_cast<uint8_t>(syscall_argument[i]);
    for(uint32_t i=0U;i<sizeof(syscall_environment);++i)
        launch_data[0x1A0U+i]=static_cast<uint8_t>(syscall_environment[i]);

    uint8_t parent_code[256U];
    for(uint32_t i=0U;i<256U;++i)parent_code[i]=0U;
    uint32_t n=0U;
    mov_imm64(parent_code,n,0xBFU,kTestSosDataAddress);
    mov_imm64(parent_code,n,0xBEU,sizeof(image));
    mov_imm64(parent_code,n,0xBAU,argv_vector);
    emit8(parent_code,n,0x49U);emit8(parent_code,n,0xBAU);emit64(parent_code,n,1U);
    emit8(parent_code,n,0x49U);emit8(parent_code,n,0xB8U);emit64(parent_code,n,env_vector);
    emit8(parent_code,n,0x49U);emit8(parent_code,n,0xB9U);emit64(parent_code,n,1U);
    mov_rax(parent_code,n,static_cast<uint32_t>(user_abi::Syscall::ProcessSpawnSos));
    emit8(parent_code,n,0xCDU);emit8(parent_code,n,0x80U);
    emit8(parent_code,n,0x48U);emit8(parent_code,n,0x85U);emit8(parent_code,n,0xC0U);
    const uint32_t spawn_fail=n;emit8(parent_code,n,0x74U);emit8(parent_code,n,0U);
    emit8(parent_code,n,0x48U);emit8(parent_code,n,0x89U);emit8(parent_code,n,0xC3U);
    emit8(parent_code,n,0x48U);emit8(parent_code,n,0x89U);emit8(parent_code,n,0xDFU);
    mov_rax(parent_code,n,static_cast<uint32_t>(user_abi::Syscall::WaitProcess));
    emit8(parent_code,n,0xCDU);emit8(parent_code,n,0x80U);
    emit8(parent_code,n,0x48U);emit8(parent_code,n,0x83U);emit8(parent_code,n,0xF8U);emit8(parent_code,n,0U);
    const uint32_t wait_fail=n;emit8(parent_code,n,0x75U);emit8(parent_code,n,0U);
    emit8(parent_code,n,0x48U);emit8(parent_code,n,0x89U);emit8(parent_code,n,0xDFU);
    mov_rax(parent_code,n,static_cast<uint32_t>(user_abi::Syscall::ReapProcess));
    emit8(parent_code,n,0xCDU);emit8(parent_code,n,0x80U);
    emit8(parent_code,n,0x48U);emit8(parent_code,n,0x83U);emit8(parent_code,n,0xF8U);emit8(parent_code,n,0U);
    const uint32_t reap_fail=n;emit8(parent_code,n,0x75U);emit8(parent_code,n,0U);
    mov_rax(parent_code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));
    mov_imm64(parent_code,n,0xBFU,0U);
    emit8(parent_code,n,0xCDU);emit8(parent_code,n,0x80U);emit8(parent_code,n,0x0FU);emit8(parent_code,n,0x0BU);
    const uint32_t fail=n;
    mov_rax(parent_code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));
    mov_imm64(parent_code,n,0xBFU,42U);
    emit8(parent_code,n,0xCDU);emit8(parent_code,n,0x80U);emit8(parent_code,n,0x0FU);emit8(parent_code,n,0x0BU);
    parent_code[spawn_fail+1U]=static_cast<uint8_t>(static_cast<int32_t>(fail)-static_cast<int32_t>(spawn_fail+2U));
    parent_code[wait_fail+1U]=static_cast<uint8_t>(static_cast<int32_t>(fail)-static_cast<int32_t>(wait_fail+2U));
    parent_code[reap_fail+1U]=static_cast<uint8_t>(static_cast<int32_t>(fail)-static_cast<int32_t>(reap_fail+2U));

    // ProcessSpawnSos is permission-gated. Run this syscall fixture as a
    // real supervisor rather than a kernel-created process with no identity.
    uint8_t parent_image[320U]{};
    sos_image::Header parent_header{};
    for(uint32_t i=0U;i<sizeof(sos_image::kMagic);++i)
        parent_header.magic[i]=sos_image::kMagic[i];
    parent_header.version=sos_image::kVersion;
    parent_header.header_size=static_cast<uint16_t>(sizeof(sos_image::Header));
    parent_header.machine=sos_image::kMachineX86_64;
    parent_header.abi_version=sos_image::kAbiVersion;
    parent_header.image_size=static_cast<uint32_t>(sizeof(sos_image::Header))+n;
    parent_header.entry_offset=0U;
    parent_header.text_offset=static_cast<uint32_t>(sizeof(sos_image::Header));
    parent_header.text_size=n;
    parent_header.bss_size=static_cast<uint32_t>(sizeof(launch_data));
    parent_header.stack_pages=2U;
    const auto* parent_header_bytes=reinterpret_cast<const uint8_t*>(&parent_header);
    for(uint32_t i=0U;i<sizeof(parent_header);++i)
        parent_image[i]=parent_header_bytes[i];
    for(uint32_t i=0U;i<n;++i)
        parent_image[sizeof(parent_header)+i]=parent_code[i];
    const uint64_t parent_image_size=sizeof(parent_header)+n;
    const ProcessHandle parent=process_spawn_supervisor_sos(
        parent_image,parent_image_size,nullptr,0U,nullptr,0U);
    if(parent==0U||!process_write_memory(parent,kTestSosDataAddress,launch_data,sizeof(launch_data))){
        serial_write("SOSOS: FAIL: ProcessSpawnSos syscall parent setup failed\n");
        return false;
    }
    scheduler_start();
    int64_t parent_status=-1;
    if(!process_is_exited(parent)||!process_exit_code(parent,&parent_status)||
       parent_status!=0||!process_reap(parent,0U,&parent_status)||parent_status!=0){
        serial_write("SOSOS: FAIL: ProcessSpawnSos syscall, child wait/reap, or argv/envp failed\n");
        return false;
    }
    serial_write("SOSOS: PASS: ProcessSpawnSos syscall, child argv/envp, WaitProcess, and ReapProcess\n");
    return true;
}
}
