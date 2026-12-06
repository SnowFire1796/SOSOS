#include "sosos/user_runtime.hpp"
#include "sosos/process.hpp"
#include "sosos/ipc.hpp"
#include "sosos/kernel.hpp"
#include "sosos/user_abi.hpp"
#include "sosos/vmm_paging.hpp"
#include "sosos/sos_image.hpp"
namespace sosos {
namespace {
constexpr uint64_t kTestSosDataAddress=64ULL*1024ULL*1024ULL*1024ULL+32ULL*1024ULL*1024ULL;
void emit8(uint8_t* code,uint32_t& size,uint8_t value) noexcept { code[size++]=value; }
void emit32(uint8_t* code,uint32_t& size,uint32_t value) noexcept {
 for(uint32_t i=0U;i<4U;++i) emit8(code,size,static_cast<uint8_t>(value>>(i*8U)));
}
void emit64(uint8_t* code,uint32_t& size,uint64_t value) noexcept {
 for(uint32_t i=0U;i<8U;++i) emit8(code,size,static_cast<uint8_t>(value>>(i*8U)));
}
void mov_rax(uint8_t* c,uint32_t& n,uint32_t v) noexcept {
 emit8(c,n,0x48U);emit8(c,n,0xC7U);emit8(c,n,0xC0U);emit32(c,n,v);
}
void mov_rdi(uint8_t* c,uint32_t& n,uint64_t v) noexcept {
 emit8(c,n,0x48U);emit8(c,n,0xBFU);emit64(c,n,v);
}
void mov_rsi(uint8_t* c,uint32_t& n,uint64_t v) noexcept {
 emit8(c,n,0x48U);emit8(c,n,0xBEU);emit64(c,n,v);
}
void mov_rdx(uint8_t* c,uint32_t& n,uint32_t v) noexcept {
 emit8(c,n,0x48U);emit8(c,n,0xC7U);emit8(c,n,0xC2U);emit32(c,n,v);
}
void mov_r10(uint8_t* c,uint32_t& n,uint64_t v) noexcept {
 emit8(c,n,0x49U);emit8(c,n,0xBAU);emit64(c,n,v);
}
uint32_t build_sender(uint8_t* code,uint64_t endpoint,bool stress=false) noexcept {
 uint32_t n=0U;
 if(stress){emit8(code,n,0xB9U);emit32(code,n,0x00800000U);emit8(code,n,0xFFU);emit8(code,n,0xC9U);emit8(code,n,0x75U);emit8(code,n,0xFCU);}mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::IpcSend));
 mov_rdi(code,n,endpoint);mov_rsi(code,n,kUserDataAddress);mov_rdx(code,n,5U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,0U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 return n;
}
uint32_t build_receiver(uint8_t* code,uint64_t endpoint,bool stress=false) noexcept {
 uint32_t n=0U;emit8(code,n,0x48U);emit8(code,n,0xB8U);emit64(code,n,kUserSecretAddress);
 emit8(code,n,0x48U);emit8(code,n,0x8BU);emit8(code,n,0x00U);
 if(stress){emit8(code,n,0xB9U);emit32(code,n,0x00800000U);emit8(code,n,0xFFU);emit8(code,n,0xC9U);emit8(code,n,0x75U);emit8(code,n,0xFCU);}
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::IpcReceive));
 mov_rdi(code,n,endpoint);mov_rsi(code,n,kUserDataAddress);mov_rdx(code,n,ipc::kPayloadBytes);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,0U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 return n;
}
bool equal_bytes(const uint8_t* a,const uint8_t* b,uint32_t n) noexcept {
 for(uint32_t i=0U;i<n;++i) if(a[i]!=b[i]) return false;
 return true;
}
}

