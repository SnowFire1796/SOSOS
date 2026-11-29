#include "sosos/syscall.hpp"
#include "sosos/ipc.hpp"
#include "sosos/kernel.hpp"
#include "sosos/process.hpp"
#include "sosos/user_abi.hpp"

namespace sosos {
namespace {
constexpr int64_t kErrorInvalid = -1;
constexpr int64_t kErrorDenied = -2;
constexpr int64_t kErrorFault = -3;
constexpr int64_t kErrorTimeout = -4;
constexpr int64_t kErrorCancelled = -5;
}
InterruptFrame* syscall_dispatch(InterruptFrame* frame) noexcept {
    if (frame==nullptr) return frame;
    const uint32_t pid=process_current_id();
    if (pid==0U || (frame->cs & 3ULL)!=3ULL) {
        frame->rax=static_cast<uint64_t>(kErrorDenied); return frame;
    }
    const auto number=static_cast<user_abi::Syscall>(frame->rax);
    switch(number) {
    case user_abi::Syscall::Exit:
        process_request_exit(frame,static_cast<int64_t>(frame->rdi));
        return frame;
    case user_abi::Syscall::Yield:
        frame->rax=0U;
        return frame;
    case user_abi::Syscall::ConsoleWrite: {
        if (frame->rdx==0U || frame->rdx>128U) {
            frame->rax=static_cast<uint64_t>(kErrorInvalid); return frame;
        }
        char buffer[129];
        if (!process_copy_from_user(buffer,frame->rdi,frame->rdx)) {
            frame->rax=static_cast<uint64_t>(kErrorFault); return frame;
        }
        buffer[frame->rdx]='\0';
        serial_write(buffer);
        frame->rax=frame->rdx;
        return frame;
    }
    case user_abi::Syscall::WaitProcess: {
        InterruptFrame* next=process_wait_dispatch(frame->rdi,frame);
        if(next==frame){serial_write("SOSOS: DEBUG: WaitProcess pid=");serial_write_hex(pid);serial_write(" handle=");serial_write_hex(frame->rdi);serial_write(" result=");serial_write_hex(frame->rax);serial_write("\n");}
        return next;
    }
    case user_abi::Syscall::ProcessSpawn: {
        if(frame->rsi==0U||frame->rsi>4096U){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        void* image=pmm_heap_allocate(frame->rsi);
        if(image==nullptr){serial_write("SOSOS: DEBUG: ProcessSpawn heap allocation failed\n");
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        if(!process_copy_from_user(image,frame->rdi,frame->rsi)){
            serial_write("SOSOS: DEBUG: ProcessSpawn user copy failed\n");
            (void)pmm_heap_release(image);
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        const ProcessHandle child=process_spawn(static_cast<const uint8_t*>(image),
                                                frame->rsi,false,false);
        (void)pmm_heap_release(image);
        frame->rax=child==0U?static_cast<uint64_t>(kErrorFault):child;
        serial_write("SOSOS: DEBUG: ProcessSpawn parent=");serial_write_hex(pid);serial_write(" child=");serial_write_hex(child);serial_write("\n");
        return frame;
    }
    case user_abi::Syscall::ReapProcess: {
        int64_t exit_code = 0;
        if (!process_reap(frame->rdi,pid,&exit_code)) {
            serial_write("SOSOS: DEBUG: ReapProcess denied pid=");serial_write_hex(pid);serial_write(" handle=");serial_write_hex(frame->rdi);serial_write("\n");
            frame->rax=static_cast<uint64_t>(kErrorDenied); return frame;
        }
        serial_write("SOSOS: DEBUG: ReapProcess success pid=");serial_write_hex(pid);serial_write("\n");
        frame->rax=static_cast<uint64_t>(exit_code);
        return frame;
    }
    case user_abi::Syscall::IpcCancel:
        if(frame->rsi>UINT32_MAX){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        frame->rax=ipc::cancel_wait(frame->rdi,pid,static_cast<uint32_t>(frame->rsi))?0U:
                  static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::IpcTransfer:
        if(frame->rsi>UINT32_MAX||frame->rdx>UINT8_MAX){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        frame->rax=ipc::transfer(frame->rdi,pid,static_cast<uint32_t>(frame->rsi),
                                 static_cast<uint8_t>(frame->rdx))?0U:
                  static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::IpcSend:
    case user_abi::Syscall::IpcSendTimed: {
        const bool timed=number==user_abi::Syscall::IpcSendTimed;
        const uint64_t timeout=timed?frame->r10:UINT64_MAX;
        if(process_take_ipc_cancelled(pid)){frame->rax=static_cast<uint64_t>(kErrorCancelled);return frame;}
        if(process_take_ipc_timeout(pid)){frame->rax=static_cast<uint64_t>(kErrorTimeout);return frame;}
        if (frame->rdx>ipc::kPayloadBytes) {
            frame->rax=static_cast<uint64_t>(kErrorInvalid); return frame;
        }
        ipc::Message message;
        message.sender=pid;
        message.message_id=1U;
        message.length=static_cast<uint16_t>(frame->rdx);
        message.flags=0U;
        for (uint32_t i=0U;i<ipc::kPayloadBytes;++i) message.payload[i]=0U;
        if (!process_copy_from_user(message.payload,frame->rsi,frame->rdx)) {
            frame->rax=static_cast<uint64_t>(kErrorFault); return frame;
        }
        if (!ipc::send(frame->rdi,pid,message)) {
            if(timed&&timeout==0U){frame->rax=static_cast<uint64_t>(kErrorTimeout);return frame;}
            if(frame->rip>=2U&&ipc::register_sender_wait(frame->rdi,pid,timeout))
                return scheduler_block_current(frame);
            frame->rax=static_cast<uint64_t>(kErrorDenied); return frame;
        }
        frame->rax=0U;
        return frame;
    }
    case user_abi::Syscall::IpcReceive:
    case user_abi::Syscall::IpcReceiveTimed: {
        const bool timed=number==user_abi::Syscall::IpcReceiveTimed;
        const uint64_t timeout=timed?frame->r10:UINT64_MAX;
        if(process_take_ipc_cancelled(pid)){frame->rax=static_cast<uint64_t>(kErrorCancelled);return frame;}
        if(process_take_ipc_timeout(pid)){frame->rax=static_cast<uint64_t>(kErrorTimeout);return frame;}
        if (frame->rdx>ipc::kPayloadBytes) {
            frame->rax=static_cast<uint64_t>(kErrorInvalid); return frame;
        }
        ipc::Message message;
        if (!ipc::receive(frame->rdi,pid,&message)) {
            if(timed&&timeout==0U){frame->rax=static_cast<uint64_t>(kErrorTimeout);return frame;}
            if(frame->rip>=2U&&ipc::register_receiver_wait(frame->rdi,pid,timeout))
                return scheduler_block_current(frame);
            frame->rax=static_cast<uint64_t>(kErrorDenied); return frame;
        }
        if (message.length>frame->rdx ||
            !process_copy_to_user(frame->rsi,message.payload,message.length)) {
            frame->rax=static_cast<uint64_t>(kErrorFault); return frame;
        }
        frame->rax=message.length;
        return frame;
    }
    default:
        frame->rax=static_cast<uint64_t>(kErrorInvalid);
        return frame;
    }
}
}
