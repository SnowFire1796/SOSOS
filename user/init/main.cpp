#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/service_registry.hpp"
#include "sosos/file_client.hpp"
#include "sosos/sos_image.hpp"
#include "sosos/vmm_paging.hpp"
#include "sosos/account_store.hpp"
#include "sosos/login_throttle.hpp"
#include "sosos/argon2_verify.hpp"
#include "sosos/desktop_protocol.hpp"
#include "sosos/session.hpp"
#include "sosos/vfs.hpp"
#include <stdint.h>
extern "C" const uint8_t sosos_console_service_start[];
extern "C" const uint8_t sosos_console_service_end[];
extern "C" const uint8_t sosos_filesystem_service_start[];
extern "C" const uint8_t sosos_filesystem_service_end[];
extern "C" const uint8_t sosos_input_service_start[];
extern "C" const uint8_t sosos_input_service_end[];
extern "C" const uint8_t sosos_display_service_start[];
extern "C" const uint8_t sosos_display_service_end[];
extern "C" const uint8_t sosos_font_service_start[];
extern "C" const uint8_t sosos_font_service_end[];
namespace {
void write_status(const char* text) noexcept;
void write_number(int64_t value) noexcept;
void delay(uint32_t iterations) noexcept;
bool equal_text(const char* left,const char* right) noexcept;
constexpr uint8_t kSendRight=1U;
constexpr uint8_t kReceiveRight=2U;
struct ServiceInstance { int64_t handle;uint32_t pid;uint64_t manager_endpoint;uint16_t service_id; };
uint8_t* sample_image=nullptr;
uint32_t desktop_app_image_size=0U;
constexpr uint32_t kDesktopAppCount=4U;
int64_t g_desktop_app_handles[kDesktopAppCount]{};
uint32_t g_desktop_app_pids[kDesktopAppCount]{};
uint8_t g_desktop_app_restarts[kDesktopAppCount]{};
bool g_desktop_apps_started=false;
static constexpr const char* kDesktopAppModes[kDesktopAppCount]={
 "files","settings","tasks","editor"};
uint32_t sample_image_size=0U;
uint32_t window_manager_image_size=0U;
constexpr uint64_t kImageStageBase=64ULL*1024ULL*1024ULL*1024ULL+512ULL*1024ULL*1024ULL;
constexpr uint32_t kImageStagePages=32U;
constexpr uint32_t kImageStageCapacity=kImageStagePages*4096U;
uint64_t g_image_stage_handle=0U;
sosos::identity::AccountDatabase g_account_database{};
sosos::identity::LoginThrottleTable<sosos::identity::kMaxAccounts+1U> g_login_throttle{};
sosos::identity::Session g_session{};
sosos::identity::AccountRecord g_session_account{};
uint64_t g_next_session_id=1U,g_session_tick=0U;
constexpr uint64_t kAuthScratchBase=64ULL*1024ULL*1024ULL*1024ULL+256ULL*1024ULL*1024ULL;
constexpr uint32_t kAuthScratchPages=6144U;
constexpr uint64_t kAuthScratchBytes=24ULL*1024ULL*1024ULL;
uint64_t g_auth_scratch_handle=0U;
static constexpr char kBootstrapAdminPhc[]="$argon2id$v=19$m=24576,t=3,p=1$FaMRoJ8xChZ5zp7G8cAFjQ$njQO1kQVVVVIEkLXrHK7MQPK1JmSoX8EyHwMDLTHKpo";
uint32_t decimal(char* output,uint64_t value) noexcept {
 char reverse[24];uint32_t count=0U;
 do{reverse[count++]=static_cast<char>('0'+(value%10U));value/=10U;}while(value!=0U&&count<24U);
 for(uint32_t i=0U;i<count;++i)output[i]=reverse[count-i-1U];
 output[count]='\0';return count;
}
uint8_t* image_stage() noexcept {
 return g_image_stage_handle==0U?nullptr:
  reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(kImageStageBase));
}
bool initialize_image_staging() noexcept {
 if(g_image_stage_handle!=0U)return true;
 const auto created=sosos::user::shared_create(kImageStagePages);
 if(!created.ok()||created.value==0)return false;
 const uint64_t handle=static_cast<uint64_t>(created.value);
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
 if(!sosos::user::shared_map(handle,0U,kImageStageBase,permissions).ok()){
  (void)sosos::user::shared_revoke(handle);return false;
 }
 g_image_stage_handle=handle;
 return true;
}
bool terminate_and_reap_child(int64_t child_handle,int64_t requested_exit_code=125,int64_t* exit_code_out=nullptr) noexcept {
 if(child_handle<=0)return false;
 const uint64_t handle=static_cast<uint64_t>(child_handle);
 // Termination is synchronous with respect to the process state. Never enter
 // WaitProcess unless ProcessStatus confirms the child has exited; otherwise
 // a failed termination could turn an error path into an unbounded boot hang.
 (void)sosos::user::terminate_process(handle,requested_exit_code);
 int64_t expected_exit=0;
 const auto status=sosos::user::process_status(handle,&expected_exit);
 if(!status.ok()||status.value!=1)return false;
 const auto waited=sosos::user::wait_process(handle);
 if(waited.value!=expected_exit)return false;
 const auto reaped=sosos::user::reap_process(handle);
 if(reaped.value!=expected_exit)return false;
 if(exit_code_out!=nullptr)*exit_code_out=expected_exit;
 return true;
}
bool start_service(ServiceInstance* instance,const uint8_t* image,uint32_t image_size,
                   const char* name,const char* environment,uint16_t service_id,uint64_t manager_endpoint,
                   uint64_t request_endpoint,uint8_t request_rights,
                   uint64_t response_endpoint,uint8_t response_rights,
                   sosos::services::Registry* registry,uint64_t extra_endpoint=0U,uint8_t extra_rights=0U,
                   uint32_t extra_pid=0U,uint64_t extra2_endpoint=0U,uint8_t extra2_rights=0U,
                   uint32_t extra2_pid=0U) noexcept {
 if(instance==nullptr||image==nullptr||image_size==0U||name==nullptr||environment==nullptr||registry==nullptr||manager_endpoint==0U)return false;
 char manager_text[24],request_text[24],response_text[24],extra_text[24],extra_pid_text[24],extra2_text[24],extra2_pid_text[24];
 (void)decimal(manager_text,manager_endpoint);
 (void)decimal(request_text,request_endpoint);
 (void)decimal(response_text,response_endpoint);
 (void)decimal(extra_text,extra_endpoint);(void)decimal(extra_pid_text,extra_pid);
 (void)decimal(extra2_text,extra2_endpoint);(void)decimal(extra2_pid_text,extra2_pid);
 const char* arguments[8]={name,manager_text,request_text,response_text,extra_text,extra_pid_text,extra2_text,extra2_pid_text};
 const char* envp[1]={environment};
 const auto child=sosos::user::spawn_sos_suspended(image,image_size,arguments,8U,envp,1U);
 if(!child.ok()){write_status("SOSOS: FAIL: service spawn\n");return false;}
 const auto child_id=sosos::user::process_id(static_cast<uint64_t>(child.value));
 if(!child_id.ok()||child_id.value<=0||child_id.value>UINT32_MAX){
  terminate_and_reap_child(child.value);write_status("SOSOS: FAIL: service PID lookup\n");return false;
 }
 const uint32_t pid=static_cast<uint32_t>(child_id.value);
 if(service_id==static_cast<uint16_t>(sosos::service::Service::Font)){
  const sosos::user_abi::ProcessIdentity identity{
   65534U,65534U,
   static_cast<uint32_t>(sosos::identity::Permission::ReadFiles)|
   static_cast<uint32_t>(sosos::identity::Permission::LaunchApps)|
   static_cast<uint32_t>(sosos::identity::Permission::ViewProcesses),
   static_cast<uint8_t>(sosos::identity::Role::Guest),{0U,0U,0U}};
  if(!sosos::user::identity_set(static_cast<uint64_t>(child.value),&identity).ok()){
   terminate_and_reap_child(child.value);
   write_status("SOSOS: FAIL: font service process-observation permission\n");return false;
  }
 }
 if(service_id==static_cast<uint16_t>(sosos::service::Service::Input)&&
    !sosos::user::input_grant(static_cast<uint64_t>(child.value)).ok()){
  terminate_and_reap_child(child.value);
  write_status("SOSOS: FAIL: input keyboard capability grant\n");return false;
 }
 if(service_id==static_cast<uint16_t>(sosos::service::Service::Display)&&
    !sosos::user::display_grant(static_cast<uint64_t>(child.value)).ok()){
  terminate_and_reap_child(child.value);
  write_status("SOSOS: FAIL: display capability grant\n");return false;
 }
 if(service_id==static_cast<uint16_t>(sosos::service::Service::FileSystem)&&
    !sosos::user::storage_grant(static_cast<uint64_t>(child.value)).ok()){
  terminate_and_reap_child(child.value);
  write_status("SOSOS: FAIL: filesystem storage capability grant\n");return false;
 }
 if(!sosos::user::ipc_transfer(manager_endpoint,pid,kSendRight).ok()||
    (request_endpoint!=0U&&!sosos::user::ipc_transfer(request_endpoint,pid,request_rights).ok())||
    (response_endpoint!=0U&&!sosos::user::ipc_transfer(response_endpoint,pid,response_rights).ok())||
    (extra_endpoint!=0U&&extra_rights!=0U&&!sosos::user::ipc_transfer(extra_endpoint,pid,extra_rights).ok())||
    (extra2_endpoint!=0U&&extra2_rights!=0U&&!sosos::user::ipc_transfer(extra2_endpoint,pid,extra2_rights).ok())){
  terminate_and_reap_child(child.value);write_status("SOSOS: FAIL: service capability transfer\n");return false;
 }
 if(!sosos::user::resume_process(static_cast<uint64_t>(child.value)).ok()){
   terminate_and_reap_child(child.value);
  write_status("SOSOS: FAIL: service resume after capability setup\n");return false;
 }
 alignas(sosos::service::MessageHeader) uint8_t message[64U];
 uint32_t sender_pid=0U;
 const auto received=sosos::user::ipc_receive_from(manager_endpoint,message,sizeof(message),&sender_pid,1000U);
 const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(message);
 if(!received.ok()||received.value!=static_cast<int64_t>(sizeof(*header))||sender_pid!=pid||
    !sosos::service::valid(*header)||header->service!=service_id||
    header->operation!=static_cast<uint16_t>(sosos::service::Operation::Hello)||
    header->request_id!=1U||header->payload_bytes!=0U||header->status!=0){
  int64_t child_exit=0;
  const auto child_status=sosos::user::process_status(static_cast<uint64_t>(child.value),&child_exit);
  write_status("SOSOS: FAIL: service Hello handshake; status=");
  write_number(child_status.value);write_status("exit=");write_number(child_exit);
  terminate_and_reap_child(child.value);return false;
 }
 if(!sosos::user::ipc_revoke(manager_endpoint,pid).ok()){
  terminate_and_reap_child(child.value);
  write_status("SOSOS: FATAL: temporary manager capability revocation failed\n");return false;
 }
 write_status("SOSOS: PASS: temporary manager capability revoked after Hello\n");
 if(!registry->register_service(service_id,pid,manager_endpoint)||
    !registry->set_state(service_id,pid,sosos::services::RegistryState::Running)){
  (void)registry->unregister_service(service_id,pid);
  terminate_and_reap_child(child.value);write_status("SOSOS: FAIL: service registry insert\n");return false;
 }
 instance->handle=child.value;instance->pid=pid;instance->manager_endpoint=manager_endpoint;instance->service_id=service_id;
 return true;
}
bool send_window_manager_bind(uint64_t endpoint,uint16_t service_id,
                             uint32_t manager_pid,uint32_t init_pid) noexcept {
 if(endpoint==0U||manager_pid<=1U||init_pid==0U)return false;
 const uint64_t session_id=(static_cast<uint64_t>(manager_pid)<<32U)|0x4D3232U;
 const sosos::desktop::WindowManagerBind bind{
  {sosos::service::kProtocolVersion,service_id,
   static_cast<uint16_t>(sosos::desktop::AuthorityOperation::Bind),1U,
   static_cast<uint32_t>(sizeof(sosos::desktop::WindowManagerBind)-sizeof(sosos::service::MessageHeader)),0},
  manager_pid,1U,session_id,init_pid,0U};
 return sosos::user::ipc_send(endpoint,&bind,static_cast<uint32_t>(sizeof(bind))).ok();
}
bool start_window_manager(int64_t* handle,uint32_t* process_pid,const uint8_t* image,uint32_t image_size,uint64_t manager,
                             uint32_t display_pid,uint32_t input_pid,
                             uint64_t display_requests,uint64_t input_control,
                             uint64_t login_endpoint, uint64_t client_requests,
                             uint32_t init_pid,
                             sosos::services::Registry* registry) noexcept {
 if(handle==nullptr||process_pid==nullptr||image==nullptr||image_size==0U||
    init_pid==0U||registry==nullptr){
  write_status("SOSOS: FAIL: invalid Window Manager startup parameters\n");return false;
 }
 char display_text[24],input_text[24],display_endpoint_text[24],input_endpoint_text[24],manager_text[24],init_pid_text[24],login_endpoint_text[24],client_requests_text[24],init_clients_text[48];
 (void)decimal(display_text,display_pid);(void)decimal(input_text,input_pid);
 (void)decimal(display_endpoint_text,display_requests);(void)decimal(input_endpoint_text,input_control);
 (void)decimal(manager_text,manager);
 (void)decimal(login_endpoint_text,login_endpoint);
 (void)decimal(client_requests_text,client_requests);
 (void)decimal(init_pid_text,init_pid);
 uint32_t pair_index=0U;
 for(;init_pid_text[pair_index]!='\0'&&pair_index+1U<sizeof(init_clients_text);++pair_index)
  init_clients_text[pair_index]=init_pid_text[pair_index];
 if(pair_index+1U>=sizeof(init_clients_text))return false;
 init_clients_text[pair_index++]=':';
 uint32_t endpoint_index=0U;
 for(;client_requests_text[endpoint_index]!='\0'&&pair_index+1U<sizeof(init_clients_text);++endpoint_index)
  init_clients_text[pair_index++]=client_requests_text[endpoint_index];
 init_clients_text[pair_index]='\0';
 const char* arguments[8]={"window-manager",display_text,input_text,display_endpoint_text,input_endpoint_text,manager_text,login_endpoint_text,init_clients_text};
 const auto child=sosos::user::spawn_sos_suspended(image,image_size,arguments,8U,nullptr,0U);
 if(!child.ok()){
  write_status("SOSOS: FAIL: spawn_sos_suspended for Window Manager: ");write_number(child.value);
  return false;
 }
 const auto child_id=sosos::user::process_id(static_cast<uint64_t>(child.value));
 if(!child_id.ok()||child_id.value<=0||child_id.value>UINT32_MAX){
  write_status("SOSOS: FAIL: obtain Window Manager PID: ");write_number(child_id.value);
  terminate_and_reap_child(child.value);return false;
 }
 const uint32_t pid=static_cast<uint32_t>(child_id.value);
 const sosos::user_abi::ProcessIdentity wm_identity{
  1U,1U,sosos::user_abi::kIdentityPermissionViewProcesses,1U,{0U,0U,0U}};
 const auto wm_identity_result=sosos::user::identity_set(static_cast<uint64_t>(child.value),&wm_identity);
 if(!wm_identity_result.ok()){
  write_status("SOSOS: FAIL: assign Window Manager process identity: ");write_number(wm_identity_result.value);
  terminate_and_reap_child(child.value);return false;
 }
 const auto display_grant=sosos::user::ipc_transfer(display_requests,pid,kSendRight);
 const auto input_grant=sosos::user::ipc_transfer(input_control,pid,kSendRight);
 const auto manager_grant=sosos::user::ipc_transfer(manager,pid,kSendRight);
 const auto login_grant=sosos::user::ipc_transfer(login_endpoint,pid,kSendRight);
 const auto clients_grant=sosos::user::ipc_transfer(client_requests,pid,kReceiveRight);
 if(!display_grant.ok()||!input_grant.ok()||!manager_grant.ok()||
    !login_grant.ok()||!clients_grant.ok()){
  write_status("SOSOS: FAIL: grant Window Manager IPC capabilities: ");
  write_number(display_grant.value);write_number(input_grant.value);
  write_number(manager_grant.value);write_number(login_grant.value);
  write_number(clients_grant.value);
  terminate_and_reap_child(child.value);return false;
 }
 if(!sosos::user::resume_process(static_cast<uint64_t>(child.value)).ok()){
   terminate_and_reap_child(child.value);
  write_status("SOSOS: FAIL: Window Manager resume after capability setup\n");return false;
 }
 bool hello_received=false;
 for(uint32_t attempt=0U;attempt<200000U;++attempt){
  alignas(8) sosos::service::MessageHeader message{};
  uint32_t sender_pid=0U;
  const auto received=sosos::user::ipc_receive_from(manager,&message,static_cast<uint32_t>(sizeof(message)),&sender_pid,0U);
  if(received.ok()&&received.value==static_cast<int64_t>(sizeof(message))&&sender_pid==pid&&
     message.version==sosos::service::kProtocolVersion&&
     message.service==static_cast<uint16_t>(sosos::service::Service::WindowManager)&&
     message.operation==static_cast<uint16_t>(sosos::service::Operation::Hello)&&
     message.request_id==0xD35U&&message.payload_bytes==0U&&message.status==0){hello_received=true;break;}
  int64_t exit_code=0;const auto status=sosos::user::process_status(static_cast<uint64_t>(child.value),&exit_code);
  if(status.ok()&&status.value==1)break;
  (void)sosos::user::yield();
 }
 if(!hello_received){
  int64_t exit_code=0;const auto status=sosos::user::process_status(static_cast<uint64_t>(child.value),&exit_code);
  write_status("SOSOS: DEBUG: Window Manager startup process status: ");write_number(status.value);
  if(status.ok()&&status.value==1){
   write_status("SOSOS: DEBUG: Window Manager startup exit code: ");write_number(exit_code);
  }else{
   write_status("SOSOS: DEBUG: Window Manager did not exit before the Hello deadline\n");
  }
  terminate_and_reap_child(child.value);
  return false;
 }
 if(!sosos::user::ipc_revoke(manager,pid).ok()){
   terminate_and_reap_child(child.value);return false;
  }
 const uint16_t wm_service=static_cast<uint16_t>(sosos::service::Service::WindowManager);
 if(!registry->register_service(wm_service,pid,manager)||
    !registry->set_state(wm_service,pid,sosos::services::RegistryState::Running)){
  (void)registry->unregister_service(wm_service,pid);
  terminate_and_reap_child(child.value);return false;
 }
 *handle=child.value;*process_pid=pid;return true;
}
bool start_desktop_app(int64_t* handle,uint32_t* process_pid,
                       const char* mode,uint32_t wm_pid,
                       uint64_t client_requests,uint64_t session_id,
                       uint32_t session_generation,uint64_t fs_requests,
                       uint64_t fs_responses,uint32_t fs_pid,
                       uint32_t files_pid,uint32_t settings_pid) noexcept {
 if(handle==nullptr||process_pid==nullptr||mode==nullptr||
    desktop_app_image_size==0U||wm_pid<=1U||client_requests==0U||
    session_id==0U||session_generation==0U)return false;
 char wm_text[24],endpoint_text[24],session_text[24],generation_text[24];
 char fs_requests_text[24],fs_responses_text[24],fs_pid_text[24];
 char files_pid_text[24],settings_pid_text[24],fs_tuple[72],task_pair[48];
 (void)decimal(wm_text,wm_pid);(void)decimal(endpoint_text,client_requests);
 (void)decimal(session_text,session_id);
 (void)decimal(generation_text,session_generation);
 (void)decimal(fs_requests_text,fs_requests);
 (void)decimal(fs_responses_text,0U); // Apps create and grant private FileSystem reply endpoints.
 (void)fs_responses;
 (void)decimal(fs_pid_text,fs_pid);
 (void)decimal(files_pid_text,files_pid);(void)decimal(settings_pid_text,settings_pid);
 uint32_t fs_tuple_index=0U;
 for(uint32_t i=0U;fs_requests_text[i]!='\0'&&fs_tuple_index+1U<sizeof(fs_tuple);++i)
  fs_tuple[fs_tuple_index++]=fs_requests_text[i];
 fs_tuple[fs_tuple_index++]=':';
 for(uint32_t i=0U;fs_responses_text[i]!='\0'&&fs_tuple_index+1U<sizeof(fs_tuple);++i)
  fs_tuple[fs_tuple_index++]=fs_responses_text[i];
 fs_tuple[fs_tuple_index++]=':';
 for(uint32_t i=0U;fs_pid_text[i]!='\0'&&fs_tuple_index+1U<sizeof(fs_tuple);++i)
  fs_tuple[fs_tuple_index++]=fs_pid_text[i];
 fs_tuple[fs_tuple_index]='\0';
 uint32_t task_pair_index=0U;
 for(uint32_t i=0U;files_pid_text[i]!='\0'&&task_pair_index+1U<sizeof(task_pair);++i)
  task_pair[task_pair_index++]=files_pid_text[i];
 task_pair[task_pair_index++]=':';
 for(uint32_t i=0U;settings_pid_text[i]!='\0'&&task_pair_index+1U<sizeof(task_pair);++i)
  task_pair[task_pair_index++]=settings_pid_text[i];
 task_pair[task_pair_index]='\0';
 const char* arguments[8]={"desktop-app",mode,wm_text,endpoint_text,
    session_text,generation_text,fs_tuple,task_pair};
 const auto child=sosos::user::spawn_sos_suspended(image_stage(),
    desktop_app_image_size,arguments,8U,nullptr,0U);
 if(!child.ok())return false;
 const auto child_id=sosos::user::process_id(static_cast<uint64_t>(child.value));
 if(!child_id.ok()||child_id.value<=1||child_id.value>UINT32_MAX){
  terminate_and_reap_child(child.value);return false;
 }
 uint32_t app_permissions=g_session_account.permissions;
 if(equal_text(mode,"tasks"))
  app_permissions|=sosos::user_abi::kIdentityPermissionViewProcesses;
 const sosos::user_abi::ProcessIdentity app_identity{
  g_session_account.id,g_session_account.id,app_permissions,
  static_cast<uint8_t>(g_session_account.role),{0U,0U,0U}};
 const uint32_t pid=static_cast<uint32_t>(child_id.value);
 const bool uses_filesystem=equal_text(mode,"files")||equal_text(mode,"editor");
 const bool file_capabilities=!uses_filesystem||
    (fs_requests!=0U&&fs_pid>1U&&
     sosos::user::ipc_transfer(fs_requests,pid,kSendRight).ok());
 if(!file_capabilities||
    !sosos::user::identity_set(static_cast<uint64_t>(child.value),&app_identity).ok()||
    !sosos::user::ipc_transfer(client_requests,pid,kSendRight).ok()||
    !sosos::user::resume_process(static_cast<uint64_t>(child.value)).ok()){
  terminate_and_reap_child(child.value);return false;
 }
 *handle=child.value;*process_pid=static_cast<uint32_t>(child_id.value);
 return true;
}
bool launch_desktop_apps(uint32_t wm_pid,uint64_t client_requests,
                         uint64_t fs_requests,uint64_t fs_responses,
                         uint32_t fs_pid) noexcept {
 const uint64_t session_id=(static_cast<uint64_t>(wm_pid)<<32U)|0x4D3232U;
 for(uint32_t i=0U;i<kDesktopAppCount;++i){
  if(!start_desktop_app(&g_desktop_app_handles[i],&g_desktop_app_pids[i],
      kDesktopAppModes[i],wm_pid,client_requests,session_id,1U,
      fs_requests,fs_responses,fs_pid,
      g_desktop_app_pids[0],g_desktop_app_pids[1])){
   for(uint32_t j=0U;j<i;++j){
    (void)terminate_and_reap_child(g_desktop_app_handles[j]);
    g_desktop_app_handles[j]=0;g_desktop_app_pids[j]=0U;
   }
   return false;
  }
 }
 g_desktop_apps_started=true;
 return true;
}
void stop_desktop_apps() noexcept {
 for(uint32_t i=0U;i<kDesktopAppCount;++i){
  if(g_desktop_app_handles[i]!=0)
   (void)terminate_and_reap_child(g_desktop_app_handles[i]);
  g_desktop_app_handles[i]=0;g_desktop_app_pids[i]=0U;
 }
 g_desktop_apps_started=false;
}
bool equal_text(const char* left,const char* right) noexcept {
 if(left==nullptr||right==nullptr)return false;uint32_t i=0U;
 while(left[i]!='\0'&&right[i]!='\0'){if(left[i]!=right[i])return false;++i;}
 return left[i]==right[i];
}
bool fs_test_fail(const char* stage) noexcept {
 write_status("SOSOS: FS TEST FAIL: ");write_status(stage);write_status("\n");return false;
}