uint32_t build_sender_burst(uint8_t* code,uint64_t endpoint) noexcept {
 uint32_t n=0U;emit8(code,n,0xB9U);emit32(code,n,9U);
 const uint32_t loop=n;
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::IpcSend));
 mov_rdi(code,n,endpoint);mov_rsi(code,n,kUserDataAddress);mov_rdx(code,n,5U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0xFFU);emit8(code,n,0xC9U);
 const uint32_t jump=n;emit8(code,n,0x75U);emit8(code,n,0U);
 code[jump+1U]=static_cast<uint8_t>(static_cast<int32_t>(loop)-static_cast<int32_t>(jump+2U));
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,0U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 return n;
}
uint32_t build_receiver_burst(uint8_t* code,uint64_t endpoint) noexcept {
 uint32_t n=0U;emit8(code,n,0x48U);emit8(code,n,0xB8U);emit64(code,n,kUserSecretAddress);
 emit8(code,n,0x48U);emit8(code,n,0x8BU);emit8(code,n,0x00U);
 emit8(code,n,0xB9U);emit32(code,n,9U);
 const uint32_t loop=n;
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::IpcReceive));
 mov_rdi(code,n,endpoint);mov_rsi(code,n,kUserDataAddress);mov_rdx(code,n,ipc::kPayloadBytes);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0xFFU);emit8(code,n,0xC9U);
 const uint32_t jump=n;emit8(code,n,0x75U);emit8(code,n,0U);
 code[jump+1U]=static_cast<uint8_t>(static_cast<int32_t>(loop)-static_cast<int32_t>(jump+2U));
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,0U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 return n;
}
uint32_t build_child_exit(uint8_t* code,uint32_t status) noexcept {
 uint32_t n=0U;mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));
 mov_rdi(code,n,status);emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x0FU);emit8(code,n,0x0BU);return n;
}
uint32_t build_parent_orphan(uint8_t* code,uint32_t child_size) noexcept {
 uint32_t n=0U;
 mov_rdi(code,n,kUserCodeAddress+128U);mov_rsi(code,n,child_size);
 mov_rdx(code,n,0U);mov_r10(code,n,0U);
 emit8(code,n,0x45U);emit8(code,n,0x31U);emit8(code,n,0xC0U); // xor r8d,r8d
 emit8(code,n,0x45U);emit8(code,n,0x31U);emit8(code,n,0xC9U); // xor r9d,r9d
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::ProcessSpawnSosSuspended));
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x48U);emit8(code,n,0xA3U);emit64(code,n,kTestSosDataAddress);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,0U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 return n;
}
uint32_t build_parent_waiter(uint8_t* code,uint32_t child_size) noexcept {
 uint32_t n=0U;
 mov_rdi(code,n,kUserCodeAddress+128U);mov_rsi(code,n,child_size);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::ProcessSpawn));
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x48U);emit8(code,n,0x89U);emit8(code,n,0xC3U); // mov rbx,rax
 emit8(code,n,0x48U);emit8(code,n,0x89U);emit8(code,n,0xDFU); // mov rdi,rbx
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::WaitProcess));
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x48U);emit8(code,n,0x83U);emit8(code,n,0xF8U);emit8(code,n,42U);
 const uint32_t wait_fail=n;emit8(code,n,0x75U);emit8(code,n,0U);
 emit8(code,n,0x48U);emit8(code,n,0x89U);emit8(code,n,0xDFU);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::ReapProcess));
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x48U);emit8(code,n,0x83U);emit8(code,n,0xF8U);emit8(code,n,42U);
 const uint32_t reap_fail=n;emit8(code,n,0x75U);emit8(code,n,0U);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,0U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 const uint32_t fail=n;
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,UINT64_MAX);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 code[wait_fail+1U]=static_cast<uint8_t>(static_cast<int32_t>(fail)-static_cast<int32_t>(wait_fail+2U));
 code[reap_fail+1U]=static_cast<uint8_t>(static_cast<int32_t>(fail)-static_cast<int32_t>(reap_fail+2U));
 return n;
}


