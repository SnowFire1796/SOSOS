#include "sosos/syscall.hpp"
#include "sosos/ipc.hpp"
#include "sosos/kernel.hpp"
#include "sosos/process.hpp"
#include "sosos/user_abi.hpp"
#include "sosos/sos_image.hpp"
#include "sosos/storage_service.hpp"
#include "sosos/block_device.hpp"
#include "sosos/keyboard.hpp"
#include "sosos/usb_uhci.hpp"
#include "sosos/vmm_paging.hpp"
#include "sosos/graphics.hpp"

namespace sosos {
namespace {
constexpr int64_t kErrorInvalid = -1;
constexpr int64_t kErrorDenied = -2;
constexpr int64_t kErrorFault = -3;
constexpr int64_t kErrorTimeout = -4;
constexpr int64_t kErrorCancelled = -5;
bool copy_user_string_vector(uint64_t source,uint64_t count,
                             char storage[16U][128U],
                             const char* output[16U]) noexcept {
    if(count>16U)return false;
    if(count==0U)return source==0U;
    if(source==0U||!user_abi::is_user_range(source,count*sizeof(uint64_t)))return false;
    for(uint64_t i=0U;i<count;++i){
        uint64_t pointer=0U;
        if(!process_copy_from_user(&pointer,source+i*sizeof(uint64_t),sizeof(uint64_t))||
           pointer==0U)return false;
        bool terminated=false;
        for(uint32_t j=0U;j<128U;++j){
            if(pointer>user_abi::kUserAddressMax-j)return false;
            char value='\0';
            if(!process_copy_from_user(&value,pointer+j,1U))return false;
            storage[i][j]=value;
            if(value=='\0'){terminated=true;break;}
        }
        if(!terminated)return false;
        output[i]=storage[i];
    }
    return true;
}
uint64_t spawn_sos_from_user(InterruptFrame* frame,uint32_t pid,bool start_suspended) noexcept {
    if(!process_has_identity_permission(pid,pid,kIdentityPermissionLaunchApps))
        return static_cast<uint64_t>(kErrorDenied);
    if(frame->rsi<sizeof(sos_image::Header)||frame->rsi>sos_image::kMaxImageBytes||
       frame->r10>16U||frame->r9>16U)return static_cast<uint64_t>(kErrorInvalid);
    char argument_storage[16U][128U];
    char environment_storage[16U][128U];
    const char* arguments[16U];
    const char* environment[16U];
    if(!copy_user_string_vector(frame->rdx,frame->r10,argument_storage,arguments)||
       !copy_user_string_vector(frame->r8,frame->r9,environment_storage,environment))
        return static_cast<uint64_t>(kErrorFault);
    void* image=pmm_heap_allocate(frame->rsi);
    if(image==nullptr)return static_cast<uint64_t>(kErrorFault);
    if(!process_copy_from_user(image,frame->rdi,frame->rsi)){
        (void)pmm_heap_release(image);
        return static_cast<uint64_t>(kErrorFault);
    }
    const ProcessHandle child=process_spawn_sos(
        static_cast<const uint8_t*>(image),frame->rsi,
        arguments,static_cast<uint32_t>(frame->r10),
        environment,static_cast<uint32_t>(frame->r9),start_suspended);
    (void)pmm_heap_release(image);
    return child==0U?static_cast<uint64_t>(kErrorFault):child;
}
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
        return scheduler_yield_current(frame);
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
    case user_abi::Syscall::ConsoleRead: {
        if(frame->rdx==0U||frame->rdx>128U){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        char buffer[128];
        const uint32_t count=serial_read(buffer,static_cast<uint32_t>(frame->rdx));
        if(count!=0U&&!process_copy_to_user(frame->rdi,buffer,count)){
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        frame->rax=count;
        return frame;
    }
    case user_abi::Syscall::ProcessSpawn: {
        if(!process_has_identity_permission(pid,pid,kIdentityPermissionLaunchApps)){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        if(frame->rsi==0U||frame->rsi>4096U){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        void* image=pmm_heap_allocate(frame->rsi);
        if(image==nullptr){frame->rax=static_cast<uint64_t>(kErrorFault);return frame;}
        if(!process_copy_from_user(image,frame->rdi,frame->rsi)){
            (void)pmm_heap_release(image);
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        const ProcessHandle child=process_spawn(static_cast<const uint8_t*>(image),
                                                frame->rsi,false,false);
        (void)pmm_heap_release(image);
        frame->rax=child==0U?static_cast<uint64_t>(kErrorFault):child;
        return frame;
    }
    case user_abi::Syscall::ProcessSpawnSos:
        frame->rax=spawn_sos_from_user(frame,pid,false);return frame;
    case user_abi::Syscall::ProcessSpawnSosSuspended:
        frame->rax=spawn_sos_from_user(frame,pid,true);return frame;
    case user_abi::Syscall::ProcessResume:
        frame->rax=(process_is_child(frame->rdi,pid)&&process_resume(frame->rdi,pid))
            ?0U:static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::ProcessTerminate:
        frame->rax=(process_terminate_child(frame->rdi,pid,static_cast<int64_t>(frame->rsi)))
            ?0U:static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::ReapProcess: {
        int64_t exit_code=0;
        if(!process_reap(frame->rdi,pid,&exit_code)){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        frame->rax=static_cast<uint64_t>(exit_code);
        return frame;
    }
    case user_abi::Syscall::WaitProcess:
        return process_wait_dispatch(frame->rdi,frame);
    case user_abi::Syscall::ProcessGetId: {
        if(!process_is_child(frame->rdi,pid)){frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;}
        const uint32_t child_id=process_id(frame->rdi);
        frame->rax=child_id==0U?static_cast<uint64_t>(kErrorInvalid):child_id;
        return frame;
    }
    case user_abi::Syscall::ProcessStatus: {
        if(!process_is_child(frame->rdi,pid)){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        int64_t exit_code=0;
        const bool exited=process_is_exited(frame->rdi);
        if(exited&&!process_exit_code(frame->rdi,&exit_code)){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        if(!process_copy_to_user(frame->rsi,&exit_code,sizeof(exit_code))){
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        frame->rax=exited?1U:0U;
        return frame;
    }
    case user_abi::Syscall::ProcessList: {
        if(!process_has_identity_permission(pid,pid,kIdentityPermissionViewProcesses)){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        if(frame->rsi>UINT32_MAX||
           (frame->rsi!=0U&&!user_abi::is_user_range(frame->rdi,frame->rsi*sizeof(uint32_t)))||
           !user_abi::is_user_range(frame->rdx,sizeof(uint32_t))){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        const uint32_t capacity=static_cast<uint32_t>(frame->rsi);
        uint32_t ignored=0U,total=0U;
        if(!process_list_children(pid,nullptr,0U,&ignored,&total)){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        const uint32_t copy_capacity=capacity<total?capacity:total;
        auto* ids=copy_capacity==0U?nullptr:static_cast<uint32_t*>(
            pmm_heap_allocate(static_cast<uint64_t>(copy_capacity)*sizeof(uint32_t)));
        if(copy_capacity!=0U&&ids==nullptr){
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        uint32_t copied=0U;
        if(!process_list_children(pid,ids,copy_capacity,&copied,&total)){
            if(ids!=nullptr)(void)pmm_heap_release(ids);
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        if(copied!=0U&&!process_copy_to_user(frame->rdi,ids,
                                              static_cast<uint64_t>(copied)*sizeof(uint32_t))){
            if(ids!=nullptr)(void)pmm_heap_release(ids);
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        if(!process_copy_to_user(frame->rdx,&copied,sizeof(copied))){
            if(ids!=nullptr)(void)pmm_heap_release(ids);
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        if(ids!=nullptr&&!pmm_heap_release(ids)){
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        // RAX reports the total number of direct children; RDX reports how
        // many entries fit in the caller's buffer. Capacity zero is a count query.
        frame->rax=total;
        return frame;
    }
    case user_abi::Syscall::ProcessSelfId:
        frame->rax=pid;return frame;
    case user_abi::Syscall::InputGrant:
        frame->rax=process_grant_input(frame->rdi,pid)?0U:static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::KeyboardRead: {
        if(!process_has_input_access(pid)){frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;}
        if(frame->rsi==0U||frame->rsi>32U){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        uint8_t bytes[32U];
        uint32_t count=0U;
        if(usb_uhci_keyboard_present()){
            uint8_t legacy_bytes[32U];
            (void)keyboard_read_scancodes(legacy_bytes,static_cast<uint32_t>(sizeof(legacy_bytes)));
            count=usb_keyboard_read_scancodes(bytes,static_cast<uint32_t>(frame->rsi));
        }else{
            count=keyboard_read_scancodes(bytes,static_cast<uint32_t>(frame->rsi));
        }
        if(count!=0U&&!process_copy_to_user(frame->rdi,bytes,count)){
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        frame->rax=count;return frame;
    }
    case user_abi::Syscall::MouseRead: {
        if(!process_has_input_access(pid)){frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;}
        UsbMouseReport report{};
        if(!usb_mouse_read_report(&report)){frame->rax=0U;return frame;}
        user_abi::MouseReport result{report.buttons,report.delta_x,report.delta_y,0U};
        if(!process_copy_to_user(frame->rdi,&result,sizeof(result))){frame->rax=static_cast<uint64_t>(kErrorFault);return frame;}
        frame->rax=1U;return frame;
    }
    case user_abi::Syscall::StorageGrant:
        frame->rax=process_grant_storage(frame->rdi,pid)?0U:static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::BlockInfo: {
        if(!process_has_storage_access(pid)){frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;}
        storage::service::Info info{};
        if(!storage::service::info(&info)){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        user_abi::BlockInfo result{};result.sector_count=info.sector_count;result.sector_size=info.sector_size;
        if(!process_copy_to_user(frame->rdi,&result,sizeof(result))){frame->rax=static_cast<uint64_t>(kErrorFault);return frame;}
        frame->rax=0U;return frame;
    }
    case user_abi::Syscall::BlockRead: {
        if(!process_has_storage_access(pid)){frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;}
        if(frame->rdx!=1U){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        uint8_t sector[storage::kSectorBytes];
        if(!storage::service::read_blocks(frame->rdi,1U,sector)){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        if(!process_copy_to_user(frame->rsi,sector,sizeof(sector))){frame->rax=static_cast<uint64_t>(kErrorFault);return frame;}
        frame->rax=0U;return frame;
    }
    case user_abi::Syscall::BlockWrite: {
        if(!process_has_storage_access(pid)){frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;}
        if(frame->rdx!=1U){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        uint8_t sector[storage::kSectorBytes];
        if(!process_copy_from_user(sector,frame->rsi,sizeof(sector))){frame->rax=static_cast<uint64_t>(kErrorFault);return frame;}
        frame->rax=storage::service::write_blocks(frame->rdi,1U,sector)?0U:static_cast<uint64_t>(kErrorInvalid);
        return frame;
    }
    case user_abi::Syscall::BlockFlush:
        if(!process_has_storage_access(pid)){frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;}
        frame->rax=storage::service::flush()?0U:static_cast<uint64_t>(kErrorInvalid);
        return frame;
    case user_abi::Syscall::EndpointCreate: {
        if(frame->rdi>UINT8_MAX){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        const uint64_t endpoint=ipc::create_endpoint_for(pid,static_cast<uint8_t>(frame->rdi));
        frame->rax=endpoint==0U?static_cast<uint64_t>(kErrorDenied):endpoint;
        return frame;
    }
    case user_abi::Syscall::IpcCancel:
        if(frame->rsi>UINT32_MAX){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        frame->rax=ipc::cancel_wait(frame->rdi,pid,static_cast<uint32_t>(frame->rsi))?0U:
                  static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::IpcRevoke:
        if(frame->rsi>UINT32_MAX){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        frame->rax=ipc::revoke(frame->rdi,pid,static_cast<uint32_t>(frame->rsi))?0U:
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
    case user_abi::Syscall::SharedCreate: {
        if (frame->rdi == 0U || frame->rdi > 16384U) {
            frame->rax = static_cast<uint64_t>(kErrorInvalid); return frame;
        }
        const uint64_t handle = address_space_shared_create(pid, static_cast<uint32_t>(frame->rdi));
        frame->rax = handle == 0U ? static_cast<uint64_t>(kErrorFault) : handle;
        return frame;
    }
    case user_abi::Syscall::SharedMap: {
        if (frame->rsi > UINT32_MAX) {
            frame->rax = static_cast<uint64_t>(kErrorInvalid); return frame;
        }
        const uint32_t target_pid = frame->rsi == 0U ? pid : static_cast<uint32_t>(frame->rsi);
        if (target_pid != pid && !process_exists(target_pid)) {
            frame->rax = static_cast<uint64_t>(kErrorDenied); return frame;
        }
        const AddressSpaceHandle target = process_address_space_by_id(target_pid);
        const uint64_t permissions = frame->r10;
        if (target == 0U || (permissions & vmm::kUser) == 0U ||
            (permissions & vmm::kNoExecute) == 0U ||
            !address_space_shared_map(frame->rdi,pid,target_pid,target,frame->rdx,permissions)) {
            frame->rax = static_cast<uint64_t>(kErrorDenied); return frame;
        }
        frame->rax = 0U; return frame;
    }
    case user_abi::Syscall::SharedInfo: {
        uint64_t base=0U;uint32_t pages=0U,owner=0U;
        if(!address_space_shared_info(frame->rdi,pid,&base,&pages,&owner)){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        const user_abi::SharedInfo info{base,pages,owner};
        frame->rax=process_copy_to_user(frame->rsi,&info,sizeof(info))?0U:
                  static_cast<uint64_t>(kErrorFault);
        return frame;
    }
    case user_abi::Syscall::ProcessAlive: {
        if((!process_has_display_access(pid)&&!process_has_storage_access(pid)&&!process_has_input_access(pid)&&
             !process_has_identity_permission(pid,pid,kIdentityPermissionViewProcesses))||
           frame->rdi==0U||frame->rdi>UINT32_MAX){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        frame->rax=process_exists(static_cast<uint32_t>(frame->rdi))?1U:0U;
        return frame;
    }
    case user_abi::Syscall::IdentitySet: {
        user_abi::ProcessIdentity requested{};
        if(!process_is_child(frame->rdi,pid)||
           !process_copy_from_user(&requested,frame->rsi,sizeof(requested))){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        const ProcessIdentity identity{requested.user_id,requested.group_id,requested.permissions,
                                        requested.role,{requested.reserved[0],requested.reserved[1],requested.reserved[2]}};
        frame->rax=process_set_identity(frame->rdi,pid,identity)?0U:static_cast<uint64_t>(kErrorDenied);
        return frame;
    }
    case user_abi::Syscall::IdentitySetUser: {
        if(frame->rdi==0U||frame->rdi>UINT32_MAX){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        user_abi::ProcessIdentity requested{};
        if(!process_copy_from_user(&requested,frame->rsi,sizeof(requested))){
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        const ProcessIdentity identity{requested.user_id,requested.group_id,requested.permissions,
                                        requested.role,{requested.reserved[0],requested.reserved[1],requested.reserved[2]}};
        frame->rax=process_set_identity_for_user(static_cast<uint32_t>(frame->rdi),pid,identity)?
                   0U:static_cast<uint64_t>(kErrorDenied);
        return frame;
    }
    case user_abi::Syscall::IdentityGet: {
        if(frame->rdi>UINT32_MAX){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        ProcessIdentity identity{};
        if(!process_get_identity(static_cast<uint32_t>(frame->rdi),pid,&identity)){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        const user_abi::ProcessIdentity result{identity.user_id,identity.group_id,identity.permissions,
                                                identity.role,{identity.reserved[0],identity.reserved[1],identity.reserved[2]}};
        frame->rax=process_copy_to_user(frame->rsi,&result,sizeof(result))?0U:static_cast<uint64_t>(kErrorFault);
        return frame;
    }
    case user_abi::Syscall::PermissionCheck: {
        if(frame->rdi>UINT32_MAX||frame->rsi>UINT32_MAX){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        frame->rax=process_has_identity_permission(static_cast<uint32_t>(frame->rdi),pid,
                                                    static_cast<uint32_t>(frame->rsi))?1U:0U;
        return frame;
    }
    case user_abi::Syscall::SharedGrant: {
        if(frame->rsi>UINT32_MAX||!address_space_shared_grant(frame->rdi,pid,static_cast<uint32_t>(frame->rsi))){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        frame->rax=0U;return frame;
    }
    case user_abi::Syscall::SharedRevoke:
        frame->rax = address_space_shared_revoke(frame->rdi, pid) ? 0U :
                     static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::SharedPin:
        frame->rax=address_space_shared_pin(frame->rdi,pid)?0U:static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::SharedUnpin:
        if(!address_space_shared_unpin(frame->rdi,pid)){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        process_retry_pending_cleanup();
        frame->rax=0U;return frame;
        case user_abi::Syscall::DisplayGrant:
        frame->rax = process_grant_display(frame->rdi,pid) ? 0U :
                     static_cast<uint64_t>(kErrorDenied);
        return frame;
    case user_abi::Syscall::DisplayInfo: {
        const uint32_t width=graphics::width(),height=graphics::height();
        if(width==0U||height==0U){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        const user_abi::DisplayInfo info{width,height,width,1U};
        if(!process_copy_to_user(frame->rdi,&info,sizeof(info))){frame->rax=static_cast<uint64_t>(kErrorFault);return frame;}
        frame->rax=0U;return frame;
    }
    case user_abi::Syscall::DisplayPresent: {
        if(!process_has_display_access(pid)){frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;}
        const uint32_t width=graphics::width(),height=graphics::height();
        if(width==0U||height==0U||width>1920U||height>1080U||frame->rsi!=width||frame->rdx!=height||
           frame->r10<width||frame->r10>4096U){frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;}
        const uint64_t stride=frame->r10;
        if(stride>UINT64_MAX/height/sizeof(uint32_t)){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        const uint64_t bytes=stride*height*sizeof(uint32_t);
        if(!user_abi::is_user_range(frame->rdi,bytes)){
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        uint32_t chunk[256U];
        for(uint32_t y=0U;y<height;++y){
            for(uint32_t x=0U;x<width;){
                const uint32_t count=(width-x)>256U?256U:(width-x);
                const uint64_t pixel_offset=static_cast<uint64_t>(y)*stride+x;
                const uint64_t offset=pixel_offset*sizeof(uint32_t);
                if(!process_copy_from_user(chunk,frame->rdi+offset,
                                           static_cast<uint64_t>(count)*sizeof(uint32_t))||
                   !graphics::present_span(y,x,chunk,count)){
                    frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
                }
                x+=count;
            }
        }
        frame->rax=0U;return frame;
    }
    case user_abi::Syscall::DisplayPresentRect: {
        if(!process_has_display_access(pid)){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        const uint32_t screen_width=graphics::width(),screen_height=graphics::height();
        if(screen_width==0U||screen_height==0U||screen_width>1920U||screen_height>1080U||
           frame->rsi>UINT32_MAX||frame->rdx>UINT32_MAX||frame->r10==0U||frame->r10>1920U||
           frame->r8==0U||frame->r8>1080U||frame->r9>4096U){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        const uint32_t x=static_cast<uint32_t>(frame->rsi);
        const uint32_t y=static_cast<uint32_t>(frame->rdx);
        const uint32_t width=static_cast<uint32_t>(frame->r10);
        const uint32_t height=static_cast<uint32_t>(frame->r8);
        const uint32_t stride=static_cast<uint32_t>(frame->r9);
        if(stride<screen_width||x>screen_width||width>screen_width-x||
           y>screen_height||height>screen_height-y){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        const uint64_t last_pixel=(static_cast<uint64_t>(y)+height-1U)*stride+
                                  static_cast<uint64_t>(x)+width;
        if(last_pixel>UINT64_MAX/sizeof(uint32_t)||
           !user_abi::is_user_range(frame->rdi,last_pixel*sizeof(uint32_t))){
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        uint32_t chunk[256U];
        for(uint32_t row=0U;row<height;++row){
            for(uint32_t column=0U;column<width;){
                const uint32_t count=(width-column)>256U?256U:(width-column);
                const uint64_t source_pixel=(static_cast<uint64_t>(y+row)*stride)+x+column;
                const uint64_t source_offset=source_pixel*sizeof(uint32_t);
                if(!process_copy_from_user(chunk,frame->rdi+source_offset,
                                           static_cast<uint64_t>(count)*sizeof(uint32_t))||
                   !graphics::present_span(y+row,x+column,chunk,count)){
                    frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
                }
                column+=count;
            }
        }
        frame->rax=0U;return frame;
    }
    case user_abi::Syscall::EntropyGet: {
        ProcessIdentity identity{};
        if(!process_get_identity(pid,pid,&identity)||
           (identity.permissions&kIdentityPermissionManageUsers)==0U){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        if(frame->rsi==0U||frame->rsi>64U){
            frame->rax=static_cast<uint64_t>(kErrorInvalid);return frame;
        }
        if(!user_abi::is_user_range(frame->rdi,frame->rsi)){
            frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
        }
        uint32_t eax=1U,ebx=0U,ecx=0U,edx=0U;
        __asm__ volatile("cpuid":"+a"(eax),"=b"(ebx),"+c"(ecx),"=d"(edx));
        (void)ebx;(void)edx;
        if((ecx&(1U<<30U))==0U){
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        static uint64_t previous_word=0U;
        static bool previous_valid=false;
        uint64_t saved_flags=0U;
        __asm__ volatile("pushfq; popq %0; cli":"=r"(saved_flags)::"memory");
        uint8_t random_bytes[64U]{};
        uint32_t offset=0U;
        bool healthy=true;
        while(offset<frame->rsi){
            uint64_t word=0U;uint8_t ready=0U;
            for(uint32_t retry=0U;retry<10U&&ready==0U;++retry){
                __asm__ volatile(".byte 0x48,0x0f,0xc7,0xf0; setc %1"
                                 :"=a"(word),"=m"(ready)::"cc");
            }
            if(ready==0U||(previous_valid&&word==previous_word)){
                healthy=false;break;
            }
            previous_word=word;previous_valid=true;
            for(uint32_t byte=0U;byte<8U&&offset<frame->rsi;++byte)
                random_bytes[offset++]=static_cast<uint8_t>(word>>(byte*8U));
        }
        if((saved_flags&(1ULL<<9U))!=0U)__asm__ volatile("sti":::"memory");
        if(!healthy){
            volatile uint8_t* wipe=random_bytes;
            for(uint32_t i=0U;i<sizeof(random_bytes);++i)wipe[i]=0U;
            frame->rax=static_cast<uint64_t>(kErrorDenied);return frame;
        }
        const bool copied=process_copy_to_user(frame->rdi,random_bytes,frame->rsi);
        volatile uint8_t* wipe=random_bytes;
        for(uint32_t i=0U;i<sizeof(random_bytes);++i)wipe[i]=0U;
        frame->rax=copied?frame->rsi:static_cast<uint64_t>(kErrorFault);
        return frame;
    }
case user_abi::Syscall::IpcSend:
    case user_abi::Syscall::IpcSendTimed: {
        const bool timed=number==user_abi::Syscall::IpcSendTimed;
        const uint64_t timeout=number==user_abi::Syscall::IpcReceiveFrom?frame->r8:(timed?frame->r10:UINT64_MAX);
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
    case user_abi::Syscall::IpcReceiveTimed:
    case user_abi::Syscall::IpcReceiveFrom: {
        const bool timed=number==user_abi::Syscall::IpcReceiveTimed||number==user_abi::Syscall::IpcReceiveFrom;
        const bool with_sender=number==user_abi::Syscall::IpcReceiveFrom;
        const uint64_t timeout=number==user_abi::Syscall::IpcReceiveFrom?frame->r8:(timed?frame->r10:UINT64_MAX);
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
        if(with_sender){
            if(message.sender>UINT32_MAX){frame->rax=static_cast<uint64_t>(kErrorFault);return frame;}
            const uint32_t sender=static_cast<uint32_t>(message.sender);
            if(!process_copy_to_user(frame->r10,&sender,sizeof(sender))){
                frame->rax=static_cast<uint64_t>(kErrorFault);return frame;
            }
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