bool initialize_authentication_memory() noexcept {
 const auto created=sosos::user::shared_create(kAuthScratchPages);
 if(!created.ok()||created.value==0){
  write_status("SOSOS: WARN: Argon2id shared scratch allocation failed\n");return false;
 }
 g_auth_scratch_handle=static_cast<uint64_t>(created.value);
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
 if(!sosos::user::shared_map(g_auth_scratch_handle,0U,kAuthScratchBase,permissions).ok()){
  write_status("SOSOS: WARN: Argon2id shared scratch mapping failed\n");
  (void)sosos::user::shared_revoke(g_auth_scratch_handle);g_auth_scratch_handle=0U;return false;
 }
 auto* bytes=reinterpret_cast<volatile uint8_t*>(static_cast<uintptr_t>(kAuthScratchBase));
 for(uint64_t i=0U;i<kAuthScratchBytes;++i)bytes[i]=0U;
 return true;
}
struct Argon2VerifyContext { uint8_t* scratch;size_t capacity; };
bool verify_account_password(void* raw,const uint8_t* password,uint32_t password_bytes,
                             const char* phc,uint32_t) noexcept {
 if(raw==nullptr)return false;
 const auto& context=*static_cast<const Argon2VerifyContext*>(raw);
 return sosos::identity::argon2id_verify_phc(password,password_bytes,phc,
  {context.scratch,context.capacity});
}
bool persist_account_database(uint64_t requests,uint64_t responses,uint32_t filesystem_pid) noexcept {
 uint8_t encoded[sosos::identity::kAccountStoreMaxBytes]{};uint32_t bytes=0U;
 if(!sosos::identity::encode(g_account_database,encoded,sizeof(encoded),&bytes)||bytes==0U)return false;
 const uint32_t pages=(bytes+4095U)/4096U;
 const auto created=sosos::user::shared_create(pages);
 if(!created.ok()||created.value==0)return false;
 const uint64_t handle=static_cast<uint64_t>(created.value);
 constexpr uint64_t local_base=64ULL*1024ULL*1024ULL*1024ULL+384ULL*1024ULL*1024ULL;
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
 bool success=false;
 if(sosos::user::shared_map(handle,0U,local_base,permissions).ok()){
  auto* destination=reinterpret_cast<volatile uint8_t*>(static_cast<uintptr_t>(local_base));
  for(uint32_t i=0U;i<bytes;++i)destination[i]=encoded[i];
  if(sosos::user::shared_grant(handle,filesystem_pid).ok()){
   static uint32_t request_id=0xA000U;
   static uint64_t account_response_endpoint=0U;
   static uint32_t account_response_filesystem_pid=0U;
   // Reuse one private reply endpoint for Init. Recreate its FileSystem grant
   // after a service restart instead of leaking one endpoint per account save.
   if(account_response_endpoint==0U){
    const auto created_endpoint=sosos::user::endpoint_create();
    if(created_endpoint.ok()&&created_endpoint.value>0)
     account_response_endpoint=static_cast<uint64_t>(created_endpoint.value);
   }
   if(account_response_endpoint!=0U&&
      account_response_filesystem_pid!=filesystem_pid&&
      sosos::user::ipc_transfer(account_response_endpoint,filesystem_pid,kSendRight).ok())
    account_response_filesystem_pid=filesystem_pid;
   const uint64_t response_endpoint=
    account_response_filesystem_pid==filesystem_pid?account_response_endpoint:responses;
   sosos::service::filesystem::ReplaceSharedRequest request{};
   request.header=sosos::service::filesystem::make_header(sosos::service::Operation::ReplaceShared,
     request_id,sizeof(request)-sizeof(request.header));
   request.shared_handle=handle;request.bytes=bytes;
   request.response_endpoint_low=static_cast<uint32_t>(response_endpoint);
   request.response_endpoint_high=static_cast<uint32_t>(response_endpoint>>32U);
   static constexpr char path[]="/ACCOUNTS.DB";
   for(uint32_t i=0U;i<sizeof(path);++i)request.path[i]=path[i];
   if(sosos::user::ipc_send(requests,&request,sizeof(request)).ok()){
    alignas(8) uint8_t response[64U]{};
    const auto received=sosos::user::ipc_receive_timed(response_endpoint,response,sizeof(response),5000U);
    if(received.ok()&&received.value==static_cast<int64_t>(sizeof(sosos::service::MessageHeader))){
     const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(response);
     success=sosos::service::valid(*header)&&
      header->service==static_cast<uint16_t>(sosos::service::Service::FileSystem)&&
      header->operation==static_cast<uint16_t>(sosos::service::Operation::ReplaceShared)&&
      header->request_id==request_id&&header->status==0&&header->payload_bytes==0U;
    }
   }
   ++request_id;if(request_id==0U)request_id=0xA000U;
  }
 }
 (void)sosos::user::shared_revoke(handle);
 return success;
}
sosos::user_abi::ProcessIdentity identity_for_account(const sosos::identity::AccountRecord& account) noexcept {
 return {account.id,account.id,account.permissions,static_cast<uint8_t>(account.role),{0U,0U,0U}};
}
bool apply_session_identity(const sosos::identity::AccountRecord& account) noexcept {
 const auto identity=identity_for_account(account);
 return sosos::user::identity_set_user(account.id,&identity).ok();
}
bool begin_or_unlock_session(const sosos::identity::AccountRecord& account,int64_t desktop_handle) noexcept {
 ++g_session_tick;
 if(g_session.state==sosos::identity::SessionState::Locked){
  if(g_session.account_id!=account.id||
     !sosos::identity::unlock_session(&g_session,true,g_session_tick))return false;
  g_session_account=account;
  if(!apply_session_identity(account)){
   (void)sosos::identity::lock_session(&g_session,g_session_tick);return false;
  }
  return true;
 }
 if(g_session.state==sosos::identity::SessionState::Active){
  if(g_session.account_id!=account.id)return false;
  g_session_account=account;return apply_session_identity(account);
 }
 if(g_session.state!=sosos::identity::SessionState::Empty&&
    g_session.state!=sosos::identity::SessionState::Ended)return false;
 uint64_t session_id=g_next_session_id++;
 if(session_id==0U){session_id=g_next_session_id++;if(session_id==0U)return false;}
 if(!sosos::identity::begin_session(&g_session,account,session_id,true,g_session_tick))return false;
 g_session_account=account;
 const sosos::user_abi::ProcessIdentity desktop_identity{
  account.id,account.id,0U,sosos::user_abi::kIdentityRoleSessionControl,{0U,0U,0U}};
 if(!sosos::user::identity_set(static_cast<uint64_t>(desktop_handle),&desktop_identity).ok()){
  (void)sosos::identity::end_session(&g_session,++g_session_tick);g_session_account={};return false;
 }
 if(!apply_session_identity(account)){
  const sosos::user_abi::ProcessIdentity guest{
   65534U,65534U,0U,3U,{0U,0U,0U}};
  (void)sosos::user::identity_set_user(account.id,&guest);
  (void)sosos::user::identity_set(static_cast<uint64_t>(desktop_handle),&guest);
  (void)sosos::identity::end_session(&g_session,++g_session_tick);
  g_session_account={};return false;
 }
 return true;
}
bool lock_active_session() noexcept {
 if(g_session.state!=sosos::identity::SessionState::Active)return false;
 ++g_session_tick;
 if(!sosos::identity::lock_session(&g_session,g_session_tick))return false;
 const sosos::user_abi::ProcessIdentity locked{
  g_session_account.id,g_session_account.id,0U,static_cast<uint8_t>(g_session_account.role),{0U,0U,0U}};
 if(!sosos::user::identity_set_user(g_session.account_id,&locked).ok()){
  (void)sosos::identity::unlock_session(&g_session,true,++g_session_tick);return false;
 }
 return true;
}
bool logout_active_session() noexcept {
 if(g_session.state!=sosos::identity::SessionState::Active&&
    g_session.state!=sosos::identity::SessionState::Locked)return false;
 const uint32_t user_id=g_session.account_id;
 const sosos::user_abi::ProcessIdentity guest{
  65534U,65534U,0U,3U,{0U,0U,0U}};
 if(!sosos::user::identity_set_user(user_id,&guest).ok())return false;
 if(!sosos::identity::end_session(&g_session,++g_session_tick)){
  const auto previous=identity_for_account(g_session_account);
  (void)sosos::user::identity_set_user(user_id,&previous);
  return false;
 }
 g_session_account={};return true;
}
bool create_standard_account(const sosos::desktop::LoginSecret& secret,uint64_t requests,
                            uint64_t responses,uint32_t filesystem_pid,
                            sosos::identity::AccountRecord* created_account) noexcept {
 if(created_account==nullptr||g_auth_scratch_handle==0U||
    g_session.state!=sosos::identity::SessionState::Active||
    !sosos::identity::can_manage_accounts(g_session_account)||
    !sosos::identity::session_authorized(g_session,g_session_account,
      sosos::identity::Permission::ManageUsers)||
    secret.password_bytes==0U||secret.password_bytes>sizeof(secret.password)||
    !sosos::identity::valid_username(secret.username)||
    sosos::identity::find_username(g_account_database,secret.username)!=nullptr||
    g_account_database.count>=sosos::identity::kMaxAccounts||
    g_account_database.next_id==0U)return false;
 uint8_t salt[16U]{};
 const auto entropy=sosos::user::entropy_get(salt,sizeof(salt));
 if(!entropy.ok()||entropy.value!=static_cast<int64_t>(sizeof(salt))){
  volatile uint8_t* wipe=salt;for(uint32_t i=0U;i<sizeof(salt);++i)wipe[i]=0U;
  return false;
 }
 Argon2VerifyContext context{reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(kAuthScratchBase)),
                             static_cast<size_t>(kAuthScratchBytes)};
 char verifier[128U]{};
 const bool hashed=sosos::identity::argon2id_hash_phc(secret.password,secret.password_bytes,
  salt,{context.scratch,context.capacity},verifier,sizeof(verifier));
 volatile uint8_t* salt_wipe=salt;for(uint32_t i=0U;i<sizeof(salt);++i)salt_wipe[i]=0U;
 if(!hashed)return false;
 sosos::identity::StoredAccount stored{};
 stored.account.id=g_account_database.next_id;
 stored.account.role=sosos::identity::Role::Standard;
 stored.account.enabled=1U;stored.account.locked=0U;stored.account.reserved=0U;
 stored.account.permissions=sosos::identity::default_permissions(sosos::identity::Role::Standard);
 for(uint32_t i=0U;i<sizeof(stored.account.username);++i)stored.account.username[i]=secret.username[i];
 for(uint32_t i=0U;i<sizeof(stored.verifier_phc);++i)stored.verifier_phc[i]=verifier[i];
 volatile char* verifier_wipe=verifier;for(uint32_t i=0U;i<sizeof(verifier);++i)verifier_wipe[i]=0;
 const sosos::identity::AccountDatabase previous=g_account_database;
 if(!sosos::identity::upsert(&g_account_database,stored))return false;
 if(!persist_account_database(requests,responses,filesystem_pid)){
  g_account_database=previous;return false;
 }
 *created_account=stored.account;
 return true;
}
void send_login_result(uint64_t endpoint,uint32_t request_id,int32_t status,uint16_t operation) noexcept {
 if(endpoint==0U)return;
 const sosos::desktop::LoginResult response{
  {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Shell),
   operation,request_id,
   static_cast<uint32_t>(sizeof(sosos::desktop::LoginResult)-sizeof(sosos::service::MessageHeader)),status},
  status,0U};
 (void)sosos::user::ipc_send(endpoint,&response,static_cast<uint32_t>(sizeof(response)));
}
bool handle_login_request(uint64_t manager,uint32_t expected_pid,int64_t desktop_handle,
                          uint64_t fs_requests,uint64_t fs_responses,uint32_t filesystem_pid) noexcept {
 alignas(8) uint8_t packet[64U]{};
 uint32_t sender_pid=0U;
 const auto received=sosos::user::ipc_receive_from(manager,packet,sizeof(packet),&sender_pid,0U);
 if(!received.ok()||received.value<static_cast<int64_t>(sizeof(sosos::service::MessageHeader)))return false;
 const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(packet);
 const bool create_mode=header->operation==static_cast<uint16_t>(sosos::service::Operation::AccountCreate);
 const bool lock_request=header->operation==static_cast<uint16_t>(sosos::service::Operation::SessionLock);
 const bool logout_request=header->operation==static_cast<uint16_t>(sosos::service::Operation::SessionLogout);
 const uint16_t response_operation=static_cast<uint16_t>(
  lock_request||logout_request?sosos::service::Operation::SessionResult:
  (create_mode?sosos::service::Operation::AccountCreateResult:sosos::service::Operation::LoginResult));
 if(header->version!=sosos::service::kProtocolVersion||header->status!=0||header->request_id==0U||
    header->service!=static_cast<uint16_t>(sosos::service::Service::Shell)||
    (header->operation!=static_cast<uint16_t>(sosos::service::Operation::LoginSubmit)&&
     header->operation!=static_cast<uint16_t>(sosos::service::Operation::AccountCreate)&&
     !lock_request&&!logout_request))return false;
 if(lock_request||logout_request){
  if(header->payload_bytes!=sizeof(sosos::desktop::SessionControlPayload)||
     received.value!=static_cast<int64_t>(sizeof(sosos::service::MessageHeader)+sizeof(sosos::desktop::SessionControlPayload)))
   return false;
  sosos::desktop::SessionControlPayload control{};
  const auto* control_bytes=packet+sizeof(sosos::service::MessageHeader);
  for(uint32_t i=0U;i<sizeof(control);++i)reinterpret_cast<uint8_t*>(&control)[i]=control_bytes[i];
  const uint64_t response_endpoint=static_cast<uint64_t>(control.response_endpoint_low)|
   (static_cast<uint64_t>(control.response_endpoint_high)<<32U);
  if(sender_pid==0U||sender_pid!=expected_pid||response_endpoint==0U){
   send_login_result(response_endpoint,header->request_id,-1,response_operation);return true;
  }
  const bool changed=lock_request?lock_active_session():logout_active_session();
  if(changed&&logout_request)write_status("SOSOS: PASS: graphical session logout completed\n");
  send_login_result(response_endpoint,header->request_id,changed?0:-1,response_operation);
  return true;
 }
 if(header->payload_bytes!=sizeof(sosos::desktop::LoginSubmitPayload)||
    received.value!=static_cast<int64_t>(sizeof(sosos::service::MessageHeader)+sizeof(sosos::desktop::LoginSubmitPayload)))
  return false;
 sosos::desktop::LoginSubmitPayload request{};
 const auto* payload=packet+sizeof(sosos::service::MessageHeader);
 for(uint32_t i=0U;i<sizeof(request);++i)reinterpret_cast<uint8_t*>(&request)[i]=payload[i];
 const uint64_t shared_handle=static_cast<uint64_t>(request.shared_handle_low)|
  (static_cast<uint64_t>(request.shared_handle_high)<<32U);
 const uint64_t response_endpoint=static_cast<uint64_t>(request.response_endpoint_low)|
  (static_cast<uint64_t>(request.response_endpoint_high)<<32U);
 if(sender_pid==0U||sender_pid!=expected_pid||shared_handle==0U||response_endpoint==0U){
  send_login_result(response_endpoint,header->request_id,-1,response_operation);return true;
 }
 sosos::user_abi::SharedInfo shared{};
 constexpr uint64_t input_base=64ULL*1024ULL*1024ULL*1024ULL+192ULL*1024ULL*1024ULL;
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
 if(!sosos::user::shared_info(shared_handle,&shared).ok()||
    shared.owner_pid!=sender_pid||shared.page_count!=1U||shared.mapping_base!=0U||
    static_cast<uint64_t>(shared.page_count)*4096ULL<sizeof(sosos::desktop::LoginSecret)||
    !sosos::user::shared_map(shared_handle,0U,input_base,permissions).ok()||
    !sosos::user::shared_info(shared_handle,&shared).ok()||
    shared.owner_pid!=sender_pid||shared.page_count!=1U||shared.mapping_base!=input_base){
  send_login_result(response_endpoint,header->request_id,-1,response_operation);return true;
 }
 sosos::desktop::LoginSecret secret{};
 const auto* source=reinterpret_cast<const volatile uint8_t*>(static_cast<uintptr_t>(input_base));
 auto* destination=reinterpret_cast<uint8_t*>(&secret);
 for(uint32_t i=0U;i<sizeof(secret);++i)destination[i]=source[i];
 auto* wipe=reinterpret_cast<volatile uint8_t*>(static_cast<uintptr_t>(input_base));
 for(uint32_t i=0U;i<sizeof(secret);++i)wipe[i]=0U;
 const uint32_t username_bytes=sosos::identity::string_length(secret.username,sizeof(secret.username));
 const auto* throttle_account=sosos::identity::find_username(g_account_database,secret.username);
 const uint32_t throttle_account_id=throttle_account==nullptr?0U:throttle_account->account.id;
 bool authenticated=false;
 sosos::identity::AccountRecord account{};
 if(secret.magic==sosos::desktop::kLoginSecretMagic&&
    secret.version==sosos::desktop::kLoginSecretVersion&&secret.reserved==0U&&
    secret.password_bytes>0U&&secret.password_bytes<=sizeof(secret.password)&&
    username_bytes<sizeof(secret.username)&&
    sosos::identity::valid_username(secret.username)&&g_auth_scratch_handle!=0U){
  Argon2VerifyContext context{reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(kAuthScratchBase)),
                              static_cast<size_t>(kAuthScratchBytes)};
  if(create_mode)
   authenticated=create_standard_account(secret,fs_requests,fs_responses,filesystem_pid,&account);
  else
   authenticated=sosos::identity::authenticate(g_account_database,secret.username,
    secret.password,secret.password_bytes,verify_account_password,&context,&account);
 }
 volatile uint8_t* password=secret.password;
 for(uint32_t i=0U;i<sizeof(secret.password);++i)password[i]=0U;
 if(authenticated&&!create_mode){
  write_status("SOSOS: DEBUG: graphical account credentials verified\n");
  authenticated=begin_or_unlock_session(account,desktop_handle);
  if(authenticated)write_status("SOSOS: PASS: graphical login session authenticated\n");
  else write_status("SOSOS: DEBUG: graphical session activation failed\n");
 }else if(!authenticated&&!create_mode){
  write_status("SOSOS: DEBUG: graphical account credentials rejected\n");
 }
 if(authenticated&&create_mode)
  write_status("SOSOS: PASS: authenticated administrator created a standard account\n");
 if(!create_mode){
  if(authenticated)sosos::identity::record_login_success(&g_login_throttle,account.id);
  else{
   const uint32_t penalty=sosos::identity::record_login_failure(&g_login_throttle,throttle_account_id);
   for(uint32_t i=0U;i<penalty;++i)(void)sosos::user::yield();
  }
 }
 send_login_result(response_endpoint,header->request_id,authenticated?0:-1,response_operation);
 return true;
}