uint32_t build_timed_receiver(uint8_t* code,uint64_t endpoint,uint64_t timeout) noexcept {
 uint32_t n=0U;mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::IpcReceiveTimed));
 mov_rdi(code,n,endpoint);mov_rsi(code,n,kUserDataAddress);mov_rdx(code,n,ipc::kPayloadBytes);mov_r10(code,n,timeout);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x48U);emit8(code,n,0x83U);emit8(code,n,0xF8U);emit8(code,n,0xFCU);
 const uint32_t jf=n;emit8(code,n,0x75U);emit8(code,n,0U);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,0U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 const uint32_t fail=n;mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,UINT64_MAX);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 code[jf+1U]=static_cast<uint8_t>(static_cast<int32_t>(fail)-static_cast<int32_t>(jf+2U));return n;
}
uint32_t build_timed_sender(uint8_t* code,uint64_t endpoint,uint64_t timeout) noexcept {
 uint32_t n=0U;emit8(code,n,0xB9U);emit32(code,n,8U);
 const uint32_t loop=n;
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::IpcSend));
 mov_rdi(code,n,endpoint);mov_rsi(code,n,kUserDataAddress);mov_rdx(code,n,5U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x48U);emit8(code,n,0x85U);emit8(code,n,0xC0U);
 const uint32_t send_fail=n;emit8(code,n,0x75U);emit8(code,n,0U);
 emit8(code,n,0xFFU);emit8(code,n,0xC9U);
 const uint32_t repeat=n;emit8(code,n,0x75U);emit8(code,n,0U);
 code[repeat+1U]=static_cast<uint8_t>(static_cast<int32_t>(loop)-static_cast<int32_t>(repeat+2U));
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::IpcSendTimed));
 mov_rdi(code,n,endpoint);mov_rsi(code,n,kUserDataAddress);mov_rdx(code,n,5U);mov_r10(code,n,timeout);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x48U);emit8(code,n,0x83U);emit8(code,n,0xF8U);emit8(code,n,0xFCU);
 const uint32_t timeout_fail=n;emit8(code,n,0x75U);emit8(code,n,0U);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,0U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 const uint32_t fail=n;
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,UINT64_MAX);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 code[send_fail+1U]=static_cast<uint8_t>(static_cast<int32_t>(fail)-static_cast<int32_t>(send_fail+2U));
 code[timeout_fail+1U]=static_cast<uint8_t>(static_cast<int32_t>(fail)-static_cast<int32_t>(timeout_fail+2U));
 return n;
}
uint32_t build_cancel_receiver(uint8_t* code,uint64_t endpoint) noexcept {
 uint32_t n=0U;mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::IpcReceive));
 mov_rdi(code,n,endpoint);mov_rsi(code,n,kUserDataAddress);mov_rdx(code,n,ipc::kPayloadBytes);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x48U);emit8(code,n,0x83U);emit8(code,n,0xF8U);emit8(code,n,0xFBU);
 const uint32_t jf=n;emit8(code,n,0x75U);emit8(code,n,0U);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,0U);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 const uint32_t fail=n;mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));mov_rdi(code,n,UINT64_MAX);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 code[jf+1U]=static_cast<uint8_t>(static_cast<int32_t>(fail)-static_cast<int32_t>(jf+2U));return n;
}
uint32_t build_cancel_manager(uint8_t* code,uint64_t endpoint,uint32_t target) noexcept {
 // The receiver may be scheduled after this manager when the thread table wraps.
 // Retry until its wait is registered; the bounded loop still fails if it never is.
 uint32_t n=0U;emit8(code,n,0xB9U);emit32(code,n,0x00010000U);
 const uint32_t retry=n;
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::IpcCancel));
 mov_rdi(code,n,endpoint);mov_rsi(code,n,target);
 emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x48U);emit8(code,n,0x85U);emit8(code,n,0xC0U);
 const uint32_t success_jump=n;emit8(code,n,0x74U);emit8(code,n,0U);
 emit8(code,n,0xFFU);emit8(code,n,0xC9U);
 const uint32_t retry_jump=n;emit8(code,n,0x75U);emit8(code,n,0U);
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));
 mov_rdi(code,n,UINT64_MAX);emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 const uint32_t success=n;
 mov_rax(code,n,static_cast<uint32_t>(user_abi::Syscall::Exit));
 mov_rdi(code,n,0U);emit8(code,n,0xCDU);emit8(code,n,0x80U);
 emit8(code,n,0x0FU);emit8(code,n,0x0BU);
 code[success_jump+1U]=static_cast<uint8_t>(static_cast<int32_t>(success)-static_cast<int32_t>(success_jump+2U));
 code[retry_jump+1U]=static_cast<uint8_t>(static_cast<int32_t>(retry)-static_cast<int32_t>(retry_jump+2U));
 return n;
}
bool user_process_ipc_self_test() noexcept {
 const uint64_t endpoint=ipc::create_endpoint();
 if(endpoint==0U) return false;
 uint8_t sender_code[128],receiver_code[128];
 const uint32_t sender_size=build_sender(sender_code,endpoint);
 const uint32_t receiver_size=build_receiver(receiver_code,endpoint);
 const ProcessHandle sender=process_create(sender_code,sender_size,true,false);
 const ProcessHandle receiver=process_create(receiver_code,receiver_size,false,true);
 if(sender==0U||receiver==0U) return false;
 const uint32_t sender_pid=process_id(sender),receiver_pid=process_id(receiver);
 if(sender_pid==0U||receiver_pid==0U||
    !ipc::grant(endpoint,sender_pid,ipc::Send)||
    !ipc::grant(endpoint,receiver_pid,ipc::Receive)) return false;
 uint64_t sender_code_pa=0U,receiver_code_pa=0U,secret_pa=0U,missing_pa=0U;
 const AddressSpaceHandle sender_space=process_address_space(sender);
 const AddressSpaceHandle receiver_space=process_address_space(receiver);
 if(!address_space_translate(sender_space,kUserCodeAddress,&sender_code_pa)||
    !address_space_translate(receiver_space,kUserCodeAddress,&receiver_code_pa)||
    sender_code_pa==receiver_code_pa||
    !address_space_translate(sender_space,kUserSecretAddress,&secret_pa)||
    address_space_translate(receiver_space,kUserSecretAddress,&missing_pa)) return false;
 static constexpr uint8_t payload[5]={'S','O','S','O','S'};
 if(!process_write_memory(sender,kUserDataAddress,payload,sizeof(payload))) return false;
 ipc::Message denied;
 if(ipc::send(endpoint,receiver_pid,denied)||ipc::receive(endpoint,sender_pid,&denied)) return false;
 serial_write("SOSOS: PASS: independent user address spaces created\n");
 if(!process_run(sender)) return false;
 serial_write("SOSOS: PASS: Ring 3 sender executed syscall IPC_SEND and exited\n");
 if(!process_run(receiver)) return false;
 serial_write("SOSOS: PASS: Ring 3 receiver handled isolation page fault and IPC_RECEIVE\n");
 uint8_t received[5];
 if(!process_read_memory(receiver,received,kUserDataAddress,sizeof(received))||
    !equal_bytes(received,payload,sizeof(payload))||
    !process_isolation_fault_seen(receiver)) return false;
 if(!process_destroy(sender)||!process_destroy(receiver)) return false;
 if(!ipc::close_endpoint(endpoint))return false;
 serial_write("SOSOS: PASS: sequential capability-checked IPC baseline verified\n");
 const uint64_t endpoint2=ipc::create_endpoint();if(endpoint2==0U)return false;
 uint8_t sender2[128],receiver2[128];
 const uint32_t sender2_size=build_sender(sender2,endpoint2,true);
 const uint32_t receiver2_size=build_receiver(receiver2,endpoint2,true);
 const ProcessHandle receiver2_handle=process_spawn(receiver2,receiver2_size,false,true);
 const ProcessHandle sender2_handle=process_spawn(sender2,sender2_size,false,false);
 if(receiver2_handle==0U||sender2_handle==0U){serial_write("SOSOS: FAIL process spawn failed\n");return false;}
 const uint32_t receiver2_pid=process_id(receiver2_handle),sender2_pid=process_id(sender2_handle);
 if(receiver2_pid==0U||sender2_pid==0U||
    !ipc::grant(endpoint2,receiver2_pid,ipc::Receive)||
    !ipc::grant(endpoint2,sender2_pid,ipc::Send)||
    !process_write_memory(sender2_handle,kUserDataAddress,payload,sizeof(payload))){
  serial_write("SOSOS: FAIL IPC grants or sender data initialization failed\n");return false;
 }
 const uint64_t switches_before=scheduler_context_switch_count();
 scheduler_start();
 const uint64_t switches_after=scheduler_context_switch_count();
 serial_write_hex(switches_after-switches_before);serial_write("\n");
 if(switches_after<switches_before+4U){serial_write("SOSOS: FAIL insufficient context switches\n");return false;}
 if(!process_is_exited(receiver2_handle)||!process_is_exited(sender2_handle)){serial_write("SOSOS: FAIL process not exited\n");return false;}
 uint8_t received2[5];
 if(!process_read_memory(receiver2_handle,received2,kUserDataAddress,sizeof(received2))){serial_write("SOSOS: FAIL user readback failed\n");return false;}
 if(!equal_bytes(received2,payload,sizeof(payload))){serial_write("SOSOS: FAIL IPC payload mismatch\n");return false;}
 if(!process_isolation_fault_seen(receiver2_handle)){serial_write("SOSOS: FAIL isolation fault not observed\n");return false;}
 serial_write("SOSOS: PASS: concurrent process isolation and IPC payload verified\n");

 // Fill the eight-slot mailbox and force the ninth sender syscall to block.
 const uint64_t burst_endpoint=ipc::create_endpoint();if(burst_endpoint==0U)return false;
 uint8_t burst_sender[128],burst_receiver[128];
 const uint32_t burst_sender_size=build_sender_burst(burst_sender,burst_endpoint);
 const uint32_t burst_receiver_size=build_receiver_burst(burst_receiver,burst_endpoint);
 const ProcessHandle burst_sender_handle=process_spawn(burst_sender,burst_sender_size,false,false);
 const ProcessHandle burst_receiver_handle=process_spawn(burst_receiver,burst_receiver_size,false,true);
 if(burst_sender_handle==0U||burst_receiver_handle==0U){serial_write("SOSOS: FAIL burst process spawn failed\n");return false;}
 const uint32_t burst_sender_pid=process_id(burst_sender_handle),burst_receiver_pid=process_id(burst_receiver_handle);
 if(!ipc::grant(burst_endpoint,burst_sender_pid,ipc::Send)||
    !ipc::grant(burst_endpoint,burst_receiver_pid,ipc::Receive)||
    !process_write_memory(burst_sender_handle,kUserDataAddress,payload,sizeof(payload))){serial_write("SOSOS: FAIL burst grant or data setup failed\n");return false;}
 scheduler_start();
 int64_t burst_sender_exit=0,burst_receiver_exit=0;
 if(!process_is_exited(burst_sender_handle)){serial_write("SOSOS: FAIL burst sender did not exit\n");return false;}
 if(!process_is_exited(burst_receiver_handle)){serial_write("SOSOS: FAIL burst receiver did not exit\n");return false;}
 if(!process_exit_code(burst_sender_handle,&burst_sender_exit)||burst_sender_exit!=0){
  serial_write("SOSOS: FAIL burst sender exit code=");serial_write_hex(static_cast<uint64_t>(burst_sender_exit));serial_write("\n");return false;}
 if(!process_exit_code(burst_receiver_handle,&burst_receiver_exit)||burst_receiver_exit!=0){
  serial_write("SOSOS: FAIL burst receiver exit code=");serial_write_hex(static_cast<uint64_t>(burst_receiver_exit));serial_write("\n");return false;}
 if(!process_reap(burst_sender_handle,0U,&burst_sender_exit)||
    !process_reap(burst_receiver_handle,0U,&burst_receiver_exit))return false;
 if(!ipc::close_endpoint(burst_endpoint))return false;
 serial_write("SOSOS: PASS: blocking IPC send backpressure and wakeup\n");

 // Exercise ProcessSpawn from a real supervisor identity. The earlier raw
 // kernel-created fixture had no LaunchApps permission, so the syscall
 // correctly rejected its child request and the test accidentally reported
 // that authorization denial as a WaitProcess failure.
 uint8_t parent_code[256]{},child_image[32]{},parent_image[320]{};
 const uint32_t child_size=build_child_exit(child_image,42U);
 const uint32_t parent_code_size=build_parent_waiter(parent_code,child_size);
 if(parent_code_size>128U){serial_write("SOSOS: FAIL parent test stub overlaps child image\n");return false;}
 for(uint32_t i=0U;i<child_size;++i)parent_code[128U+i]=child_image[i];
 sos_image::Header parent_header{};
 for(uint32_t i=0U;i<sizeof(sos_image::kMagic);++i)
  parent_header.magic[i]=sos_image::kMagic[i];
 parent_header.version=sos_image::kVersion;
 parent_header.header_size=static_cast<uint16_t>(sizeof(sos_image::Header));
 parent_header.machine=sos_image::kMachineX86_64;
 parent_header.abi_version=sos_image::kAbiVersion;
 const uint32_t parent_text_size=128U+child_size;
 parent_header.image_size=static_cast<uint32_t>(sizeof(sos_image::Header))+parent_text_size;
 parent_header.entry_offset=0U;
 parent_header.text_offset=static_cast<uint32_t>(sizeof(sos_image::Header));
 parent_header.text_size=parent_text_size;
 parent_header.stack_pages=2U;
 const auto* header_bytes=reinterpret_cast<const uint8_t*>(&parent_header);
 for(uint32_t i=0U;i<sizeof(parent_header);++i)parent_image[i]=header_bytes[i];
 for(uint32_t i=0U;i<parent_text_size;++i)
  parent_image[sizeof(parent_header)+i]=parent_code[i];
 const uint64_t parent_image_size=sizeof(parent_header)+parent_text_size;
 const ProcessHandle parent_handle=process_spawn_supervisor_sos(
     parent_image,parent_image_size,nullptr,0U,nullptr,0U);
 if(parent_handle==0U){serial_write("SOSOS: FAIL supervisor parent spawn failed\n");return false;}
 const uint32_t parent_pid=process_id(parent_handle);
 if(parent_pid==0U||!process_has_identity_permission(
      parent_pid,parent_pid,kIdentityPermissionLaunchApps)){
  serial_write("SOSOS: FAIL supervisor LaunchApps permission missing\n");return false;
 }
 scheduler_start();
 int64_t parent_exit=0;
 if(!process_is_exited(parent_handle)){serial_write("SOSOS: FAIL parent did not exit\n");return false;}
 if(!process_exit_code(parent_handle,&parent_exit)){serial_write("SOSOS: FAIL parent exit code unavailable\n");return false;}
 if(parent_exit!=0){serial_write("SOSOS: FAIL parent exit code=");serial_write_hex(static_cast<uint64_t>(parent_exit));serial_write("\n");return false;}
 if(!process_reap(parent_handle,0U,&parent_exit)){serial_write("SOSOS: FAIL parent reap failed\n");return false;}
 serial_write("SOSOS: PASS: ProcessSpawn, blocking WaitProcess, and ReapProcess\n");

 // If a parent exits without reaping its child, destroying the parent must
 // transfer the child's wait/reap authority to kernel PID 0.
 uint8_t orphan_parent_code[256]{},orphan_child_code[32]{},orphan_child_image[128]{},orphan_parent_image[320]{};
 const uint32_t orphan_child_code_size=build_child_exit(orphan_child_code,42U);
 sos_image::Header orphan_child_header{};
 for(uint32_t i=0U;i<sizeof(sos_image::kMagic);++i)orphan_child_header.magic[i]=sos_image::kMagic[i];
 orphan_child_header.version=sos_image::kVersion;
 orphan_child_header.header_size=static_cast<uint16_t>(sizeof(sos_image::Header));
 orphan_child_header.machine=sos_image::kMachineX86_64;
 orphan_child_header.abi_version=sos_image::kAbiVersion;
 orphan_child_header.image_size=static_cast<uint32_t>(sizeof(sos_image::Header))+orphan_child_code_size;
 orphan_child_header.entry_offset=0U;
 orphan_child_header.text_offset=static_cast<uint32_t>(sizeof(sos_image::Header));
 orphan_child_header.text_size=orphan_child_code_size;
 orphan_child_header.bss_size=sizeof(uint64_t);
 orphan_child_header.stack_pages=2U;
 const auto* orphan_child_header_bytes=reinterpret_cast<const uint8_t*>(&orphan_child_header);
 for(uint32_t i=0U;i<sizeof(orphan_child_header);++i)orphan_child_image[i]=orphan_child_header_bytes[i];
 for(uint32_t i=0U;i<orphan_child_code_size;++i)
  orphan_child_image[sizeof(orphan_child_header)+i]=orphan_child_code[i];
 const uint32_t orphan_child_size=orphan_child_header.image_size;
 const uint32_t orphan_parent_size=build_parent_orphan(orphan_parent_code,orphan_child_size);
 if(orphan_parent_size==0U||orphan_parent_size>128U)return false;
 for(uint32_t i=0U;i<orphan_child_size;++i)orphan_parent_code[128U+i]=orphan_child_image[i];
 const uint32_t orphan_text_size=128U+orphan_child_size;
 sos_image::Header orphan_header{};
 for(uint32_t i=0U;i<sizeof(sos_image::kMagic);++i)
  orphan_header.magic[i]=sos_image::kMagic[i];
 orphan_header.version=sos_image::kVersion;
 orphan_header.header_size=static_cast<uint16_t>(sizeof(sos_image::Header));
 orphan_header.machine=sos_image::kMachineX86_64;
 orphan_header.abi_version=sos_image::kAbiVersion;
 orphan_header.image_size=static_cast<uint32_t>(sizeof(sos_image::Header))+orphan_text_size;
 orphan_header.entry_offset=0U;
 orphan_header.text_offset=static_cast<uint32_t>(sizeof(sos_image::Header));
 orphan_header.text_size=orphan_text_size;
 orphan_header.bss_size=sizeof(uint64_t);
 orphan_header.stack_pages=2U;
 const auto* orphan_header_bytes=reinterpret_cast<const uint8_t*>(&orphan_header);
 for(uint32_t i=0U;i<sizeof(orphan_header);++i)orphan_parent_image[i]=orphan_header_bytes[i];
 for(uint32_t i=0U;i<orphan_text_size;++i)
  orphan_parent_image[sizeof(orphan_header)+i]=orphan_parent_code[i];
 const uint64_t orphan_image_size=sizeof(orphan_header)+orphan_text_size;
 const ProcessHandle orphan_parent=process_spawn_supervisor_sos(
     orphan_parent_image,orphan_image_size,nullptr,0U,nullptr,0U);
 if(orphan_parent==0U)return false;
 scheduler_start();
 uint64_t orphan_child_raw=0U;
 int64_t orphan_parent_exit=0,orphan_child_exit=0;
 if(!process_exit_code(orphan_parent,&orphan_parent_exit)||orphan_parent_exit!=0||
    !process_read_memory(orphan_parent,&orphan_child_raw,kTestSosDataAddress,sizeof(orphan_child_raw))||
    orphan_child_raw==0U||!process_reap(orphan_parent,0U,&orphan_parent_exit))return false;
 const ProcessHandle orphan_child=orphan_child_raw;
 // The parent deliberately never resumes this child. Its exit must cancel the
 // launch-suspended orphan and let the kernel reaper reclaim its address space.
 if(process_exit_code(orphan_child,&orphan_child_exit))return false;
 serial_write("SOSOS: PASS: launch-suspended orphan terminated and kernel reaped\n");

 // Capability transfer is attenuating: a Send-only recipient cannot delegate.
 uint8_t cap_source_image[32],cap_target_image[32];
 const uint32_t cap_source_size=build_child_exit(cap_source_image,0U);
 const uint32_t cap_target_size=build_child_exit(cap_target_image,0U);
 const ProcessHandle cap_source=process_create(cap_source_image,cap_source_size,false,false);
 const ProcessHandle cap_target=process_create(cap_target_image,cap_target_size,false,false);
 if(cap_source==0U||cap_target==0U)return false;
 const uint32_t cap_source_pid=process_id(cap_source),cap_target_pid=process_id(cap_target);
 if(!ipc::grant(endpoint2,cap_source_pid,static_cast<uint8_t>(ipc::Send|ipc::Transfer))||
    !ipc::transfer(endpoint2,cap_source_pid,cap_target_pid,ipc::Send))return false;
 ipc::Message delegated{};delegated.length=1U;delegated.payload[0]='D';
 if(!ipc::send(endpoint2,cap_target_pid,delegated)||
    ipc::transfer(endpoint2,cap_target_pid,cap_source_pid,ipc::Receive))return false;
 if(ipc::revoke(endpoint2,cap_target_pid,cap_source_pid)||
    !ipc::revoke(endpoint2,cap_source_pid,cap_target_pid)||
    ipc::send(endpoint2,cap_target_pid,delegated))return false;
 serial_write("SOSOS: PASS: transfer-authorized IPC grant revocation and denial\n");
 // Re-grant explicitly so the following quota test starts with one occupied slot.
 if(!ipc::grant(endpoint2,cap_target_pid,ipc::Send))return false;
 constexpr uint32_t kGrantQuotaTest=64U;
 uint64_t quota_endpoints[kGrantQuotaTest]{};
 for(uint32_t index=0U;index<kGrantQuotaTest;++index){
  quota_endpoints[index]=ipc::create_endpoint();
  if(quota_endpoints[index]==0U)return false;
  const bool granted=ipc::grant(quota_endpoints[index],cap_target_pid,ipc::Send);
  if(granted!=(index+1U<kGrantQuotaTest))return false;
 }
 if(!process_destroy(cap_source)||!process_destroy(cap_target))return false;
 for(uint32_t index=0U;index<kGrantQuotaTest;++index)
  if(!ipc::close_endpoint(quota_endpoints[index]))return false;
 serial_write("SOSOS: PASS: attenuated capability transfer and per-process grant quota\n");


 // A Cancel-capable manager wakes a receiver blocked on an empty endpoint.
 const uint64_t cancel_endpoint=ipc::create_endpoint();if(cancel_endpoint==0U)return false;
 uint8_t cancel_receiver_code[128],cancel_manager_code[128];
 const uint32_t cancel_receiver_size=build_cancel_receiver(cancel_receiver_code,cancel_endpoint);
 const ProcessHandle cancel_receiver=process_spawn(cancel_receiver_code,cancel_receiver_size,false,false);
 if(cancel_receiver==0U)return false;
 const uint32_t cancel_receiver_pid=process_id(cancel_receiver);
 const uint32_t cancel_manager_size=build_cancel_manager(cancel_manager_code,cancel_endpoint,cancel_receiver_pid);
 const ProcessHandle cancel_manager=process_spawn(cancel_manager_code,cancel_manager_size,false,false);
 if(cancel_manager==0U)return false;
 const uint32_t cancel_manager_pid=process_id(cancel_manager);
 if(!ipc::grant(cancel_endpoint,cancel_receiver_pid,ipc::Receive)||
    !ipc::grant(cancel_endpoint,cancel_manager_pid,ipc::Cancel))return false;
 scheduler_start();
 int64_t cancel_receiver_exit=0,cancel_manager_exit=0;
 if(!process_exit_code(cancel_receiver,&cancel_receiver_exit)||cancel_receiver_exit!=0||
    !process_exit_code(cancel_manager,&cancel_manager_exit)||cancel_manager_exit!=0||
    !process_reap(cancel_manager,0U,&cancel_manager_exit)||
    !process_reap(cancel_receiver,0U,&cancel_receiver_exit)||
    !ipc::close_endpoint(cancel_endpoint))return false;
 serial_write("SOSOS: PASS: capability-authorized IPC wait cancellation\n");

 // Timed receive expires through PIT ticks and returns a stable timeout code.
 const uint64_t timeout_endpoint=ipc::create_endpoint();if(timeout_endpoint==0U)return false;
 uint8_t timed_receiver_code[128];
 const uint32_t timed_receiver_size=build_timed_receiver(timed_receiver_code,timeout_endpoint,5U);
 const ProcessHandle timed_receiver=process_spawn(timed_receiver_code,timed_receiver_size,false,false);
 if(timed_receiver==0U)return false;
 const uint32_t timed_receiver_pid=process_id(timed_receiver);
 if(!ipc::grant(timeout_endpoint,timed_receiver_pid,ipc::Receive))return false;
 scheduler_start();
 int64_t timed_receiver_exit=0;
 if(!process_exit_code(timed_receiver,&timed_receiver_exit)||timed_receiver_exit!=0||
    !process_reap(timed_receiver,0U,&timed_receiver_exit)||
    !ipc::close_endpoint(timeout_endpoint))return false;
 serial_write("SOSOS: PASS: timed IPC receive timeout and wakeup\n");

 // Fill the mailbox, then verify that a timed sender wakes with timeout.
 const uint64_t timed_send_endpoint=ipc::create_endpoint();if(timed_send_endpoint==0U)return false;
 uint8_t timed_sender_code[192];
 const uint32_t timed_sender_size=build_timed_sender(timed_sender_code,timed_send_endpoint,5U);
 const ProcessHandle timed_sender=process_spawn(timed_sender_code,timed_sender_size,false,false);
 if(timed_sender==0U)return false;
 const uint32_t timed_sender_pid=process_id(timed_sender);
 if(!ipc::grant(timed_send_endpoint,timed_sender_pid,ipc::Send)||
    !process_write_memory(timed_sender,kUserDataAddress,payload,sizeof(payload)))return false;
 scheduler_start();
 int64_t timed_sender_exit=0;
 if(!process_exit_code(timed_sender,&timed_sender_exit)||timed_sender_exit!=0||
    !process_reap(timed_sender,0U,&timed_sender_exit)||
    !ipc::close_endpoint(timed_send_endpoint))return false;
 serial_write("SOSOS: PASS: timed IPC send backpressure timeout\n");

 // Force the IPC endpoint and grant tables past their initial capacities.
 // Six processes each receive four grants: 24 live grants exceed the initial 16.
 {
  const uint8_t probe_image[]={0xB8U,0x00U,0x00U,0x00U,0x00U,0xC3U};
  uint64_t endpoints[10U]{};
  ProcessHandle probes[6U]{};
  bool growth_ok=true;
  for(uint32_t i=0U;i<10U;++i){
   endpoints[i]=ipc::create_endpoint();
   if(endpoints[i]==0U){growth_ok=false;break;}
  }
  for(uint32_t i=0U;i<6U&&growth_ok;++i){
   probes[i]=process_create(probe_image,sizeof(probe_image),false,false);
   if(probes[i]==0U){growth_ok=false;break;}
  }
  for(uint32_t process=0U;process<6U&&growth_ok;++process){
   const uint32_t pid=process_id(probes[process]);
   for(uint32_t grant_index=0U;grant_index<4U;++grant_index){
    const uint32_t endpoint_index=(process+grant_index)%10U;
    if(!ipc::grant(endpoints[endpoint_index],pid,ipc::Send)){
     growth_ok=false;break;
    }
   }
  }
  for(uint32_t i=0U;i<6U;++i)
   if(probes[i]!=0U&&!process_destroy(probes[i]))growth_ok=false;
  for(uint32_t i=0U;i<10U;++i)
   if(endpoints[i]!=0U&&!ipc::close_endpoint(endpoints[i]))growth_ok=false;
  if(!growth_ok)return false;
 }
 serial_write("SOSOS: PASS: growable IPC endpoint and grant tables with cleanup\n");

 uint8_t fault_image[2]={0x0FU,0x0BU};
 const ProcessHandle faulted_process=process_spawn(fault_image,sizeof(fault_image),false,false);
 if(faulted_process==0U)return false;
 scheduler_start();
 int64_t fault_exit=0;
 if(!process_is_exited(faulted_process)||!process_exit_code(faulted_process,&fault_exit)||fault_exit!=-14)return false;
 ipc::Message stale_message{};
 // Process exit must already have removed its grants; stale sends must still fail.
 if(ipc::send(endpoint2,sender2_pid,stale_message))return false;
 if(!ipc::close_endpoint(endpoint2)||ipc::send(endpoint2,sender2_pid,stale_message)||ipc::close_endpoint(endpoint2))return false;
 const uint64_t replacement_endpoint=ipc::create_endpoint();
 if(replacement_endpoint==0U||replacement_endpoint==endpoint2||!ipc::close_endpoint(replacement_endpoint))return false;
 int64_t receiver2_exit=0,sender2_exit=0;
 if(!process_reap(receiver2_handle,0U,&receiver2_exit)||receiver2_exit!=0||
    !process_reap(sender2_handle,0U,&sender2_exit)||sender2_exit!=0||
    !process_reap(faulted_process,0U,&fault_exit)||fault_exit!=-14)return false;
 serial_write("SOSOS: PASS: concurrent Ring 3 process preemption and blocking IPC wakeup\n");
 serial_write("SOSOS: PASS: user exception fault isolated and process reaped\n");
 return true;
}
}
