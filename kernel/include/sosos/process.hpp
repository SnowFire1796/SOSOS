#ifndef SOSOS_PROCESS_HPP
#define SOSOS_PROCESS_HPP
#include <stdint.h>
#include "sosos/address_space.hpp"
#include "sosos/interrupt_frame.hpp"
namespace sosos {
using ProcessHandle = uint64_t;
struct ProcessIdentity { uint32_t user_id; uint32_t group_id; uint32_t permissions; uint8_t role; uint8_t reserved[3]; };
inline constexpr uint32_t kIdentityPermissionReadFiles=1U<<0U;
inline constexpr uint32_t kIdentityPermissionWriteFiles=1U<<1U;
inline constexpr uint32_t kIdentityPermissionLaunchApps=1U<<2U;
inline constexpr uint32_t kIdentityPermissionViewProcesses=1U<<3U;
inline constexpr uint32_t kIdentityPermissionManageProcesses=1U<<4U;
inline constexpr uint32_t kIdentityPermissionChangeSettings=1U<<5U;
inline constexpr uint32_t kIdentityPermissionManageUsers=1U<<6U;
inline constexpr uint8_t kIdentityRoleSessionControl=4U;
inline constexpr uint32_t kIdentityKnownPermissions=(1U<<10U)-1U;
inline constexpr uint64_t kUserCodeAddress = 64ULL * 1024ULL * 1024ULL * 1024ULL;
inline constexpr uint64_t kUserDataAddress = kUserCodeAddress + 0x1000ULL;
inline constexpr uint64_t kUserStackAddress = kUserCodeAddress + 0x2000ULL;
inline constexpr uint64_t kUserSecretAddress = kUserCodeAddress + 0x3000ULL;
ProcessHandle process_create(const uint8_t* image, uint64_t image_size,
                             bool map_private_secret, bool expect_isolation_fault) noexcept;
bool process_run(ProcessHandle handle) noexcept;
ProcessHandle process_spawn(const uint8_t* image, uint64_t image_size, bool map_private_secret, bool expect_isolation_fault) noexcept;
ProcessHandle process_create_sos(const uint8_t* image, uint64_t image_size,
                                 const char* const* argv, uint32_t argc,
                                 const char* const* envp, uint32_t envc) noexcept;
ProcessHandle process_spawn_sos(const uint8_t* image, uint64_t image_size,
                                const char* const* argv, uint32_t argc,
                                const char* const* envp, uint32_t envc,
                                bool start_suspended=false) noexcept;
ProcessHandle process_spawn_supervisor_sos(const uint8_t* image,uint64_t image_size,
                                           const char* const* argv,uint32_t argc,
                                           const char* const* envp,uint32_t envc) noexcept;
bool process_is_exited(ProcessHandle handle) noexcept;
bool process_exit_code(ProcessHandle handle,int64_t* code) noexcept;
bool process_reap(ProcessHandle handle,uint32_t caller_pid,int64_t* code) noexcept;
void process_retry_pending_cleanup() noexcept;
InterruptFrame* process_wait_dispatch(ProcessHandle handle,InterruptFrame* frame) noexcept;
bool process_wake_by_id(uint32_t process_id) noexcept;
void process_mark_ipc_timeout(uint32_t process_id) noexcept;
void process_mark_ipc_cancelled(uint32_t process_id) noexcept;
bool process_take_ipc_timeout(uint32_t process_id) noexcept;
bool process_take_ipc_cancelled(uint32_t process_id) noexcept;
bool process_context_switch(ProcessHandle handle) noexcept;
bool process_destroy(ProcessHandle handle) noexcept;
uint32_t process_id(ProcessHandle handle) noexcept;
bool process_is_child(ProcessHandle handle,uint32_t parent_pid) noexcept;
bool process_resume(ProcessHandle handle,uint32_t parent_pid) noexcept;
bool process_terminate_child(ProcessHandle handle,uint32_t parent_pid,int64_t exit_code) noexcept;
bool process_list_children(uint32_t parent_pid,uint32_t* output,uint32_t capacity,
                           uint32_t* copied,uint32_t* total) noexcept;
bool process_grant_storage(ProcessHandle handle,uint32_t caller_pid) noexcept;
bool process_has_storage_access(uint32_t process_id) noexcept;
bool process_grant_input(ProcessHandle handle,uint32_t caller_pid) noexcept;
bool process_grant_display(ProcessHandle handle,uint32_t caller_pid) noexcept;
bool process_has_input_access(uint32_t process_id) noexcept;
bool process_has_display_access(uint32_t process_id) noexcept;
bool process_set_identity(ProcessHandle handle,uint32_t caller_pid,const ProcessIdentity& identity) noexcept;
bool process_set_identity_for_user(uint32_t user_id,uint32_t caller_pid,const ProcessIdentity& identity) noexcept;
bool process_get_identity(uint32_t target_pid,uint32_t caller_pid,ProcessIdentity* identity) noexcept;
bool process_has_identity_permission(uint32_t target_pid,uint32_t caller_pid,uint32_t permission) noexcept;
AddressSpaceHandle process_address_space(ProcessHandle handle) noexcept;
AddressSpaceHandle process_address_space_by_id(uint32_t process_id) noexcept;
bool process_is_child_pid(uint32_t parent_pid,uint32_t child_pid) noexcept;
bool process_write_memory(ProcessHandle handle, uint64_t destination,
                          const void* source, uint64_t length) noexcept;
bool process_read_memory(ProcessHandle handle, void* destination,
                         uint64_t source, uint64_t length) noexcept;
bool process_isolation_fault_seen(ProcessHandle handle) noexcept;
uint32_t process_current_id() noexcept;
bool process_exists(uint32_t process_id) noexcept;
AddressSpaceHandle process_current_address_space() noexcept;
bool process_copy_from_user(void* destination, uint64_t source, uint64_t length) noexcept;
bool process_copy_to_user(uint64_t destination, const void* source, uint64_t length) noexcept;
void process_request_exit(InterruptFrame* frame, int64_t code) noexcept;
bool process_handle_user_fault(uint64_t address, uint64_t error_code,
                               uint64_t* saved_instruction_pointer) noexcept;
uint64_t process_current_exit_code() noexcept;
}
extern "C" uint64_t sosos_enter_user(uint64_t instruction_pointer, uint64_t stack_pointer) noexcept;
extern "C" void sosos_user_exit_stub() noexcept;
extern "C" bool sosos_set_user_rsp0(uint64_t stack_pointer) noexcept;
extern "C" uint64_t sosos_user_exit_cleanup() noexcept;
#endif