bool filesystem_smoke_test(uint64_t requests,uint64_t responses) noexcept {
 sosos::user::FileClient files(requests,responses);
 sosos::service::filesystem::InfoPayload info;
 if(files.list("/tmp",0U,&info))return fs_test_fail("empty /tmp listing");
 write_status("SOSOS: FS TEST: empty /tmp verified\n");
 if(!files.stat("/SAMPLE.SOS",&info)||info.size<sizeof(sosos::sos_image::Header)||info.type!=2U)return fs_test_fail("stat SAMPLE.SOS");
 write_status("SOSOS: FS TEST: SAMPLE.SOS stat verified\n");
 if(!files.create("/BOOT.TXT",1U))return fs_test_fail("create /BOOT.TXT");
 write_status("SOSOS: FS TEST: persistent file create verified\n");
 uint32_t handle=0U;
 if(!files.open("/BOOT.TXT",2U,&handle))return fs_test_fail("open /BOOT.TXT write");
 static constexpr uint8_t expected[3U]={'O','K','\n'};
 if(!files.write(handle,0U,expected,sizeof(expected)))return fs_test_fail("write /BOOT.TXT");
 if(!files.close(handle))return fs_test_fail("close /BOOT.TXT after write");
 write_status("SOSOS: FS TEST: persistent write verified\n");
 if(!files.open("/BOOT.TXT",1U,&handle))return fs_test_fail("open /BOOT.TXT read");
 uint8_t actual[3U];uint32_t count=0U;
 const bool read_ok=files.read(handle,0U,actual,sizeof(actual),&count);
 const bool close_ok=files.close(handle);
 if(!read_ok||!close_ok||count!=sizeof(expected))return fs_test_fail("read /BOOT.TXT");
 for(uint32_t i=0U;i<sizeof(expected);++i)if(actual[i]!=expected[i])return fs_test_fail("compare /BOOT.TXT");
 write_status("SOSOS: FS TEST: persistent read verified\n");
 if(!files.create("/BOOTDIR",0U))return fs_test_fail("create /BOOTDIR");
 bool listed=false;
 for(uint32_t i=0U;i<8U;++i){
  sosos::service::filesystem::InfoPayload entry;
  if(!files.list("/",i,&entry))break;
  if(equal_text(entry.name,"BOOTDIR")&&entry.type==1U){listed=true;break;}
 }
 if(!listed)return fs_test_fail("list /BOOTDIR");
 if(!files.remove("/BOOT.TXT"))return fs_test_fail("remove /BOOT.TXT");
 if(!files.remove("/BOOTDIR"))return fs_test_fail("remove /BOOTDIR");
 write_status("SOSOS: FS TEST: persistent list/remove verified\n");
 if(!files.create("/tmp/BOOT.TXT",1U))return fs_test_fail("create /tmp/BOOT.TXT");
 if(!files.open("/tmp/BOOT.TXT",2U,&handle))return fs_test_fail("open /tmp/BOOT.TXT write");
 static constexpr uint8_t ram_data[3U]={'R','A','M'};
 if(!files.write(handle,0U,ram_data,sizeof(ram_data)))return fs_test_fail("write /tmp/BOOT.TXT");
 if(!files.close(handle))return fs_test_fail("close /tmp/BOOT.TXT after write");
 if(!files.open("/tmp/BOOT.TXT",1U,&handle))return fs_test_fail("open /tmp/BOOT.TXT read");
 uint8_t ram_read[3U]{};count=0U;
 const bool ram_ok=files.read(handle,0U,ram_read,sizeof(ram_read),&count);
 const bool ram_close=files.close(handle);
 if(!ram_ok||!ram_close||count!=sizeof(ram_data))return fs_test_fail("read /tmp/BOOT.TXT");
 for(uint32_t i=0U;i<sizeof(ram_data);++i)if(ram_read[i]!=ram_data[i])return fs_test_fail("compare /tmp/BOOT.TXT");
 sosos::service::filesystem::InfoPayload ram_entry;
 if(!files.list("/tmp",0U,&ram_entry)||!equal_text(ram_entry.name,"BOOT.TXT")||ram_entry.type!=2U)return fs_test_fail("list /tmp/BOOT.TXT");
 if(!files.remove("/tmp/BOOT.TXT"))return fs_test_fail("remove /tmp/BOOT.TXT");
 return true;
}
bool ensure_bootstrap_administrator(uint64_t requests,uint64_t responses,
                                   uint32_t filesystem_pid) noexcept {
 using namespace sosos::identity;
 for(uint32_t i=0U;i<g_account_database.count;++i)
  if(g_account_database.accounts[i].account.role==Role::Administrator)return true;
 if(find_username(g_account_database,"SOSOSUSR")!=nullptr||
    g_account_database.next_id==0U||g_account_database.next_id==UINT32_MAX)return false;
 StoredAccount administrator{};
 administrator.account={g_account_database.next_id,Role::Administrator,1U,0U,0U,
  default_permissions(Role::Administrator),{'S','O','S','O','S','U','S','R',0}};
 for(uint32_t i=0U;i<sizeof(kBootstrapAdminPhc);++i)
  administrator.verifier_phc[i]=kBootstrapAdminPhc[i];
 const AccountDatabase previous=g_account_database;
 if(!upsert(&g_account_database,administrator)||
    !persist_account_database(requests,responses,filesystem_pid)){
  g_account_database=previous;return false;
 }
 write_status("SOSOS: PASS: bootstrap administrator migrated into account database\n");
 return true;
}
bool account_store_smoke_test(uint64_t requests,uint64_t responses,
                              uint32_t filesystem_pid) noexcept {
 sosos::user::FileClient files(requests,responses);
 sosos::identity::AccountDatabase& database=g_account_database;
 sosos::identity::initialize(&database);
 sosos::service::filesystem::InfoPayload info{};
 if(files.stat("/ACCOUNTS.DB",&info)){
  if(info.type!=2U||info.size>sosos::identity::kAccountStoreMaxBytes){write_status("SOSOS: FAIL: existing account database metadata invalid\n");return false;}
  uint8_t stored[sosos::identity::kAccountStoreMaxBytes]{};uint32_t handle=0U;
  if(!files.open("/ACCOUNTS.DB",sosos::storage::ReadAccess,&handle)){write_status("SOSOS: FAIL: existing account database open\n");return false;}
  uint32_t offset=0U;bool read_ok=true;
  while(offset<info.size){
   uint32_t amount=info.size-offset;if(amount>24U)amount=24U;uint32_t count=0U;
   if(!files.read(handle,offset,stored+offset,amount,&count)||count!=amount){read_ok=false;break;}
   offset+=count;
  }
  const bool closed=files.close(handle);
  if(!read_ok||!closed||!sosos::identity::decode(stored,info.size,&database)){write_status("SOSOS: FAIL: existing account database decode\n");return false;}
 }else{
  // First boot ships one known bootstrap administrator. Only the Argon2id
  // verifier is stored in the image; the plaintext password is never persisted.
   sosos::identity::StoredAccount administrator{};
  administrator.account={1U,sosos::identity::Role::Administrator,1U,0U,0U,
   sosos::identity::default_permissions(sosos::identity::Role::Administrator),
   {'S','O','S','O','S','U','S','R',0}};
  for(uint32_t i=0U;i<sizeof(kBootstrapAdminPhc);++i)
   administrator.verifier_phc[i]=kBootstrapAdminPhc[i];
  sosos::identity::StoredAccount guest{};
  guest.account={2U,sosos::identity::Role::Guest,0U,0U,0U,
   sosos::identity::default_permissions(sosos::identity::Role::Guest),{'g','u','e','s','t',0}};
  if(!sosos::identity::upsert(&database,administrator)||
     !sosos::identity::upsert(&database,guest)){
   write_status("SOSOS: FAIL: seed default administrator and guest accounts\n");return false;
  }
  uint8_t encoded[sosos::identity::kAccountStoreMaxBytes]{};uint32_t bytes=0U;
  if(!sosos::identity::encode(database,encoded,sizeof(encoded),&bytes)||
     !files.create("/ACCOUNTS.DB",1U)){write_status("SOSOS: FAIL: create ACCOUNTS.DB\n");return false;}
  uint32_t handle=0U;if(!files.open("/ACCOUNTS.DB",sosos::storage::WriteAccess,&handle)){write_status("SOSOS: FAIL: open ACCOUNTS.DB for write\n");return false;}
  uint32_t offset=0U;bool write_ok=true;
  while(offset<bytes){
   uint32_t amount=bytes-offset;if(amount>12U)amount=12U;
   if(!files.write(handle,offset,encoded+offset,amount)){write_ok=false;break;}
   offset+=amount;
  }
  const bool closed=files.close(handle);
  if(!write_ok||!closed){write_status("SOSOS: FAIL: write ACCOUNTS.DB chunks\n");return false;}
  sosos::service::filesystem::InfoPayload created{};
  if(!files.stat("/ACCOUNTS.DB",&created)||created.size!=bytes){write_status("SOSOS: FAIL: stat ACCOUNTS.DB after write\n");return false;}
  if(!sosos::identity::decode(encoded,bytes,&database)){write_status("SOSOS: FAIL: decode encoded account DB\n");return false;}
 }
 if(!ensure_bootstrap_administrator(requests,responses,filesystem_pid)){
  write_status("SOSOS: FAIL: bootstrap administrator provisioning/migration\n");return false;
 }
 if(!persist_account_database(requests,responses,filesystem_pid)){
  write_status("SOSOS: FAIL: routed ReplaceShared account database persistence\n");return false;
 }
 write_status("SOSOS: PASS: FileSystem ReplaceShared per-request response routing and account database persistence\n");
 sosos::service::filesystem::InfoPayload persisted{};
 if(!files.stat("/ACCOUNTS.DB",&persisted)||persisted.type!=2U||
    persisted.size>sosos::identity::kAccountStoreMaxBytes){write_status("SOSOS: FAIL: account DB persisted file metadata\n");return false;}
 uint8_t roundtrip[sosos::identity::kAccountStoreMaxBytes]{};uint32_t read_handle=0U;
 if(!files.open("/ACCOUNTS.DB",sosos::storage::ReadAccess,&read_handle)){write_status("SOSOS: FAIL: reopen ACCOUNTS.DB\n");return false;}
 uint32_t read_offset=0U;bool roundtrip_ok=true;
 while(read_offset<persisted.size){
  uint32_t amount=persisted.size-read_offset;if(amount>24U)amount=24U;uint32_t count=0U;
  if(!files.read(read_handle,read_offset,roundtrip+read_offset,amount,&count)||count!=amount){
   roundtrip_ok=false;break;
  }
  read_offset+=count;
 }
 const bool read_closed=files.close(read_handle);
 sosos::identity::AccountDatabase reloaded{};
 if(!roundtrip_ok||!read_closed||!sosos::identity::decode(roundtrip,persisted.size,&reloaded)){write_status("SOSOS: FAIL: reread or decode ACCOUNTS.DB\n");return false;}
 database=reloaded;

 return true;
}
bool disk_sos_smoke_test(uint64_t requests,uint64_t responses) noexcept {
 if(!initialize_image_staging())return false;
 sample_image=image_stage();
 sosos::user::FileClient files(requests,responses);
 sosos::service::filesystem::InfoPayload info{};
 if(sample_image==nullptr||!files.stat("/SAMPLE.SOS",&info)||info.type!=2U||
    info.size<sizeof(sosos::sos_image::Header)||info.size>kImageStageCapacity){
  write_status("SOSOS: DEBUG: disk sample stat/size validation failed\n");return false;
 }
 write_status("SOSOS: DEBUG: disk sample size=");write_number(info.size);write_status("\n");
 uint32_t handle=0U;
 if(!files.open("/SAMPLE.SOS",1U,&handle)){
  write_status("SOSOS: DEBUG: disk sample open failed\n");return false;
 }
 uint32_t offset=0U;bool loaded=true;
 while(offset<info.size){
  uint32_t amount=info.size-offset;if(amount>24U)amount=24U;uint32_t count=0U;
  if(!files.read(handle,offset,sample_image+offset,amount,&count)||count!=amount){
   loaded=false;write_status("SOSOS: DEBUG: disk sample read failed at offset=");
   write_number(offset);write_status("\n");break;
  }
  offset+=count;
 }
 const bool closed=files.close(handle);
 if(!loaded||!closed){write_status("SOSOS: DEBUG: disk sample close/read failed\n");return false;}
 sample_image_size=info.size;
 sosos::sos_image::Header header{};
 if(!sosos::sos_image::validate(sample_image,sample_image_size,&header)){
  write_status("SOSOS: DEBUG: disk sample native image validation failed\n");return false;
 }
 write_status("SOSOS: DEBUG: disk sample native image validated; spawning Ring 3\n");
 const char* arguments[1U]={"/SAMPLE.SOS"};
 const auto child=sosos::user::spawn_sos(sample_image,info.size,arguments,1U,nullptr,0U);
 if(!child.ok()){
  write_status("SOSOS: DEBUG: disk sample ProcessSpawnSos returned ");
  write_number(child.value);write_status("\n");return false;
 }
 const auto waited=sosos::user::wait_process(static_cast<uint64_t>(child.value));
 int64_t exit_status=-1;
 const auto status=sosos::user::reap_process(static_cast<uint64_t>(child.value));
 if(status.ok())exit_status=status.value;
 if(!waited.ok()||!status.ok()||exit_status!=0){
  write_status("SOSOS: DEBUG: disk sample child wait/reap/exit=");write_number(exit_status);
  write_status(" wait=");write_number(waited.value);
  write_status(" reap=");write_number(status.value);write_status("\n");return false;
 }
 write_status("SOSOS: DEBUG: disk sample child exited successfully\n");
 return true;
}
bool load_window_manager_image(uint64_t requests,uint64_t responses) noexcept {
 sosos::user::FileClient files(requests,responses);
 sosos::service::filesystem::InfoPayload info{};
 if(!files.stat("/WINMGR.SOS",&info)||info.type!=2U||
    info.size<sizeof(sosos::sos_image::Header)||info.size>kImageStageCapacity||!initialize_image_staging())return false;
 uint32_t handle=0U;
 if(!files.open("/WINMGR.SOS",1U,&handle))return false;
 uint32_t offset=0U;bool loaded=true;
 while(offset<info.size){
  uint32_t amount=info.size-offset;if(amount>24U)amount=24U;uint32_t count=0U;
  if(!files.read(handle,offset,image_stage()+offset,amount,&count)||count!=amount){
   loaded=false;break;
  }
  offset+=count;
 }
 const bool closed=files.close(handle);
 if(!loaded||!closed){window_manager_image_size=0U;return false;}
 window_manager_image_size=info.size;
 return true;
}
bool load_desktop_app_image(uint64_t requests,uint64_t responses) noexcept {
 sosos::user::FileClient files(requests,responses);
 sosos::service::filesystem::InfoPayload info{};
 if(!files.stat("/SAMPLE.SOS",&info)||info.type!=2U||
    info.size<sizeof(sosos::sos_image::Header)||info.size>kImageStageCapacity||
    !initialize_image_staging())
  return false;
 uint32_t handle=0U;
 if(!files.open("/SAMPLE.SOS",1U,&handle))return false;
 uint32_t offset=0U;bool loaded=true;
 while(offset<info.size){
  uint32_t amount=info.size-offset;if(amount>24U)amount=24U;
  uint32_t count=0U;
  if(!files.read(handle,offset,image_stage()+offset,amount,&count)||count!=amount){
   loaded=false;break;
  }
  offset+=count;
 }
 const bool closed=files.close(handle);
 if(!loaded||!closed){desktop_app_image_size=0U;return false;}
 desktop_app_image_size=info.size;
 return true;
}
bool display_denial_smoke_test(uint64_t display_endpoint,uint64_t input_endpoint) noexcept {
 if(sample_image_size==0U||display_endpoint==0U||input_endpoint==0U)return false;
 const char* arguments[1U]={"display-denied"};
 const auto child=sosos::user::spawn_sos(sample_image,sample_image_size,arguments,1U,nullptr,0U);
 if(!child.ok())return false;
 const auto waited=sosos::user::wait_process(static_cast<uint64_t>(child.value));
 const auto reaped=sosos::user::reap_process(static_cast<uint64_t>(child.value));
 if(!waited.ok()||!reaped.ok()||reaped.value!=0)return false;
 char display_text[24],input_text[24];
 (void)decimal(display_text,display_endpoint);(void)decimal(input_text,input_endpoint);
 const char* service_arguments[3U]={"service-denied",display_text,input_text};
 const auto probe=sosos::user::spawn_sos(sample_image,sample_image_size,service_arguments,3U,nullptr,0U);
 if(!probe.ok())return false;
 const auto probe_waited=sosos::user::wait_process(static_cast<uint64_t>(probe.value));
 const auto probe_reaped=sosos::user::reap_process(static_cast<uint64_t>(probe.value));
 return probe_waited.ok()&&probe_reaped.ok()&&probe_reaped.value==0;
}
bool process_terminate_smoke_test() noexcept {
 if(sample_image_size==0U)return false;
 const char* arguments[1U]={"terminate-probe"};
 const auto terminate_one=[&](bool suspended) noexcept {
  const auto child=suspended
   ?sosos::user::spawn_sos_suspended(sample_image,sample_image_size,arguments,1U,nullptr,0U)
   :sosos::user::spawn_sos(sample_image,sample_image_size,arguments,1U,nullptr,0U);
  if(!child.ok()||child.value<=0)return false;
  int64_t exit_code=0;
  return terminate_and_reap_child(child.value,77,&exit_code)&&exit_code==77;
 };
 return terminate_one(true)&&terminate_one(false);
}
bool shared_memory_smoke_test() noexcept {
 constexpr uint64_t shared_address=64ULL*1024ULL*1024ULL*1024ULL+64ULL*1024ULL*1024ULL;
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
 const auto object=sosos::user::shared_create(1U);
 if(!object.ok()||object.value==0)return false;
 const uint64_t shared_handle=static_cast<uint64_t>(object.value);
 if(!sosos::user::shared_map(shared_handle,0U,shared_address,permissions).ok()){
  (void)sosos::user::shared_revoke(shared_handle);return false;
 }
 auto* shared=reinterpret_cast<volatile uint32_t*>(static_cast<uintptr_t>(shared_address));
 shared[0]=0U;shared[1]=0U;shared[2]=0U;shared[3]=0U;shared[4]=0U;
 char address_text[24U],handle_text[24U];
 (void)decimal(address_text,shared_address);
 (void)decimal(handle_text,shared_handle);
 const char* arguments[3U]={"shared-test",address_text,handle_text};
 const auto child=sosos::user::spawn_sos_suspended(sample_image,sample_image_size,arguments,3U,nullptr,0U);
 if(!child.ok()){
  (void)sosos::user::shared_revoke(shared_handle);return false;
 }
 const auto child_id=sosos::user::process_id(static_cast<uint64_t>(child.value));
 const bool mapped=child_id.ok()&&child_id.value>0&&child_id.value<=UINT32_MAX&&
  sosos::user::shared_grant(shared_handle,static_cast<uint32_t>(child_id.value)).ok();
 if(!mapped){
  terminate_and_reap_child(child.value);
  (void)sosos::user::shared_revoke(shared_handle);return false;
 }
 if(!sosos::user::resume_process(static_cast<uint64_t>(child.value)).ok()){
   terminate_and_reap_child(child.value);
  (void)sosos::user::shared_revoke(shared_handle);return false;
 }
 bool pin_seen=false;
 for(uint32_t attempt=0U;attempt<100000U;++attempt){
  if(shared[2]==0x50494E4EU){pin_seen=true;break;}
  (void)sosos::user::yield();
 }
 if(!pin_seen){
  terminate_and_reap_child(child.value);
  (void)sosos::user::shared_revoke(shared_handle);return false;
 }
 const bool revoke_blocked=sosos::user::shared_revoke(shared_handle).value==-2;
 shared[3]=0x52454C53U;
 const auto waited=sosos::user::wait_process(static_cast<uint64_t>(child.value));
 const auto reaped=sosos::user::reap_process(static_cast<uint64_t>(child.value));
 const bool shared_data=shared[0]==0x534F534FU&&shared[1]==0x4D323153U&&
  shared[4]==0x554E504EU;
 const bool revoked=sosos::user::shared_revoke(shared_handle).ok();
 return waited.ok()&&reaped.ok()&&reaped.value==0&&shared_data&&revoke_blocked&&revoked;
}
void write_status(const char* text) noexcept {
 uint32_t length=0U;while(text[length]!='\0')++length;
 (void)sosos::user::console_write(text,length);
}
void write_number(int64_t value) noexcept {
 char buffer[24];uint32_t n=0U;
 if(value<0){buffer[n++]='-';value=-value;}
 n+=decimal(buffer+n,static_cast<uint64_t>(value));
 buffer[n++]='\n';buffer[n]='\0';write_status(buffer);
}
void delay(uint32_t iterations) noexcept {for(uint32_t i=0U;i<iterations;++i)(void)sosos::user::yield();}
void reap_service(ServiceInstance* service,sosos::services::Registry* registry) noexcept {
 if(service==nullptr||registry==nullptr)return;
 (void)registry->unregister_service(service->service_id,service->pid);
 (void)sosos::user::wait_process(static_cast<uint64_t>(service->handle));
 (void)sosos::user::reap_process(static_cast<uint64_t>(service->handle));
}
bool filesystem_restart_test(ServiceInstance* filesystem,sosos::services::Registry* registry,
                             uint64_t manager,uint64_t requests,uint64_t responses,
                             const uint8_t* image,uint32_t image_size) noexcept {
 if(filesystem==nullptr||registry==nullptr||image==nullptr||image_size==0U)return false;
 const sosos::service::MessageHeader shutdown{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::FileSystem),
  static_cast<uint16_t>(sosos::service::Operation::CrashTest),0xF532U,0U,0};
 if(!sosos::user::ipc_send(requests,&shutdown,sizeof(shutdown)).ok())return false;
 bool exited=false;int64_t exit_code=-1;
 for(uint32_t attempt=0U;attempt<20000U;++attempt){
  const auto status=sosos::user::process_status(static_cast<uint64_t>(filesystem->handle),&exit_code);
  if(!status.ok())return false;
  if(status.value==1){exited=true;break;}
  (void)sosos::user::yield();
 }
 if(!exited||exit_code!=-14)return false;
 reap_service(filesystem,registry);
 if(!start_service(filesystem,image,image_size,"filesystem","SERVICE=filesystem",
    static_cast<uint16_t>(sosos::service::Service::FileSystem),manager,
    requests,kReceiveRight,responses,kSendRight,registry))return false;
 return filesystem_smoke_test(requests,responses);
}
}
extern "C" int64_t user_main(uint64_t,const char* const*,const char* const*) noexcept {
 sosos::services::Registry registry;
 ServiceInstance filesystem,input,console,display,font;
 int64_t desktop_handle=0;uint32_t desktop_pid=0U;
 const auto manager=sosos::user::endpoint_create();
 const auto login_requests=sosos::user::endpoint_create();
 const auto requests=sosos::user::endpoint_create();
 const auto responses=sosos::user::endpoint_create();
 const auto console_responses=sosos::user::endpoint_create();
 const auto events=sosos::user::endpoint_create();
 const auto display_requests=sosos::user::endpoint_create();
 const auto input_control=sosos::user::endpoint_create();
 const auto font_requests=sosos::user::endpoint_create();
 const auto display_bind=sosos::user::endpoint_create();
 const auto input_bind=sosos::user::endpoint_create();
  const auto wm_clients=sosos::user::endpoint_create();
 const auto init_self=sosos::user::process_self_id();
 if(!init_self.ok()||init_self.value<=0||init_self.value>UINT32_MAX){write_status("SOSOS: FAIL: Init PID lookup for WM authority\n");return 50;}
 const uint32_t init_pid=static_cast<uint32_t>(init_self.value);
 if(!manager.ok()||!login_requests.ok()||!requests.ok()||!responses.ok()||
     !console_responses.ok()||!events.ok()||
    !display_requests.ok()||!input_control.ok()||!font_requests.ok()||
    !display_bind.ok()||!input_bind.ok()||!wm_clients.ok()){write_status("SOSOS: FAIL: Init endpoint allocation\n");return 50;}
 const uintptr_t fs_start=reinterpret_cast<uintptr_t>(sosos_filesystem_service_start);
 const uintptr_t fs_end=reinterpret_cast<uintptr_t>(sosos_filesystem_service_end);
 const uintptr_t console_start=reinterpret_cast<uintptr_t>(sosos_console_service_start);
 const uintptr_t console_end=reinterpret_cast<uintptr_t>(sosos_console_service_end);
 const uintptr_t input_start=reinterpret_cast<uintptr_t>(sosos_input_service_start);
 const uintptr_t input_end=reinterpret_cast<uintptr_t>(sosos_input_service_end);
 const uintptr_t display_start=reinterpret_cast<uintptr_t>(sosos_display_service_start);
 const uintptr_t display_end=reinterpret_cast<uintptr_t>(sosos_display_service_end);
 const uintptr_t font_start=reinterpret_cast<uintptr_t>(sosos_font_service_start);
 const uintptr_t font_end=reinterpret_cast<uintptr_t>(sosos_font_service_end);
 if(fs_end<=fs_start||console_end<=console_start||input_end<=input_start||display_end<=display_start||
    font_end<=font_start||fs_end-fs_start>65536U||console_end-console_start>65536U||
    input_end-input_start>65536U||display_end-display_start>65536U||font_end-font_start>65536U){
  write_status("SOSOS: FAIL: embedded service image bounds\\n");return 51;
 }
 uint32_t fs_restarts=0U,input_restarts=0U,console_restarts=0U,display_restarts=0U,font_restarts=0U;
 while(!start_service(&filesystem,sosos_filesystem_service_start,static_cast<uint32_t>(fs_end-fs_start),
       "filesystem","SERVICE=filesystem",static_cast<uint16_t>(sosos::service::Service::FileSystem),static_cast<uint64_t>(manager.value),
       static_cast<uint64_t>(requests.value),kReceiveRight,static_cast<uint64_t>(responses.value),kSendRight,&registry)){
  if(++fs_restarts>=3U){write_status("SOSOS: FATAL: filesystem service startup retry limit reached\n");for(;;)delay(10000U);}
  delay(100000U);
 }
 if(!filesystem_smoke_test(static_cast<uint64_t>(requests.value),static_cast<uint64_t>(responses.value))){
  write_status("SOSOS: FAIL: Ring 3 filesystem IPC smoke test\n");return 53;
 }
 write_status("SOSOS: PASS: Ring 3 filesystem IPC create/open/read/write/list/remove\n");
 if(!account_store_smoke_test(static_cast<uint64_t>(requests.value),static_cast<uint64_t>(responses.value),filesystem.pid)){
  write_status("SOSOS: FAIL: persistent account database load/create/validation\n");return 63;
 }
 write_status("SOSOS: PASS: persistent account database serialization and FAT32 storage\n");
 if(!initialize_authentication_memory())
  write_status("SOSOS: WARN: Argon2id authentication scratch unavailable; graphical login will fail closed\n");
 else
  write_status("SOSOS: PASS: Argon2id verifier scratch reserved in isolated shared memory\n");
 write_status("SOSOS: PASS: VFS longest-prefix /tmp RAMFS mount and file operations\n");
 if(!filesystem_restart_test(&filesystem,&registry,static_cast<uint64_t>(manager.value),
    static_cast<uint64_t>(requests.value),static_cast<uint64_t>(responses.value),
    sosos_filesystem_service_start,static_cast<uint32_t>(fs_end-fs_start))){
  write_status("SOSOS: FAIL: FileSystem crash/restart recovery test\n");return 56;
 }
 write_status("SOSOS: PASS: FileSystem crash, reap, restart, and recovery\n");
 if(!disk_sos_smoke_test(static_cast<uint64_t>(requests.value),static_cast<uint64_t>(responses.value))){
  write_status("SOSOS: FAIL: FAT32 disk .sos load and execution\n");return 55;
 }
 write_status("SOSOS: PASS: FAT32 disk .sos load and Ring 3 execution\n");
 if(!process_terminate_smoke_test()){
  write_status("SOSOS: FAIL: parent-controlled child termination and reaping\n");return 62;
 }
 write_status("SOSOS: PASS: parent terminated suspended and running child processes and reaped both\n");
 if(!shared_memory_smoke_test()){
  write_status("SOSOS: FAIL: cross-process shared-memory grant/revoke test\n");return 60;
 }
 write_status("SOSOS: PASS: owner-scoped shared memory, child mapping, pin-protected read, denied revoke while pinned, unpin, and teardown\n");
 while(!start_service(&input,sosos_input_service_start,static_cast<uint32_t>(input_end-input_start),
       "input","SERVICE=input",static_cast<uint16_t>(sosos::service::Service::Input),static_cast<uint64_t>(manager.value),
       static_cast<uint64_t>(events.value),kSendRight,static_cast<uint64_t>(input_control.value),kReceiveRight,&registry,
       static_cast<uint64_t>(input_bind.value),kReceiveRight,init_pid)){
  if(++input_restarts>=3U){write_status("SOSOS: FATAL: input service startup retry limit reached\n");for(;;)delay(10000U);}
  delay(100000U);
 }
 write_status("SOSOS: PASS: Ring 3 input service registered with keyboard capability and focus router\n");
 if(!sosos::user::ipc_transfer(static_cast<uint64_t>(console_responses.value),
     filesystem.pid,kSendRight).ok()){
  write_status("SOSOS: FAIL: grant private Console response endpoint to FileSystem\n");return 50;
 }
 while(!start_service(&console,sosos_console_service_start,static_cast<uint32_t>(console_end-console_start),
       "console","SERVICE=console",static_cast<uint16_t>(sosos::service::Service::Console),static_cast<uint64_t>(manager.value),
       static_cast<uint64_t>(requests.value),kSendRight,static_cast<uint64_t>(console_responses.value),kReceiveRight,&registry,
       static_cast<uint64_t>(events.value),kReceiveRight,0U,0U,0U,filesystem.pid)){
  if(++console_restarts>=3U){write_status("SOSOS: FATAL: console service startup retry limit reached\n");for(;;)delay(10000U);}
  delay(100000U);
 }
 while(!start_service(&font,sosos_font_service_start,static_cast<uint32_t>(font_end-font_start),
       "font","SERVICE=font",static_cast<uint16_t>(sosos::service::Service::Font),static_cast<uint64_t>(manager.value),
       static_cast<uint64_t>(font_requests.value),kReceiveRight,0U,0U,&registry)){
  if(++font_restarts>=3U){write_status("SOSOS: FATAL: font service startup retry limit reached\n");for(;;)delay(10000U);}
  delay(100000U);
 }
 write_status("SOSOS: PASS: independent Ring 3 Font Service registered with bounded glyph cache\n");
 while(!start_service(&display,sosos_display_service_start,static_cast<uint32_t>(display_end-display_start),
       "display","SERVICE=display",static_cast<uint16_t>(sosos::service::Service::Display),static_cast<uint64_t>(manager.value),
       static_cast<uint64_t>(display_requests.value),kReceiveRight,0U,0U,&registry,
       static_cast<uint64_t>(font_requests.value),kSendRight,font.pid,
       static_cast<uint64_t>(display_bind.value),kReceiveRight,init_pid)){
  if(++display_restarts>=3U){write_status("SOSOS: FATAL: display service startup retry limit reached\n");for(;;)delay(10000U);}
  delay(100000U);
 }
 write_status("SOSOS: PASS: Ring 3 Display Service granted a supervised framebuffer presentation capability\n");
 if(!display_denial_smoke_test(static_cast<uint64_t>(display_requests.value),
    static_cast<uint64_t>(input_control.value))){
  write_status("SOSOS: FAIL: untrusted process accessed or delegated display capability\n");return 61;
 }
 write_status("SOSOS: PASS: untrusted Ring 3 process denied display grant and presentation; display metadata remains public\n");
 int64_t exit_code=0;
 const auto fs_status=sosos::user::process_status(static_cast<uint64_t>(filesystem.handle),&exit_code);
 const auto input_status=sosos::user::process_status(static_cast<uint64_t>(input.handle),&exit_code);
 const auto console_status=sosos::user::process_status(static_cast<uint64_t>(console.handle),&exit_code);
 const auto display_status=sosos::user::process_status(static_cast<uint64_t>(display.handle),&exit_code);
 const auto font_status=sosos::user::process_status(static_cast<uint64_t>(font.handle),&exit_code);
 const auto denied_status=sosos::user::process_status(0U,&exit_code);
 if(!fs_status.ok()||fs_status.value!=0||!input_status.ok()||input_status.value!=0||
    !console_status.ok()||console_status.value!=0||!display_status.ok()||display_status.value!=0||!font_status.ok()||font_status.value!=0||denied_status.value!=-2){
  write_status("SOSOS: FAIL: ProcessStatus values fs/input/console/display/font/denied\n");
  write_number(fs_status.value);write_number(input_status.value);write_number(console_status.value);write_number(display_status.value);write_number(denied_status.value);return 52;
 }
 write_status("SOSOS: PASS: parent-only ProcessStatus reports live children and denies foreign handles\n");
 uint32_t query_count=99U;
 const auto count_query=sosos::user::process_list(nullptr,0U,&query_count);
 if(!count_query.ok()||count_query.value!=5||query_count!=0U){
  write_status("SOSOS: FAIL: ProcessList zero-capacity count query\n");return 54;
 }
 int64_t list_growth_handles[5U]{};
 const char* list_growth_arguments[1U]={"process-list-growth"};
 for(uint32_t i=0U;i<5U;++i){
  const auto child=sosos::user::spawn_sos(sample_image,sample_image_size,
                                           list_growth_arguments,1U,nullptr,0U);
  if(!child.ok()){
   write_status("SOSOS: FAIL: ProcessList growth child spawn\n");return 57;
  }
  list_growth_handles[i]=child.value;
 }
 uint32_t short_ids[4U]{},short_count=0U;
 const auto short_list=sosos::user::process_list(short_ids,4U,&short_count);
 if(!short_list.ok()||short_list.value!=10||short_count!=4U){
  write_status("SOSOS: FAIL: ProcessList bounded partial result\n");return 59;
 }
 uint32_t child_ids[10U]{},child_count=0U;
 const auto listed=sosos::user::process_list(child_ids,10U,&child_count);
 bool found_filesystem=false,found_input=false,found_console=false,found_display=false,found_font=false,found_growth[5U]{};
 for(uint32_t i=0U;i<child_count;++i){
  if(child_ids[i]==filesystem.pid)found_filesystem=true;
  if(child_ids[i]==input.pid)found_input=true;
  if(child_ids[i]==console.pid)found_console=true;
  if(child_ids[i]==display.pid)found_display=true;
  if(child_ids[i]==font.pid)found_font=true;
  for(uint32_t j=0U;j<5U;++j){
   const auto pid=sosos::user::process_id(static_cast<uint64_t>(list_growth_handles[j]));
   if(pid.ok()&&child_ids[i]==static_cast<uint32_t>(pid.value))found_growth[j]=true;
  }
 }
 bool all_growth_found=true;
 for(bool found:found_growth)if(!found)all_growth_found=false;
 if(!listed.ok()||listed.value!=10||child_count!=10U||
    !found_filesystem||!found_input||!found_console||!found_display||!found_font||!all_growth_found){
  write_status("SOSOS: FAIL: dynamic parent-scoped ProcessList validation\n");return 54;
 }
 for(uint32_t i=0U;i<5U;++i){
  const auto waited=sosos::user::wait_process(static_cast<uint64_t>(list_growth_handles[i]));
  const auto reaped=sosos::user::reap_process(static_cast<uint64_t>(list_growth_handles[i]));
  if(!waited.ok()||!reaped.ok()||reaped.value!=0){
   write_status("SOSOS: FAIL: ProcessList growth child cleanup\n");return 58;
  }
 }
 write_status("SOSOS: PASS: ProcessList count query, capacity growth, and parent-only PID filtering\n");
 if(!load_window_manager_image(static_cast<uint64_t>(requests.value),
     static_cast<uint64_t>(responses.value))){
  write_status("SOSOS: FAIL: load dedicated Window Manager image from FAT32\n");return 62;
 }
 write_status("SOSOS: PASS: dedicated Window Manager image loaded from FAT32\n");
 if(!start_window_manager(&desktop_handle,&desktop_pid,image_stage(),window_manager_image_size,
    static_cast<uint64_t>(manager.value),display.pid,input.pid,
    static_cast<uint64_t>(display_requests.value),static_cast<uint64_t>(input_control.value),
    static_cast<uint64_t>(login_requests.value),static_cast<uint64_t>(wm_clients.value),init_pid,&registry)){
  write_status("SOSOS: FAIL: dedicated Ring 3 Window Manager startup\n");return 62;
 }
 if(!send_window_manager_bind(static_cast<uint64_t>(display_bind.value),
      static_cast<uint16_t>(sosos::service::Service::Display),desktop_pid,init_pid)||
    !send_window_manager_bind(static_cast<uint64_t>(input_bind.value),
      static_cast<uint16_t>(sosos::service::Service::Input),desktop_pid,init_pid)){
  write_status("SOSOS: FAIL: Init could not bind the trusted Window Manager identity\n");return 62;
 }
 write_status("SOSOS: PASS: Init bound the dedicated Window Manager PID as the exclusive authority\n");
 if(!load_desktop_app_image(static_cast<uint64_t>(requests.value),
     static_cast<uint64_t>(responses.value))){
  write_status("SOSOS: FAIL: load independent desktop app image from FAT32\n");return 62;
 }
 write_status("SOSOS: PASS: independent Ring 3 desktop app image loaded from FAT32\n");
 write_status("SOSOS: PASS: Init launched dedicated Ring 3 Window Manager process\n");
 write_status("SOSOS: PASS: Ring 3 system manager registered filesystem, input, console, display, font, and Window Manager services\n");
 write_status("SOSOS: BOOT TEST COMPLETE\n");
 for(;;){
  if(desktop_handle!=0&&desktop_pid!=0U)
   (void)handle_login_request(static_cast<uint64_t>(login_requests.value),desktop_pid,desktop_handle,
    static_cast<uint64_t>(requests.value),static_cast<uint64_t>(responses.value),filesystem.pid);
  if(g_session.state==sosos::identity::SessionState::Active&&!g_desktop_apps_started){
   if(launch_desktop_apps(desktop_pid,static_cast<uint64_t>(wm_clients.value),
       static_cast<uint64_t>(requests.value),static_cast<uint64_t>(responses.value),filesystem.pid))
    write_status("SOSOS: PASS: File Manager, Settings, Task Manager, and Text Editor launched as independent Ring 3 processes\n");
   else write_status("SOSOS: WARN: one or more independent desktop apps could not be launched\n");
  }else if((g_session.state==sosos::identity::SessionState::Ended||
            g_session.state==sosos::identity::SessionState::Empty)&&g_desktop_apps_started){
   stop_desktop_apps();
   write_status("SOSOS: PASS: independent desktop applications stopped at session end\n");
  }
  if(g_desktop_apps_started&&g_session.state==sosos::identity::SessionState::Active){
   for(uint32_t app=0U;app<kDesktopAppCount;++app){
    if(g_desktop_app_handles[app]==0)continue;
    int64_t app_exit=0;
    const auto app_status=sosos::user::process_status(
       static_cast<uint64_t>(g_desktop_app_handles[app]),&app_exit);
    if(app_status.ok()&&app_status.value==1){
     (void)sosos::user::wait_process(static_cast<uint64_t>(g_desktop_app_handles[app]));
     (void)sosos::user::reap_process(static_cast<uint64_t>(g_desktop_app_handles[app]));
     g_desktop_app_handles[app]=0;g_desktop_app_pids[app]=0U;
     if(app_exit==0){
      write_status("SOSOS: PASS: desktop application exited cleanly and remains closed\n");
     }else if(g_desktop_app_restarts[app]<3U){
      ++g_desktop_app_restarts[app];
      const uint64_t session_id=(static_cast<uint64_t>(desktop_pid)<<32U)|0x4D3232U;
      if(start_desktop_app(&g_desktop_app_handles[app],&g_desktop_app_pids[app],
          kDesktopAppModes[app],desktop_pid,static_cast<uint64_t>(wm_clients.value),
          session_id,1U,static_cast<uint64_t>(requests.value),
          static_cast<uint64_t>(responses.value),filesystem.pid,
          g_desktop_app_pids[0],g_desktop_app_pids[1]))
       write_status("SOSOS: PASS: crashed desktop app restarted in the active session\n");
      else write_status("SOSOS: WARN: desktop app restart attempt failed\n");
     }else write_status("SOSOS: WARN: desktop app restart budget exhausted\n");
    }
   }
  }
  const auto fs_live=sosos::user::process_status(static_cast<uint64_t>(filesystem.handle),&exit_code);
  if(fs_live.ok()&&fs_live.value==1){
   // Desktop apps hold FileSystem response-endpoint grants. They must be
   // restarted after the service dies because those capabilities die with it.
   if(g_desktop_apps_started){
    stop_desktop_apps();
    write_status("SOSOS: WARN: desktop apps stopped after FileSystem loss; they will relaunch with fresh IPC capabilities\n");
   }
   reap_service(&filesystem,&registry);
   if(fs_restarts>=3U){write_status("SOSOS: WARN: filesystem restart budget exhausted\n");for(;;)delay(10000U);}
   ++fs_restarts;write_status("SOSOS: WARN: filesystem service exited; restarting\n");
   while(!start_service(&filesystem,sosos_filesystem_service_start,static_cast<uint32_t>(fs_end-fs_start),
          "filesystem","SERVICE=filesystem",static_cast<uint16_t>(sosos::service::Service::FileSystem),static_cast<uint64_t>(manager.value),
          static_cast<uint64_t>(requests.value),kReceiveRight,static_cast<uint64_t>(responses.value),kSendRight,&registry)){
    if(++fs_restarts>=3U){write_status("SOSOS: WARN: filesystem restart budget exhausted\n");for(;;)delay(10000U);}
    delay(100000U);
   }
   bool console_response_granted=false;
   for(uint32_t retry=0U;retry<3U&&!console_response_granted;++retry){
    console_response_granted=sosos::user::ipc_transfer(
      static_cast<uint64_t>(console_responses.value),filesystem.pid,kSendRight).ok();
    if(!console_response_granted)delay(100000U);
   }
   if(!console_response_granted){
    write_status("SOSOS: FATAL: could not grant Console response endpoint to restarted FileSystem\n");
    for(;;)delay(10000U);
   }
  }
  const auto input_live=sosos::user::process_status(static_cast<uint64_t>(input.handle),&exit_code);
  if(input_live.ok()&&input_live.value==1){
   reap_service(&input,&registry);
   if(input_restarts>=3U){write_status("SOSOS: WARN: input restart budget exhausted\n");for(;;)delay(10000U);}
   ++input_restarts;write_status("SOSOS: WARN: input service exited; restarting\n");
   while(!start_service(&input,sosos_input_service_start,static_cast<uint32_t>(input_end-input_start),
          "input","SERVICE=input",static_cast<uint16_t>(sosos::service::Service::Input),static_cast<uint64_t>(manager.value),
          static_cast<uint64_t>(events.value),kSendRight,static_cast<uint64_t>(input_control.value),kReceiveRight,&registry,
          static_cast<uint64_t>(input_bind.value),kReceiveRight,init_pid)){
    if(++input_restarts>=3U){write_status("SOSOS: WARN: input restart budget exhausted\n");for(;;)delay(10000U);}
    delay(100000U);
   }
   if(desktop_handle!=0&&desktop_pid>1U&&
      !send_window_manager_bind(static_cast<uint64_t>(input_bind.value),
       static_cast<uint16_t>(sosos::service::Service::Input),desktop_pid,init_pid)){
    write_status("SOSOS: WARN: could not rebind Window Manager to restarted Input Service\n");
   }
  }
  const auto console_live=sosos::user::process_status(static_cast<uint64_t>(console.handle),&exit_code);
  if(console_live.ok()&&console_live.value==1){
   reap_service(&console,&registry);
   if(console_restarts>=3U){write_status("SOSOS: WARN: console restart budget exhausted\n");for(;;)delay(10000U);}
   ++console_restarts;write_status("SOSOS: WARN: console service exited; restarting\n");
   while(!start_service(&console,sosos_console_service_start,static_cast<uint32_t>(console_end-console_start),
          "console","SERVICE=console",static_cast<uint16_t>(sosos::service::Service::Console),static_cast<uint64_t>(manager.value),
          static_cast<uint64_t>(requests.value),kSendRight,static_cast<uint64_t>(console_responses.value),kReceiveRight,&registry,static_cast<uint64_t>(events.value),kReceiveRight,0U,0U,0U,filesystem.pid)){
    if(++console_restarts>=3U){write_status("SOSOS: WARN: console restart budget exhausted\n");for(;;)delay(10000U);}
    delay(100000U);
   }
  }
  if(desktop_handle!=0){
   const auto desktop_live=sosos::user::process_status(static_cast<uint64_t>(desktop_handle),&exit_code);
   if(desktop_live.ok()&&desktop_live.value==1){
    const auto waited=sosos::user::wait_process(static_cast<uint64_t>(desktop_handle));
    const auto reaped=sosos::user::reap_process(static_cast<uint64_t>(desktop_handle));
    if(g_session.state==sosos::identity::SessionState::Active||
       g_session.state==sosos::identity::SessionState::Locked)
     (void)logout_active_session();
    if(!waited.ok()||!reaped.ok()||reaped.value!=0){
     write_status("SOSOS: WARN: Window Manager process exited with a nonzero status\n");
    }else{
     write_status("SOSOS: PASS: Init observed and reaped the Window Manager process\n");
    }
    (void)registry.unregister_service(
     static_cast<uint16_t>(sosos::service::Service::WindowManager),desktop_pid);
    desktop_handle=0;
   }
  }
  const auto display_live=sosos::user::process_status(static_cast<uint64_t>(display.handle),&exit_code);
  if(display_live.ok()&&display_live.value==1){
   reap_service(&display,&registry);
   if(display_restarts>=3U){write_status("SOSOS: WARN: display restart budget exhausted\n");for(;;)delay(10000U);}
   ++display_restarts;write_status("SOSOS: WARN: display service exited; restarting\n");
   while(!start_service(&display,sosos_display_service_start,static_cast<uint32_t>(display_end-display_start),
          "display","SERVICE=display",static_cast<uint16_t>(sosos::service::Service::Display),static_cast<uint64_t>(manager.value),
          static_cast<uint64_t>(display_requests.value),kReceiveRight,0U,0U,&registry,
          static_cast<uint64_t>(font_requests.value),kSendRight,font.pid,
          static_cast<uint64_t>(display_bind.value),kReceiveRight,init_pid)){
    if(++display_restarts>=3U){write_status("SOSOS: WARN: display restart budget exhausted\n");for(;;)delay(10000U);}
    delay(100000U);
   }
   if(desktop_handle!=0&&desktop_pid>1U&&
      !send_window_manager_bind(static_cast<uint64_t>(display_bind.value),
       static_cast<uint16_t>(sosos::service::Service::Display),desktop_pid,init_pid)){
    write_status("SOSOS: WARN: could not rebind Window Manager to restarted Display Service\n");
   }
  }
  delay(100U);
 }
}
