#include "sosos/runtime.hpp"
#include "sosos/desktop_protocol.hpp"
#include "sosos/software_renderer.hpp"
#include "sosos/desktop_shell_view.hpp"
#include "sosos/input_protocol.hpp"
#include "sosos/input_router.hpp"
#include "sosos/vmm_paging.hpp"
#include "sosos/window_manager_dispatcher.hpp"
#include "sosos/window_manager_ipc_backend.hpp"
#include "sosos/file_client.hpp"
#include "sosos/window_recovery.hpp"
#include <stdint.h>
namespace {
bool equal_text(const char* left,const char* right) noexcept {
 if(left==nullptr||right==nullptr)return false;uint32_t i=0U;
 while(left[i]!='\0'&&left[i]==right[i])++i;return left[i]==right[i];
}
uint64_t parse_decimal(const char* text) noexcept {
 if(text==nullptr||text[0]=='\0')return 0U;uint64_t value=0U;
 for(uint32_t i=0U;text[i]!='\0';++i){if(text[i]<'0'||text[i]>'9')return 0U;
  const uint64_t digit=static_cast<uint64_t>(text[i]-'0');
  if(value>(UINT64_MAX-digit)/10U)return 0U;value=value*10U+digit;}
 return value;
}
bool parse_decimal_pair(const char* text,uint64_t* first,uint64_t* second) noexcept {
 if(text==nullptr||first==nullptr||second==nullptr)return false;
 char prefix[24U]{};uint32_t length=0U;
 while(text[length]!='\0'&&text[length]!=':'&&length+1U<sizeof(prefix)){
  prefix[length]=text[length];++length;
 }
 if(text[length]!=':'||length==0U)return false;
 prefix[length]='\0';
 *first=parse_decimal(prefix);*second=parse_decimal(text+length+1U);
 return true;
}
#ifndef SOSOS_WINDOW_MANAGER_IMAGE
bool parse_decimal_triplet(const char* text,uint64_t* first,uint64_t* second,
                           uint64_t* third) noexcept {
 if(text==nullptr||first==nullptr||second==nullptr||third==nullptr)return false;
 char pair_text[48U]{};uint32_t length=0U;
 while(text[length]!='\0'&&text[length]!=':'&&length+1U<sizeof(pair_text)){
  pair_text[length]=text[length];++length;
 }
 if(text[length]!=':'||length==0U)return false;
 pair_text[length]='\0';*first=parse_decimal(pair_text);
 return parse_decimal_pair(text+length+1U,second,third);
}
#endif
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
struct RecoveryFileContext {
 sosos::user::FileClient* files;
 uint32_t filesystem_pid;
 char path[24U];
};
constexpr uint64_t kRecoveryMappingBase=64ULL*1024ULL*1024ULL*1024ULL+960ULL*1024ULL*1024ULL;
bool select_recovery_application(void* raw,uint32_t application_id) noexcept {
 if(raw==nullptr||application_id==0U)return false;
 auto& context=*static_cast<RecoveryFileContext*>(raw);
 const char* path=application_id==1U?"/WM1.JRN":
                  application_id==2U?"/WM2.JRN":
                  application_id==3U?"/WM3.JRN":
                  application_id==4U?"/WM4.JRN":nullptr;
 if(path==nullptr)return false;
 uint32_t i=0U;for(;path[i]!='\0'&&i+1U<sizeof(context.path);++i)context.path[i]=path[i];
 if(path[i]!='\0')return false;
 context.path[i]='\0';for(++i;i<sizeof(context.path);++i)context.path[i]='\0';
 return true;
}
bool read_recovery_image(void* raw,uint8_t* output,uint32_t capacity,uint32_t* length) noexcept {
 if(raw==nullptr||output==nullptr||length==nullptr)return false;
 auto& context=*static_cast<RecoveryFileContext*>(raw);
 if(context.files==nullptr||context.path[0]=='\0')return false;
 sosos::service::filesystem::InfoPayload info{};
 if(!context.files->stat(context.path,&info)||info.size==0U||info.size>capacity)return false;
 constexpr uint32_t kRecoveryReadAccess=1U;
 uint32_t handle=0U;if(!context.files->open(context.path,kRecoveryReadAccess,&handle))return false;
 uint32_t offset=0U;bool ok=true;
 while(offset<info.size){
  uint32_t amount=info.size-offset;if(amount>24U)amount=24U;uint32_t count=0U;
  if(!context.files->read(handle,offset,output+offset,amount,&count)||count!=amount){ok=false;break;}
  offset+=count;
 }
 const bool closed=context.files->close(handle);
 if(!ok||!closed)return false;
 *length=info.size;return true;
}
bool write_recovery_image(void* raw,const uint8_t* input,uint32_t length) noexcept {
 if(raw==nullptr||input==nullptr||length==0U||length>sosos::wm::RecoveryJournal::kImageCapacity)
  return false;
 auto& context=*static_cast<RecoveryFileContext*>(raw);
 if(context.files==nullptr||context.path[0]=='\0'||context.filesystem_pid<=1U)return false;
 const auto object=sosos::user::shared_create(1U);
 if(!object.ok()||object.value==0)return false;
 const uint64_t handle=static_cast<uint64_t>(object.value);
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
 if(!sosos::user::shared_map(handle,0U,kRecoveryMappingBase,permissions).ok()){
  (void)sosos::user::shared_revoke(handle);return false;
 }
 auto* destination=reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(kRecoveryMappingBase));
 for(uint32_t i=0U;i<length;++i)destination[i]=input[i];
 const bool replaced=context.files->replace_shared(context.path,length,handle,context.filesystem_pid);
 const bool revoked=sosos::user::shared_revoke(handle).ok();
 return replaced&&revoked;
}
#endif
void diagnostic(const char* text) noexcept {
 uint32_t length=0U;while(text[length]!='\0')++length;(void)sosos::user::console_write(text,length);
}
int64_t desktop_failure(const char* stage,int64_t code) noexcept {
 diagnostic("SOSOS: FAIL: desktop-client stage: ");
 diagnostic(stage);
 diagnostic("\n");
 return code;
}
bool receive_display_reply(uint64_t endpoint,uint32_t request_id,sosos::desktop::DisplayReply* output) noexcept {
 for(uint32_t attempt=0U;attempt<100000U;++attempt){
  sosos::desktop::DisplayReply reply{};
  const auto received=sosos::user::ipc_receive_timed(endpoint,&reply,static_cast<uint32_t>(sizeof(reply)),0U);
  if(received.ok()&&received.value==static_cast<int64_t>(sizeof(reply))&&
     reply.header.service==static_cast<uint16_t>(sosos::service::Service::Display)&&
     reply.header.request_id==request_id){*output=reply;return true;}
  (void)sosos::user::yield();
 }
 return false;
}
bool receive_input_reply(uint64_t endpoint,uint32_t request_id,sosos::desktop::InputReply* output) noexcept {
 for(uint32_t attempt=0U;attempt<100000U;++attempt){
  sosos::desktop::InputReply reply{};
  const auto received=sosos::user::ipc_receive_timed(endpoint,&reply,static_cast<uint32_t>(sizeof(reply)),0U);
  if(received.ok()&&received.value==static_cast<int64_t>(sizeof(reply))&&
     reply.header.service==static_cast<uint16_t>(sosos::service::Service::Input)&&
     reply.header.request_id==request_id){*output=reply;return true;}
  (void)sosos::user::yield();
 }
 return false;
}
#ifndef SOSOS_WINDOW_MANAGER_IMAGE
bool receive_wm_control_reply(uint64_t endpoint,uint32_t wm_pid,
                              uint32_t request_id,uint16_t operation,
                              sosos::wm::ControlReply* output) noexcept {
 if(output==nullptr)return false;
 for(uint32_t attempt=0U;attempt<50U;++attempt){
  sosos::wm::ControlReply reply{};uint32_t sender=0U;
  const auto received=sosos::user::ipc_receive_from(endpoint,&reply,
      static_cast<uint32_t>(sizeof(reply)),&sender,100U);
  if(!received.ok()||received.value!=static_cast<int64_t>(sizeof(reply))||
     sender!=wm_pid)continue;
  if(reply.control.message.version!=sosos::service::kProtocolVersion||
     reply.control.message.service!=sosos::wm::kWindowManagerServiceId||
     reply.control.message.payload_bytes!=sizeof(reply)-sizeof(sosos::service::MessageHeader)||
     reply.control.message.operation!=operation||
     reply.control.message.request_id!=request_id)continue;
  *output=reply;return true;
 }
 return false;
}
bool send_wm_request(uint64_t endpoint,const void* request,uint32_t bytes) noexcept {
 return sosos::user::ipc_send_timed(endpoint,request,bytes,1000U).ok();
}
bool load_editor_file(sosos::user::FileClient& files,char* output,
                       uint32_t capacity) noexcept {
 if(output==nullptr||capacity<2U)return false;
 sosos::service::filesystem::InfoPayload info{};
 if(!files.stat("/NOTES.TXT",&info)||info.type!=2U)return false;
 if(info.size>=capacity)return false;
 const uint32_t amount=info.size;
 uint32_t handle=0U;
 if(!files.open("/NOTES.TXT",1U,&handle))return false;
 bool loaded=true;
 for(uint32_t offset=0U;offset<amount;){
  uint32_t count=amount-offset;
  if(count>sosos::service::filesystem::kReadChunkBytes)
   count=sosos::service::filesystem::kReadChunkBytes;
  uint32_t read=0U;
  if(!files.read(handle,offset,reinterpret_cast<uint8_t*>(output+offset),count,&read)||
     read!=count){loaded=false;break;}
  offset+=read;
 }
 const bool closed=files.close(handle);
 if(!loaded||!closed)return false;
 output[amount]='\0';
 return true;
}
bool revoke_shared_retry(uint64_t handle) noexcept {
 for(uint32_t attempt=0U;attempt<64U;++attempt){
  if(sosos::user::shared_revoke(handle).ok())return true;
  (void)sosos::user::yield();
 }
 return false;
}
bool save_editor_file(sosos::user::FileClient& files,const char* text,
                       uint32_t filesystem_pid) noexcept {
 if(text==nullptr||filesystem_pid<=1U)return false;
 uint32_t length=0U;
 while(length<8192U&&text[length]!='\0')++length;
 if(length==0U||length>=8192U)return false;
 diagnostic("SOSOS: DEBUG: Text Editor save preparing shared buffer\n");
 const uint32_t pages=(length+4095U)/4096U;
 const auto object=sosos::user::shared_create(pages);
 if(!object.ok()||object.value==0){diagnostic("SOSOS: DEBUG: Text Editor shared_create failed\n");return false;}
 const uint64_t handle=static_cast<uint64_t>(object.value);
 constexpr uint64_t save_base=64ULL*1024ULL*1024ULL*1024ULL+768ULL*1024ULL*1024ULL;
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|
                                 sosos::vmm::kNoExecute;
 if(!sosos::user::shared_map(handle,0U,save_base,permissions).ok()){
  diagnostic("SOSOS: DEBUG: Text Editor shared_map failed\n");
  (void)sosos::user::shared_revoke(handle);return false;
 }
 diagnostic("SOSOS: DEBUG: Text Editor shared buffer mapped\n");
 auto* destination=reinterpret_cast<volatile uint8_t*>(static_cast<uintptr_t>(save_base));
 for(uint32_t i=0U;i<length;++i)destination[i]=static_cast<uint8_t>(text[i]);
 diagnostic("SOSOS: DEBUG: Text Editor calling FileSystem ReplaceShared\n");
 const bool saved=files.replace_shared("/NOTES.TXT",length,handle,filesystem_pid);
 diagnostic(saved?"SOSOS: DEBUG: Text Editor ReplaceShared returned success\n":
                 "SOSOS: DEBUG: Text Editor ReplaceShared returned failure\n");
 const bool revoked=revoke_shared_retry(handle);
 diagnostic(revoked?"SOSOS: DEBUG: Text Editor shared buffer revoked\n":
                   "SOSOS: DEBUG: Text Editor shared buffer revoke failed\n");
 return saved&&revoked;
 }
void append_task_process(char* output,uint32_t capacity,uint32_t* used,
                         const char* label,uint32_t pid) noexcept {
 if(output==nullptr||used==nullptr||capacity==0U||*used>=capacity)return;
 for(uint32_t i=0U;label[i]!='\0'&&*used+1U<capacity;++i)output[(*used)++]=label[i];
 if(*used+1U<capacity)output[(*used)++]=':';
 char digits[10U];uint32_t count=0U,value=pid;
 do{digits[count++]=static_cast<char>('0'+(value%10U));value/=10U;}while(value!=0U&&count<sizeof(digits));
 while(count!=0U&&*used+1U<capacity)output[(*used)++]=digits[--count];
 const auto alive=sosos::user::process_alive(pid);
 const char* state=alive.ok()&&alive.value==1?" +":" -";
 for(uint32_t i=0U;state[i]!='\0'&&*used+1U<capacity;++i)output[(*used)++]=state[i];
 if(*used+1U<capacity)output[(*used)++]=' ';
 output[*used]='\0';
}
bool render_independent_app(sosos::render::Surface& surface,const char* mode,
                            const char* editor_text,const char* files_text,
                            const char* task_text,const char* editor_status,
                            bool light_theme) noexcept {
 const uint32_t background=light_theme?0xFFF1F4F8U:0xFF151D2CU;
 const uint32_t title_bar=light_theme?0xFFDCE5F0U:0xFF263752U;
 const uint32_t accent=light_theme?0xFF4269B5U:0xFF7196F8U;
 if(!sosos::render::fill_rect(surface,{0,0,surface.width,surface.height},background)||
    !sosos::render::fill_rect(surface,{0,0,surface.width,42U},title_bar)||
    !sosos::render::fill_rect(surface,{0,42U,surface.width,2U},accent)||
    !sosos::render::draw_text(surface,18,14,"SOSOS APPLICATION",0xFFFFFFFFU,2U)||
    !sosos::render::draw_text(surface,18,62,mode,0xFF9DB8FFU,2U))return false;
 if(equal_text(mode,"FILE MANAGER")){
  return sosos::render::draw_text(surface,24,108,"LOCATION: /",0xFFFFFFFFU)&&
   sosos::render::draw_text(surface,24,140,files_text,0xFFD8E1F2U)&&
   sosos::render::draw_text(surface,24,236,"F1 REFRESH   Q CLOSE",0xFF9AAAC4U);
 }
 if(equal_text(mode,"SETTINGS")){
  return sosos::render::draw_text(surface,24,108,"DISPLAY       800 x 600",0xFFD8E1F2U)&&
   sosos::render::draw_text(surface,24,142,light_theme?"THEME         LIGHT":"THEME         DARK",0xFFD8E1F2U)&&
   sosos::render::draw_text(surface,24,176,"INPUT         KEYBOARD + MOUSE",0xFFD8E1F2U)&&
   sosos::render::draw_text(surface,24,210,"LANGUAGE      ENGLISH",0xFFD8E1F2U)&&
   sosos::render::draw_text(surface,24,242,"PRESS T TO TOGGLE THEME",0xFF9AAAC4U)&&
   sosos::render::draw_text(surface,24,270,"Q CLOSE",0xFF9AAAC4U);
 }
 if(equal_text(mode,"TASK MANAGER")){
  return sosos::render::draw_text(surface,24,108,"PROCESS : PID + LIVE STATUS",0xFFFFFFFFU)&&
   sosos::render::draw_text(surface,24,142,task_text,0xFFD8E1F2U)&&
   sosos::render::draw_text(surface,24,210,"+ RUNNING   - EXITED / UNKNOWN",0xFF9AAAC4U)&&
   sosos::render::draw_text(surface,24,244,"Q CLOSE",0xFF9AAAC4U);
 }
 if(equal_text(mode,"TEXT EDITOR")){
  return sosos::render::draw_text(surface,24,108,"UNTITLED.TXT",0xFFFFFFFFU)&&
   sosos::render::draw_text(surface,24,146,editor_text,0xFFD8E1F2U)&&
   sosos::render::draw_text(surface,24,220,editor_status,0xFF9AAAC4U)&&
   sosos::render::draw_text(surface,24,250,"Q CLOSE",0xFF9AAAC4U);
 }
 return false;
}
int64_t independent_desktop_app(uint64_t argc,const char* const* argv) noexcept {
 if(argc!=8U||argv==nullptr||!equal_text(argv[0],"desktop-app"))
  return desktop_failure("independent app arguments",60);
 const char* mode=argv[1];
 const uint32_t wm_pid=static_cast<uint32_t>(parse_decimal(argv[2]));
 const uint64_t client_requests=parse_decimal(argv[3]);
 const uint64_t session_id=parse_decimal(argv[4]);
 const uint32_t session_generation=static_cast<uint32_t>(parse_decimal(argv[5]));
 uint64_t fs_requests=0U,fs_responses=0U,fs_pid_value=0U;
 uint64_t files_pid_value=0U,settings_pid_value=0U;
 if(!parse_decimal_triplet(argv[6],&fs_requests,&fs_responses,&fs_pid_value)||
    !parse_decimal_pair(argv[7],&files_pid_value,&settings_pid_value)||
    fs_pid_value>UINT32_MAX||files_pid_value>UINT32_MAX||
    settings_pid_value>UINT32_MAX)
  return desktop_failure("invalid filesystem / task-manager startup capabilities",61);
 const uint32_t fs_pid=static_cast<uint32_t>(fs_pid_value);
 const uint32_t files_pid=static_cast<uint32_t>(files_pid_value);
 const uint32_t settings_pid=static_cast<uint32_t>(settings_pid_value);
 if(wm_pid<=1U||client_requests==0U||session_id==0U||session_generation==0U)
  return desktop_failure("independent app startup capabilities",61);
 const auto endpoint_result=sosos::user::endpoint_create();
 if(!endpoint_result.ok()||endpoint_result.value==0)return 63;
 const uint64_t endpoint=static_cast<uint64_t>(endpoint_result.value);
 if(!sosos::user::ipc_transfer(endpoint,wm_pid,1U).ok())return 64;
 uint32_t request_id=1U;
 sosos::wm::ClientHello hello{};
 hello.control.message={sosos::service::kProtocolVersion,
  sosos::wm::kWindowManagerServiceId,
  static_cast<uint16_t>(sosos::wm::DispatcherOperation::RegisterClient),
  request_id++,static_cast<uint32_t>(sizeof(hello)-sizeof(sosos::service::MessageHeader)),0};
 hello.control.session_id=session_id;hello.control.session_generation=session_generation;
 hello.application_id=equal_text(mode,"files")?1U:equal_text(mode,"settings")?2U:
                     equal_text(mode,"tasks")?3U:4U;
 hello.response_endpoint=endpoint;hello.event_endpoint=endpoint;
 diagnostic("SOSOS: DEBUG: Desktop app sending WM RegisterClient\\n");
 if(!send_wm_request(client_requests,&hello,static_cast<uint32_t>(sizeof(hello))))
  return desktop_failure("register independent WM client",65);
 sosos::wm::ControlReply reply{};
 if(!receive_wm_control_reply(endpoint,wm_pid,1U,
      static_cast<uint16_t>(sosos::wm::DispatcherOperation::RegisterClient),&reply))
  return desktop_failure("WM client registration acknowledgement",66);
 if(reply.control.message.status!=0)
  return desktop_failure("WM rejected independent client registration",reply.control.message.status);
 diagnostic("SOSOS: DEBUG: Desktop app received RegisterClient reply\\n");
 uint32_t x=70U,y=90U,width=440U,height=310U;
 const char* title="SOSOS App";
 if(equal_text(mode,"files")){x=40U;y=72U;width=440U;height=340U;title="File Manager";}
 else if(equal_text(mode,"settings")){x=660U;y=70U;width=140U;height=310U;title="Settings";}
 else if(equal_text(mode,"tasks")){x=350U;y=150U;width=440U;height=300U;title="Task Manager";}
 else if(equal_text(mode,"editor")){x=100U;y=180U;width=480U;height=320U;title="Text Editor";}
 else return 67;
 sosos::wm::CreateWindowRequest create{};
 create.control.message={sosos::service::kProtocolVersion,
  sosos::wm::kWindowManagerServiceId,
  static_cast<uint16_t>(sosos::wm::DispatcherOperation::Create),
  request_id,static_cast<uint32_t>(sizeof(create)-sizeof(sosos::service::MessageHeader)),0};
 create.control.session_id=session_id;create.control.session_generation=session_generation;
 create.bounds={static_cast<int32_t>(x),static_cast<int32_t>(y),width,height};
 create.min_width=120U;create.min_height=80U;
 create.window_flags=sosos::wm::Movable|sosos::wm::Closable;
 diagnostic("SOSOS: DEBUG: Desktop app sending WM Create\\n");
 if(!send_wm_request(client_requests,&create,static_cast<uint32_t>(sizeof(create)))||
    !receive_wm_control_reply(endpoint,wm_pid,request_id,
      static_cast<uint16_t>(sosos::wm::DispatcherOperation::Create),&reply))
  return desktop_failure("create independent WM window",68);
 if(reply.control.message.status!=0)
  return desktop_failure("WM rejected independent window creation",reply.control.message.status);
 diagnostic("SOSOS: DEBUG: Desktop app received Create reply\\n");
 ++request_id;
 if(!sosos::wm::valid_handle(reply.window)||reply.surface_id==0U||
    reply.shared_handle==0U||reply.client_mapping_base==0U)return 69;
 const sosos::wm::Handle window_handle=reply.window;
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
 const uint64_t pixels=static_cast<uint64_t>(width)*height;
 const uint32_t pages=static_cast<uint32_t>((pixels*4ULL+4095ULL)/4096ULL);
 diagnostic("SOSOS: DEBUG: Desktop app validating WM shared surface\\n");
 sosos::user_abi::SharedInfo shared_info{};
 if(!sosos::user::shared_info(reply.shared_handle,&shared_info).ok()||
    shared_info.owner_pid!=wm_pid||shared_info.page_count!=pages||
    shared_info.mapping_base!=0U)return 70;
 if(!sosos::user::shared_map(reply.shared_handle,0U,
      reply.client_mapping_base,permissions).ok()||
    !sosos::user::shared_info(reply.shared_handle,&shared_info).ok()||
    shared_info.owner_pid!=wm_pid||shared_info.page_count!=pages||
    shared_info.mapping_base!=reply.client_mapping_base)return 70;
 diagnostic("SOSOS: DEBUG: Desktop app mapped WM shared surface\\n");
 auto* pixels_ptr=reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(reply.client_mapping_base));
 sosos::render::Surface surface{pixels_ptr,static_cast<uint64_t>(pages)*1024ULL,
  width,height,width};
 sosos::wm::TitleRequest title_request{};
 title_request.control.message={sosos::service::kProtocolVersion,
  sosos::wm::kWindowManagerServiceId,
  static_cast<uint16_t>(sosos::wm::DispatcherOperation::SetTitle),
  request_id,static_cast<uint32_t>(sizeof(title_request)-sizeof(sosos::service::MessageHeader)),0};
 title_request.control.session_id=session_id;title_request.control.session_generation=session_generation;
 title_request.window=reply.window;
 for(uint32_t i=0U;i<sizeof(title_request.title);++i)title_request.title[i]='\0';
 for(uint32_t i=0U;title[i]!='\0'&&i<sizeof(title_request.title)-1U;++i)
  title_request.title[i]=title[i];
 diagnostic("SOSOS: DEBUG: Desktop app sending WM SetTitle\\n");
 if(!send_wm_request(client_requests,&title_request,static_cast<uint32_t>(sizeof(title_request)))||
    !receive_wm_control_reply(endpoint,wm_pid,request_id,
      static_cast<uint16_t>(sosos::wm::DispatcherOperation::SetTitle),&reply))
  return desktop_failure("set independent WM window title",71);
 if(reply.control.message.status!=0)
  return desktop_failure("WM rejected independent window title",reply.control.message.status);
 diagnostic("SOSOS: DEBUG: Desktop app received SetTitle reply\\n");
 ++request_id;
 char editor_text[8192U]="Start typing...";
 char files_text[64U]="Filesystem access unavailable";
 char task_text[64U]="";
 char editor_status[64U]="TYPE TO EDIT; PRESS S TO SAVE";
 bool light_theme=false;
 uint64_t app_fs_responses=0U;
 if(equal_text(mode,"files")||equal_text(mode,"editor")){
  if(fs_requests==0U||fs_pid<=1U)return desktop_failure("FileSystem IPC capabilities",72);
  const auto fs_response_result=sosos::user::endpoint_create();
  if(!fs_response_result.ok()||fs_response_result.value==0)
   return desktop_failure("private FileSystem response endpoint",72);
  app_fs_responses=static_cast<uint64_t>(fs_response_result.value);
  if(!sosos::user::ipc_transfer(app_fs_responses,fs_pid,1U).ok())
   return desktop_failure("grant private FileSystem response endpoint",72);
 }
 sosos::user::FileClient file_client(fs_requests,app_fs_responses);
 if(equal_text(mode,"editor")&&fs_requests!=0U&&app_fs_responses!=0U&&
    load_editor_file(file_client,editor_text,sizeof(editor_text))){
  constexpr char restored[]="RESTORED: /NOTES.TXT";
  for(uint32_t i=0U;i<sizeof(restored);++i)editor_status[i]=restored[i];
  diagnostic("SOSOS: PASS: Text Editor restored saved document from FileSystem\n");
 }
 uint32_t task_used=0U;
 if(equal_text(mode,"tasks")){
  append_task_process(task_text,sizeof(task_text),&task_used,"WM",wm_pid);
  append_task_process(task_text,sizeof(task_text),&task_used,"FS",fs_pid);
  append_task_process(task_text,sizeof(task_text),&task_used,"FM",files_pid);
  append_task_process(task_text,sizeof(task_text),&task_used,"SET",settings_pid);
 }
 if(equal_text(mode,"files")&&fs_requests!=0U&&fs_responses!=0U&&fs_pid>1U){
  uint32_t used=0U;
  for(uint32_t index=0U;index<4U;++index){
   sosos::service::filesystem::InfoPayload entry{};
   if(!file_client.list("/",index,&entry))break;
   for(uint32_t j=0U;j<sizeof(entry.name)&&entry.name[j]!='\0'&&
       used+2U<sizeof(files_text);++j)files_text[used++]=entry.name[j];
   if(used+2U<sizeof(files_text)){files_text[used++]=' ';files_text[used++]=' ';}
  }
  if(used==0U){
   constexpr char empty[]="(directory empty or unavailable)";
   for(uint32_t i=0U;i<sizeof(empty);++i)files_text[i]=empty[i];
  }else files_text[used]='\0';
 }
 const char* app_mode=equal_text(mode,"files")?"FILE MANAGER":
      equal_text(mode,"settings")?"SETTINGS":
      equal_text(mode,"tasks")?"TASK MANAGER":"TEXT EDITOR";
 diagnostic("SOSOS: DEBUG: Desktop app beginning initial render\\n");
 if(!render_independent_app(surface,app_mode,editor_text,files_text,task_text,editor_status,light_theme)){
  diagnostic("SOSOS: DEBUG: Desktop app initial render failed\\n");return 72;
 }
 diagnostic("SOSOS: DEBUG: Desktop app initial render completed\\n");
 auto damage=[&]() noexcept -> bool {
  sosos::wm::WindowRequest request{};
  request.control.message={sosos::service::kProtocolVersion,
   sosos::wm::kWindowManagerServiceId,
   static_cast<uint16_t>(sosos::wm::DispatcherOperation::Damage),
   request_id++,static_cast<uint32_t>(sizeof(request)-sizeof(sosos::service::MessageHeader)),0};
  request.control.session_id=session_id;request.control.session_generation=session_generation;
  request.window=window_handle;
  sosos::wm::ControlReply result{};
  return send_wm_request(client_requests,&request,static_cast<uint32_t>(sizeof(request)))&&
   receive_wm_control_reply(endpoint,wm_pid,request.control.message.request_id,
    static_cast<uint16_t>(sosos::wm::DispatcherOperation::Damage),&result);
 };
 if(!damage())return 73;
 if(equal_text(mode,"files"))
  diagnostic("SOSOS: PASS: independent File Manager Ring 3 window ready\n");
 else if(equal_text(mode,"settings"))
  diagnostic("SOSOS: PASS: independent Settings Ring 3 window ready\n");
 else if(equal_text(mode,"tasks"))
  diagnostic("SOSOS: PASS: independent Task Manager Ring 3 window ready\n");
 else if(equal_text(mode,"editor"))
  diagnostic("SOSOS: PASS: independent Text Editor Ring 3 window ready\n");
 bool running=true;
 while(running){
  sosos::wm::ClientEvent event{};uint32_t sender=0U;
  const auto received=sosos::user::ipc_receive_from(endpoint,&event,
      static_cast<uint32_t>(sizeof(event)),&sender,100U);
  if(!received.ok()||received.value!=static_cast<int64_t>(sizeof(event))||
     sender!=wm_pid){(void)sosos::user::yield();continue;}
  if(event.window.slot!=window_handle.slot||
     event.window.generation!=window_handle.generation)continue;
  if(event.kind==sosos::wm::ClientEventKind::CloseRequest){
   sosos::wm::StateRequest close{};
   close.control.message={sosos::service::kProtocolVersion,
    sosos::wm::kWindowManagerServiceId,
    static_cast<uint16_t>(sosos::wm::DispatcherOperation::CloseReply),
    request_id++,static_cast<uint32_t>(sizeof(close)-sizeof(sosos::service::MessageHeader)),0};
   close.control.session_id=session_id;close.control.session_generation=session_generation;
   close.window=window_handle;close.value=1U;
   (void)send_wm_request(client_requests,&close,static_cast<uint32_t>(sizeof(close)));
   running=false;continue;
  }
  if(event.kind!=sosos::wm::ClientEventKind::Input||
     !sosos::input::valid(event.input)||event.input.type!=sosos::input::EventType::Key)continue;
  const uint8_t key=event.input.ascii;
  if(equal_text(mode,"editor")&&key=='x')
   diagnostic("SOSOS: DEBUG: Text Editor received x key\\n");
  if(equal_text(mode,"editor")&&key=='s')
   diagnostic("SOSOS: DEBUG: Text Editor received s key\\n");
  if(equal_text(mode,"editor")&&key=='!'){
   diagnostic("SOSOS: TEST: Text Editor abnormal-exit injection\n");
   return 99;
  }
  if(key=='q'||key=='Q'){
   diagnostic("SOSOS: DEBUG: independent app received close key\\n");
   sosos::wm::WindowRequest destroy{};
   destroy.control.message={sosos::service::kProtocolVersion,
    sosos::wm::kWindowManagerServiceId,
    static_cast<uint16_t>(sosos::wm::DispatcherOperation::Destroy),
    request_id++,static_cast<uint32_t>(sizeof(destroy)-sizeof(sosos::service::MessageHeader)),0};
   destroy.control.session_id=session_id;destroy.control.session_generation=session_generation;
   destroy.window=window_handle;
   if(send_wm_request(client_requests,&destroy,static_cast<uint32_t>(sizeof(destroy)))){
    // Do not block the client on compositor teardown. If the WM cannot
    // process this request, its authenticated process-exit reaper owns the
    // same cleanup path and retries failed surface detach operations.
    running=false;
    diagnostic("SOSOS: DEBUG: app close queued; WM process-exit cleanup is authoritative\\n");
   }else{
    diagnostic("SOSOS: WARN: WM destroy request send failed\\n");
   }
  }else if(equal_text(mode,"settings")&&(key=='t'||key=='T')){
    diagnostic("SOSOS: DEBUG: Settings received t key\n");
   light_theme=!light_theme;
   if(render_independent_app(surface,"SETTINGS",editor_text,files_text,task_text,
       editor_status,light_theme)){
    (void)damage();
    diagnostic("SOSOS: PASS: Settings theme change rendered in its independent window\n");
   }
  }else if(equal_text(mode,"editor")&&(key=='s'||key=='S')){
   const bool saved=fs_requests!=0U&&app_fs_responses!=0U&&
      save_editor_file(file_client,editor_text,fs_pid);
   constexpr char success[]="SAVED: /NOTES.TXT";
   constexpr char failure[]="SAVE FAILED";
   const char* status=saved?success:failure;
   uint32_t i=0U;for(;i<sizeof(editor_status)&&status[i]!='\0';++i)editor_status[i]=status[i];
   editor_status[i]='\0';
   if(render_independent_app(surface,"TEXT EDITOR",editor_text,files_text,task_text,editor_status,light_theme)){
    (void)damage();
    diagnostic(saved?"SOSOS: PASS: Text Editor saved its document through FileSystem IPC\n":
                      "SOSOS: WARN: Text Editor save failed\n");
   }
  }else if(equal_text(mode,"editor")&&key>=32U&&key<=126U){
   uint32_t length=0U;while(length+1U<sizeof(editor_text)&&editor_text[length]!='\0')++length;
   if(length+1U<sizeof(editor_text)){editor_text[length]=static_cast<char>(key);editor_text[length+1U]='\0';}
   if(render_independent_app(surface,"TEXT EDITOR",editor_text,files_text,task_text,editor_status,light_theme)){
    if(!damage())diagnostic("SOSOS: WARN: Text Editor surface damage failed after input\n");
    else diagnostic("SOSOS: DEBUG: Text Editor input rendered and damage acknowledged\n");
   }
  }
  (void)sosos::user::yield();
 }
 sosos::wm::ControlHeader unregister{};
 unregister.message={sosos::service::kProtocolVersion,
  sosos::wm::kWindowManagerServiceId,
  static_cast<uint16_t>(sosos::wm::DispatcherOperation::UnregisterClient),
  request_id++,static_cast<uint32_t>(sizeof(unregister)-sizeof(sosos::service::MessageHeader)),0};
 unregister.session_id=session_id;unregister.session_generation=session_generation;
 (void)send_wm_request(client_requests,&unregister,static_cast<uint32_t>(sizeof(unregister)));
 if(equal_text(mode,"files"))
  diagnostic("SOSOS: PASS: independent File Manager closed cleanly\n");
 else if(equal_text(mode,"settings"))
  diagnostic("SOSOS: PASS: independent Settings closed cleanly\n");
 else if(equal_text(mode,"tasks"))
  diagnostic("SOSOS: PASS: independent Task Manager closed cleanly\n");
 else if(equal_text(mode,"editor"))
  diagnostic("SOSOS: PASS: independent Text Editor closed cleanly\n");
 return 0;
}

#endif
int64_t desktop_client(uint64_t argc,const char* const* argv) noexcept {
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
 if(argc!=10U)return desktop_failure("Window Manager argument count",10);
#else
 if(argc<8U)return desktop_failure("argument count",10);
#endif
 const uint32_t display_pid=static_cast<uint32_t>(parse_decimal(argv[1]));
 const uint32_t input_pid=static_cast<uint32_t>(parse_decimal(argv[2]));
 const uint64_t display_requests=parse_decimal(argv[3]),input_control=parse_decimal(argv[4]),manager=parse_decimal(argv[5]);
 const uint64_t login_endpoint=parse_decimal(argv[6]);
 uint64_t init_pid_value=0U;
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
 uint64_t client_requests=0U;
 if(!parse_decimal_pair(argv[7],&init_pid_value,&client_requests)||
    client_requests==0U)
  return desktop_failure("invalid Init PID / WM client endpoint pair",11);
 const uint64_t filesystem_pid_value=parse_decimal(argv[8]);
 const uint64_t filesystem_requests=parse_decimal(argv[9]);
 if(filesystem_pid_value<=1U||filesystem_pid_value>UINT32_MAX||filesystem_requests==0U)
  return desktop_failure("invalid Window Manager FileSystem capabilities",11);
 const uint32_t filesystem_pid=static_cast<uint32_t>(filesystem_pid_value);
#else
 init_pid_value=parse_decimal(argv[7]);
#endif
 if(display_pid==0U||input_pid==0U||display_requests==0U||input_control==0U||manager==0U||login_endpoint==0U||init_pid_value==0U||init_pid_value>UINT32_MAX)return desktop_failure("invalid startup arguments",11);
 const uint32_t init_pid=static_cast<uint32_t>(init_pid_value);
 const auto self=sosos::user::process_self_id();
 if(!self.ok()||self.value<=0||self.value>UINT32_MAX)return desktop_failure("process self-ID",12);
 const uint32_t client_id=static_cast<uint32_t>(self.value);
 const auto display_delegation=sosos::user::ipc_transfer(display_requests,init_pid,1U);
 const auto input_delegation=sosos::user::ipc_transfer(input_control,init_pid,1U);
 if(display_delegation.value!=-2||input_delegation.value!=-2)
  return desktop_failure("WM endpoint capabilities were unexpectedly delegable",13);
 diagnostic("SOSOS: PASS: Window Manager Display/Input capabilities are non-delegable\n");
 const sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::WindowManager),
  static_cast<uint16_t>(sosos::service::Operation::Hello),0xD35U,0U,0};
 if(!sosos::user::ipc_send(manager,&hello,static_cast<uint32_t>(sizeof(hello))).ok())
  return desktop_failure("send Init Window Manager Hello",24);
 constexpr uint32_t width=520U,height=320U,stride=520U;
 constexpr int32_t x=140,y=110;
 constexpr uint64_t local_base=64ULL*1024ULL*1024ULL*1024ULL+96ULL*1024ULL*1024ULL;
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
 const auto response=sosos::user::endpoint_create();
 if(!response.ok())return desktop_failure("response endpoint creation",13);
 const uint64_t response_endpoint=static_cast<uint64_t>(response.value);
 const uint64_t event_endpoint=response_endpoint;
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
 const auto display_response_result=sosos::user::endpoint_create();
 if(!display_response_result.ok()||display_response_result.value==0)
  return desktop_failure("Display response endpoint creation",13);
 const uint64_t display_response_endpoint=static_cast<uint64_t>(display_response_result.value);
 sosos::wm::IpcBackend surface_backend;
 if(!surface_backend.initialize(client_id,display_pid,display_requests,
      display_response_endpoint))
  return desktop_failure("initialize WM Display backend",14);
#endif
 if(!sosos::user::ipc_transfer(response_endpoint,display_pid,1U).ok())return desktop_failure("response endpoint grant to Display",14);
 if(!sosos::user::ipc_transfer(response_endpoint,input_pid,1U).ok())return desktop_failure("response endpoint grant to Input",14);
 sosos::desktop::DisplayReserve reserve{
  {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Display),
   static_cast<uint16_t>(sosos::desktop::DisplayOperation::Reserve),1U,
   static_cast<uint32_t>(sizeof(sosos::desktop::DisplayReserve)-sizeof(sosos::service::MessageHeader)),0},
  response_endpoint,width,height,stride,x,y,20U};
 if(!sosos::user::ipc_send(display_requests,&reserve,static_cast<uint32_t>(sizeof(reserve))).ok())return desktop_failure("send Display Reserve",15);
 sosos::desktop::DisplayReply reserve_reply{};
 if(!receive_display_reply(response_endpoint,1U,&reserve_reply)||reserve_reply.status!=0||
    reserve_reply.slot>=sosos::desktop::kMaxClients||reserve_reply.mapping_base==0U)return desktop_failure("Display Reserve reply/validation",16);
 const uint32_t pages=static_cast<uint32_t>((static_cast<uint64_t>(stride)*height*4U+4095U)/4096U);
 const auto object=sosos::user::shared_create(pages);
 if(!object.ok()||object.value==0)return desktop_failure("shared surface allocation",17);
 const uint64_t shared_handle=static_cast<uint64_t>(object.value);
 if(!sosos::user::shared_map(shared_handle,0U,local_base,permissions).ok()){
  (void)sosos::user::shared_revoke(shared_handle);return 18;
 }
 if(sosos::user::shared_map(shared_handle,display_pid,reserve_reply.mapping_base,permissions).value!=-2||
    !sosos::user::shared_grant(shared_handle,display_pid).ok()){
  (void)sosos::user::shared_revoke(shared_handle);return 18;
 }
 auto* pixel=reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(local_base));
 sosos::render::Surface surface{pixel,static_cast<uint64_t>(pages)*1024ULL,width,height,stride};
 char username[32U]{},active_username[32U]{};
 uint8_t password[128U]{};
 uint32_t username_length=0U,password_length=0U,login_request_id=10U;
 bool password_focus=false,login_pending=false,login_success=false,create_mode=false;
 bool session_locked=false,session_pending=false,pending_lock=false,pending_logout=false;
 bool keyboard_event_logged=false;
 uint64_t pending_secret_handle=0U;
 const char* login_status="ENTER YOUR CREDENTIALS";
 sosos::desktop_env::ThemeState desktop_theme;
 sosos::desktop_env::DesktopState desktop_state;
 sosos::desktop_env::AppCatalog desktop_apps;
 sosos::desktop_env::WidgetLayout desktop_widgets;
 sosos::desktop_env::NotificationCenter desktop_notifications;
 sosos::desktop_env::QuickSettings desktop_quick_settings;
 sosos::desktop_env::ShellViewState shell_view{1U,0U,0U,0U,{0U,0U,0U}};
 uint32_t desktop_workspace_id=0U;
 bool desktop_state_ready=desktop_state.initialize()&&
  desktop_state.create_workspace("Development",&desktop_workspace_id)&&
  desktop_state.create_workspace("Research",&desktop_workspace_id)&&
  desktop_apps.add(1U,"Terminal")&&desktop_apps.add(2U,"File Manager")&&
  desktop_apps.add(3U,"Settings")&&desktop_apps.add(4U,"Task Manager")&&
  desktop_apps.add(5U,"Text Editor")&&desktop_state.add_pinned_app(1U)&&
  desktop_state.add_pinned_app(2U)&&desktop_state.add_pinned_app(3U);
 uint32_t desktop_widget_id=0U;
 desktop_state_ready=desktop_state_ready&&
  desktop_widgets.add(sosos::desktop_env::WidgetKind::Clock,18,64,150U,58U,1U,&desktop_widget_id)&&
  desktop_widgets.add(sosos::desktop_env::WidgetKind::Cpu,18,132,150U,58U,1U,&desktop_widget_id)&&
  desktop_widgets.add(sosos::desktop_env::WidgetKind::Memory,18,200,150U,58U,1U,&desktop_widget_id);
 uint32_t welcome_notification=0U;
 desktop_state_ready=desktop_state_ready&&desktop_notifications.push(1U,0U,
  sosos::desktop_env::NotificationPriority::Normal,false,"Welcome to SOSOS",
  "Your desktop session is ready",&welcome_notification);
 if(!desktop_state_ready)return desktop_failure("desktop shell model initialization",30);
 auto render_login=[&]() noexcept -> bool {
  const char* username_view=username_length==0U?"-":username;
  const char* desktop_username_view=active_username[0]=='\0'?"-":active_username;
  if(login_success&&!create_mode){
   if(!sosos::desktop_env::render_desktop_shell(surface,desktop_theme.current(),
       desktop_state,shell_view,desktop_apps,desktop_widgets,
       desktop_notifications,desktop_quick_settings))return false;
   // Keep the account indicator in the unobstructed desktop header;
   // drawing help text over the bottom panel caused visual collisions.
   return sosos::render::draw_text(surface,static_cast<int32_t>(width)-104,14,
       desktop_username_view,desktop_theme.current().colors.muted_text,1U);
  }
  if(!sosos::render::fill_rect(surface,{0,0,width,height},0xFF172033U)||
     !sosos::render::fill_rect(surface,{0,0,width,54U},0xFF25334CU)||
     !sosos::render::fill_rect(surface,{0,0,5U,height},0xFF789BFFU)||
     !sosos::render::fill_rect(surface,{32,88,456U,46U},password_focus?0xFF334663U:0xFF26354EU)||
     !sosos::render::fill_rect(surface,{32,176,456U,46U},password_focus?0xFF26354EU:0xFF334663U)||
     !sosos::render::draw_text(surface,28,20,"SOSOS SECURE LOGIN",0xFFFFFFFFU,2U)||
     !sosos::render::draw_text(surface,38,72,"USERNAME",0xFFB9C9E6U,1U)||
     !sosos::render::draw_text(surface,38,160,"PASSWORD",0xFFB9C9E6U,1U)||
     !sosos::render::draw_text(surface,44,106,username_view,0xFFFFFFFFU,2U))return false;
  char mask[33U]{};const uint32_t shown=password_length<30U?password_length:30U;
  for(uint32_t i=0U;i<shown;++i)mask[i]='-';
  if(!sosos::render::draw_text(surface,44,194,shown==0U?"-":mask,0xFFFFFFFFU,2U)||
     !sosos::render::draw_text(surface,38,254,login_status,login_success?0xFF8FE0B2U:0xFFE3C58DU,1U)||
     !sosos::render::draw_text(surface,38,286,
      login_success?(create_mode?"/ CANCEL  ENTER CREATE USER  Q LOGOUT":"/ NEW USER (ADMIN)  L LOCK  Q LOGOUT"):(session_locked?"ENTER PASSWORD  Q LOGOUT":"TAB SWITCH  ENTER SUBMIT  Q EXIT"),
      0xFF899BB9U,1U))return false;
  return true;
 };
 auto request_redraw=[&]() noexcept -> bool {
  if(!render_login())return false;
  sosos::desktop::DisplayControl damage{
   {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Display),
    static_cast<uint16_t>(sosos::desktop::DisplayOperation::Damage),login_request_id++,
    static_cast<uint32_t>(sizeof(sosos::desktop::DisplayControl)-sizeof(sosos::service::MessageHeader)),0},
   response_endpoint,reserve_reply.slot,0,0,20U};
  return sosos::user::ipc_send(display_requests,&damage,static_cast<uint32_t>(sizeof(damage))).ok();
 };
 if(!render_login()){
  (void)sosos::user::shared_revoke(shared_handle);return 19;
 }
 sosos::desktop::DisplayAttach attach{
  {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Display),
   static_cast<uint16_t>(sosos::desktop::DisplayOperation::Attach),2U,
   static_cast<uint32_t>(sizeof(sosos::desktop::DisplayAttach)-sizeof(sosos::service::MessageHeader)),0},
  response_endpoint,reserve_reply.slot,width,height,stride,shared_handle,reserve_reply.mapping_base};
 if(!sosos::user::ipc_send(display_requests,&attach,static_cast<uint32_t>(sizeof(attach))).ok())return desktop_failure("send Display Attach",20);
 sosos::desktop::DisplayReply attach_reply{};
 if(!receive_display_reply(response_endpoint,2U,&attach_reply)||attach_reply.status!=0)return desktop_failure("Display Attach acknowledgement",21);
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
 if(!surface_backend.adopt_surface(client_id,reserve_reply.slot,width,height,
      shared_handle,local_base))
  return desktop_failure("adopt shell surface into WM backend",21);
 sosos::wm::Dispatcher wm_dispatcher;
 const uint64_t session_id=(static_cast<uint64_t>(client_id)<<32U)|0x4D3232U;
 if(!wm_dispatcher.initialize(client_id,session_id,1U,input_pid,800U,600U,
      surface_backend.dispatcher_backend())||
    !wm_dispatcher.set_internal_surface_id(client_id,reserve_reply.slot+1U)||
    !wm_dispatcher.register_internal_client(client_id,response_endpoint,response_endpoint))
  return desktop_failure("initialize live WM dispatcher",21);
 const auto recovery_response=sosos::user::endpoint_create();
 if(!recovery_response.ok()||recovery_response.value==0)
  return desktop_failure("recovery FileSystem response endpoint",21);
 const uint64_t recovery_response_endpoint=static_cast<uint64_t>(recovery_response.value);
 if(!sosos::user::ipc_transfer(recovery_response_endpoint,filesystem_pid,1U).ok())
  return desktop_failure("grant recovery response endpoint to FileSystem",21);
 sosos::user::FileClient recovery_files(filesystem_requests,recovery_response_endpoint);
 RecoveryFileContext recovery_context{&recovery_files,filesystem_pid,{}};
 const sosos::wm::RecoveryStorage recovery_storage{
  &recovery_context,read_recovery_image,write_recovery_image,select_recovery_application};
 if(!wm_dispatcher.configure_recovery(recovery_storage))
  return desktop_failure("configure durable window recovery",21);
 diagnostic("SOSOS: PASS: Window Manager connected to durable FileSystem recovery journal\n");
 uint32_t recovery_saves_logged=0U,recovery_restores_logged=0U;
 auto report_recovery=[&]() noexcept {
  while(recovery_saves_logged<wm_dispatcher.recovery_save_count()){
   ++recovery_saves_logged;
   diagnostic("SOSOS: PASS: Window Manager persisted durable recovery checkpoint\n");
  }
  while(recovery_restores_logged<wm_dispatcher.recovery_restore_count()){
   ++recovery_restores_logged;
   diagnostic("SOSOS: PASS: Window Manager restored application window checkpoint\n");
  }
 };
 sosos::wm::Handle shell_window{};
 if(!wm_dispatcher.create_internal_window(client_id,{x,y,width,height},80U,80U,
      sosos::wm::Movable|sosos::wm::Closable,"SOSOS Shell",&shell_window))
  return desktop_failure("register shell surface with live WM",21);
 diagnostic("SOSOS: PASS: WM dispatcher owns shell window and Display backend\n");
#endif
 sosos::desktop::InputRegister input{
  {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Input),
   static_cast<uint16_t>(sosos::desktop::InputOperation::Register),3U,
   static_cast<uint32_t>(sizeof(sosos::desktop::InputRegister)-sizeof(sosos::service::MessageHeader)),0},
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
  response_endpoint,event_endpoint,0,0,800U,600U,20U};
#else
  response_endpoint,event_endpoint,x,y,width,height,20U};
#endif
 if(!sosos::user::ipc_send(input_control,&input,static_cast<uint32_t>(sizeof(input))).ok())return desktop_failure("send Input Register",22);
 sosos::desktop::InputReply input_reply{};
 if(!receive_input_reply(response_endpoint,3U,&input_reply)||input_reply.status!=0||
    input_reply.client_id!=client_id)return desktop_failure("Input Register acknowledgement",23);
 if(!sosos::user::ipc_transfer(response_endpoint,init_pid,1U).ok())return desktop_failure("grant response endpoint to Init",24);
 diagnostic("SOSOS: PASS: Window Manager registered its session surface with Display and Input services\n");
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
 uint32_t client_liveness_tick=0U;
#endif
 for(;;){
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
  if(++client_liveness_tick>=1000U){
   client_liveness_tick=0U;
   wm_dispatcher.reap_dead_clients();
   report_recovery();
  }
  alignas(8) uint8_t client_packet[64U]{};
  uint32_t client_sender_pid=0U;
  const auto client_received=sosos::user::ipc_receive_from(client_requests,
      client_packet,static_cast<uint32_t>(sizeof(client_packet)),
      &client_sender_pid,0U);
  if(client_received.ok()&&client_received.value>0&&
     client_received.value<=static_cast<int64_t>(sizeof(client_packet)))
   (void)wm_dispatcher.handle_request(client_sender_pid,client_packet,
       static_cast<uint32_t>(client_received.value));
  report_recovery();
#endif
  alignas(8) uint8_t packet[64U]{};
  uint32_t sender_pid=0U;
  const auto received=sosos::user::ipc_receive_from(response_endpoint,packet,
      static_cast<uint32_t>(sizeof(packet)),&sender_pid,0U);
  if(received.ok()&&received.value>=static_cast<int64_t>(sizeof(sosos::service::MessageHeader))){
   const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(packet);
   if(header->service==static_cast<uint16_t>(sosos::service::Service::Shell)&&
      (header->operation==static_cast<uint16_t>(sosos::service::Operation::LoginResult)||
       header->operation==static_cast<uint16_t>(sosos::service::Operation::AccountCreateResult)||
       header->operation==static_cast<uint16_t>(sosos::service::Operation::SessionResult))&&
      received.value==static_cast<int64_t>(sizeof(sosos::desktop::LoginResult))&&sender_pid==init_pid){
    sosos::desktop::LoginResult result{};
    for(uint32_t i=0U;i<sizeof(result);++i)reinterpret_cast<uint8_t*>(&result)[i]=packet[i];
    if(header->operation==static_cast<uint16_t>(sosos::service::Operation::SessionResult)&&session_pending){
     session_pending=false;
     if(result.status==0){
      if(pending_lock){
       session_locked=true;login_success=false;password_focus=true;
       password_length=0U;for(auto& byte:password)byte=0U;
       login_status="SESSION LOCKED - ENTER PASSWORD";
      }else if(pending_logout){
       session_locked=false;login_success=false;create_mode=false;password_focus=false;
       username_length=0U;password_length=0U;
       for(auto& byte:username)byte='\0';
       for(auto& byte:password)byte=0U;
       login_status="ENTER YOUR CREDENTIALS";
       for(auto& byte:active_username)byte='\0';
       diagnostic("SOSOS: PASS: desktop client returned to login screen after logout\n");
      }
     }else login_status="SESSION ACTION FAILED";
     pending_lock=false;pending_logout=false;(void)request_redraw();
    }else if(login_pending){
     if(pending_secret_handle!=0U)(void)sosos::user::shared_revoke(pending_secret_handle);
     pending_secret_handle=0U;login_pending=false;
     if(result.status==0){login_success=true;session_locked=false;if(create_mode){username_length=0U;for(auto& byte:username)byte='\0';password_focus=false;login_status="ACCOUNT CREATED - ENTER NEXT USER";}else{for(uint32_t i=0U;i<sizeof(active_username);++i)active_username[i]=username[i];login_status="LOGIN SUCCESSFUL";diagnostic("SOSOS: PASS: graphical desktop shell activated\n");}}
     else{login_status=session_locked?"UNLOCK FAILED":(create_mode?"ACCOUNT SETUP FAILED":"LOGIN FAILED");password_length=0U;for(auto& byte:password)byte=0U;}
     (void)request_redraw();
    }
   #ifdef SOSOS_WINDOW_MANAGER_IMAGE
   }else if(received.value==static_cast<int64_t>(sizeof(sosos::input::RoutedEvent))&&
            sender_pid==input_pid){
    sosos::input::RoutedEvent routed{};
    for(uint32_t i=0U;i<sizeof(routed);++i)reinterpret_cast<uint8_t*>(&routed)[i]=packet[i];
    (void)wm_dispatcher.handle_input(sender_pid,routed);
    if(routed.event.type==sosos::input::EventType::Mouse&&routed.event.buttons!=0U){
     const sosos::wm::Handle focused=wm_dispatcher.runtime().manager().focused();
     const sosos::wm::Window* window=wm_dispatcher.runtime().manager().get(focused);
     diagnostic("SOSOS: DEBUG: WM click focus: ");
     diagnostic(window==nullptr?"none":window->title);
     diagnostic("\n");
    }
   }else if(received.value==static_cast<int64_t>(sizeof(sosos::wm::ClientEvent))&&
            sender_pid==client_id){
    sosos::wm::ClientEvent event{};
    for(uint32_t i=0U;i<sizeof(event);++i)reinterpret_cast<uint8_t*>(&event)[i]=packet[i];
    if(event.window.slot==shell_window.slot&&
       event.window.generation==shell_window.generation&&
       event.kind==sosos::wm::ClientEventKind::Input&&
       sosos::input::valid(event.input)&&
       event.input.type==sosos::input::EventType::Key){
#else
   }else if(received.value==static_cast<int64_t>(sizeof(sosos::input::RoutedEvent))){
    sosos::input::RoutedEvent event{};
    for(uint32_t i=0U;i<sizeof(event);++i)reinterpret_cast<uint8_t*>(&event)[i]=packet[i];
    if(event.target_client==client_id&&sosos::input::valid(event.event)&&
       event.event.type==sosos::input::EventType::Key){
#endif
     if(!keyboard_event_logged){
      diagnostic("SOSOS: PASS: focused keyboard event routed to dynamic Ring 3 application\n");
      keyboard_event_logged=true;
     }
     #ifdef SOSOS_WINDOW_MANAGER_IMAGE
     const uint8_t key=event.input.ascii;
#else
     const uint8_t key=event.event.ascii;
#endif
     bool shell_command_handled=false;
     if(key=='q'||key=='Q'){
      diagnostic("SOSOS: DEBUG: desktop client received q key; state=");
      diagnostic(login_success?"logged-in ": "logged-out ");
      diagnostic(session_locked?"locked ": "unlocked ");
      diagnostic(session_pending?"session-pending\n":"no-session-pending\n");
     }
     if(login_success&&!create_mode&&!session_locked&&!session_pending){
      bool shell_changed=false;
      if(key=='/'){shell_view.launcher_open=static_cast<uint8_t>(shell_view.launcher_open==0U);shell_changed=true;}
      else if(key=='s'||key=='S'){
       shell_view.quick_settings_open=static_cast<uint8_t>(shell_view.quick_settings_open==0U);
       diagnostic("SOSOS: PASS: Quick Settings panel toggle processed\n");shell_changed=true;
      }else if(key=='n'||key=='N'){
       shell_view.notifications_open=static_cast<uint8_t>(shell_view.notifications_open==0U);
       diagnostic("SOSOS: PASS: Notifications panel toggle processed\n");shell_changed=true;
      }
      else if(key>='1'&&key<='8'){shell_changed=desktop_state.switch_workspace(static_cast<uint32_t>(key-'1'));}
      else if(key=='d'||key=='D'){
       const sosos::desktop_env::Theme next=desktop_theme.current().dark!=0U?
        sosos::desktop_env::default_light_theme():sosos::desktop_env::default_dark_theme();
       shell_changed=desktop_theme.apply(next);
      }else if(key=='u'||key=='U'){
       create_mode=true;password_focus=false;username_length=0U;password_length=0U;
       for(auto& byte:username)byte='\0';
       for(auto& byte:password)byte=0U;
       login_status="CREATE STANDARD ACCOUNT";shell_changed=true;shell_command_handled=true;
      }
      if(shell_changed)(void)request_redraw();
     }
     if((key=='q'||key=='Q')&&(login_success||session_locked)&&!session_pending){
      const sosos::desktop::SessionControlPayload payload{static_cast<uint32_t>(response_endpoint),static_cast<uint32_t>(response_endpoint>>32U)};
      const sosos::service::MessageHeader header_request{
       sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Shell),
       static_cast<uint16_t>(sosos::service::Operation::SessionLogout),login_request_id++,
       static_cast<uint32_t>(sizeof(payload)),0};
      struct SessionRequest {sosos::service::MessageHeader header;sosos::desktop::SessionControlPayload payload;} request{header_request,payload};
      if(sosos::user::ipc_send(login_endpoint,&request,static_cast<uint32_t>(sizeof(request))).ok()){
       session_pending=true;pending_logout=true;login_status="LOGGING OUT";(void)request_redraw();
      }else login_status="LOGOUT REQUEST FAILED";
     }else if((key=='q'||key=='Q')&&!login_success&&!session_locked&&!session_pending){
      sosos::desktop::InputUnregister unregister{
       {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Input),
        static_cast<uint16_t>(sosos::desktop::InputOperation::Unregister),4U,
        static_cast<uint32_t>(sizeof(sosos::desktop::InputUnregister)-sizeof(sosos::service::MessageHeader)),0},
       response_endpoint};
      diagnostic("SOSOS: DEBUG: sending Input Unregister\n");
      if(!sosos::user::ipc_send(input_control,&unregister,static_cast<uint32_t>(sizeof(unregister))).ok())return desktop_failure("send Input Unregister",25);
      diagnostic("SOSOS: DEBUG: Input Unregister sent; waiting for acknowledgement\n");
      sosos::desktop::InputReply input_ack{};
      if(!receive_input_reply(response_endpoint,4U,&input_ack)||input_ack.status!=0)return desktop_failure("Input Unregister acknowledgement",26);
      diagnostic("SOSOS: DEBUG: Input Unregister acknowledged\n");
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
      if(!wm_dispatcher.destroy_internal_window(client_id,shell_window))
       return desktop_failure("destroy shell window through WM dispatcher",27);
#else
      sosos::desktop::DisplayControl detach{
       {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Display),
        static_cast<uint16_t>(sosos::desktop::DisplayOperation::Detach),5U,
        static_cast<uint32_t>(sizeof(sosos::desktop::DisplayControl)-sizeof(sosos::service::MessageHeader)),0},
       response_endpoint,reserve_reply.slot,0,0,0U};
      diagnostic("SOSOS: DEBUG: sending Display Detach\n");
      if(!sosos::user::ipc_send(display_requests,&detach,static_cast<uint32_t>(sizeof(detach))).ok())return desktop_failure("send Display Detach",27);
      diagnostic("SOSOS: DEBUG: Display Detach sent; waiting for acknowledgement\n");
      sosos::desktop::DisplayReply display_ack{};
      if(!receive_display_reply(response_endpoint,5U,&display_ack)||display_ack.status!=0)return desktop_failure("Display Detach acknowledgement",28);
      diagnostic("SOSOS: DEBUG: Display Detach acknowledged\n");
      if(pending_secret_handle!=0U&&!sosos::user::shared_revoke(pending_secret_handle).ok())
       return desktop_failure("revoke pending login secret",29);
      if(!sosos::user::shared_revoke(shared_handle).ok())
       return desktop_failure("revoke detached desktop surface",29);
#endif
      if(pending_secret_handle!=0U&&!sosos::user::shared_revoke(pending_secret_handle).ok())
       return desktop_failure("revoke pending login secret",29);
      diagnostic("SOSOS: PASS: dynamic client detached input/display surfaces and revoked shared memory\n");
      return 0;
     }
     if((key=='l'||key=='L')&&login_success&&!session_pending){
      const sosos::desktop::SessionControlPayload payload{
       static_cast<uint32_t>(response_endpoint),static_cast<uint32_t>(response_endpoint>>32U)};
      const sosos::service::MessageHeader header_request{
       sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Shell),
       static_cast<uint16_t>(sosos::service::Operation::SessionLock),login_request_id++,
       static_cast<uint32_t>(sizeof(payload)),0};
      struct SessionRequest {sosos::service::MessageHeader header;sosos::desktop::SessionControlPayload payload;} request{header_request,payload};
      if(sosos::user::ipc_send(login_endpoint,&request,static_cast<uint32_t>(sizeof(request))).ok()){
       session_pending=true;pending_lock=true;login_status="LOCKING SESSION";(void)request_redraw();
      }else login_status="LOCK REQUEST FAILED";
     }
     if((!login_success||create_mode)&&!shell_command_handled){
      if(key=='/'&&login_success&&!session_locked&&!login_pending&&!session_pending){create_mode=!create_mode;password_focus=false;username_length=0U;password_length=0U;for(auto& byte:username)byte='\0';for(auto& byte:password)byte=0U;login_status=create_mode?"CREATE STANDARD ACCOUNT":"ENTER YOUR CREDENTIALS";(void)request_redraw();}
      else if(key==9U&&!session_locked&&!session_pending){password_focus=!password_focus;(void)request_redraw();}
      else if(key==8U){
       if(password_focus&&password_length!=0U)password[--password_length]=0U;
       else if(!password_focus&&username_length!=0U)username[--username_length]='\0';
       (void)request_redraw();
      }else if(key==10U&&!session_pending){
       diagnostic(password_focus?
        "SOSOS: DEBUG: graphical login password submitted\\n":
        "SOSOS: DEBUG: graphical login username submitted\\n");
       if(!password_focus){password_focus=true;login_status="ENTER PASSWORD";}
       else if(!login_pending&&username_length!=0U&&password_length!=0U){
        const auto secret_object=sosos::user::shared_create(1U);
        constexpr uint64_t secret_base=64ULL*1024ULL*1024ULL*1024ULL+160ULL*1024ULL*1024ULL;
        if(secret_object.ok()&&secret_object.value!=0&&
           sosos::user::shared_map(static_cast<uint64_t>(secret_object.value),0U,secret_base,permissions).ok()){
         auto* secret=reinterpret_cast<sosos::desktop::LoginSecret*>(static_cast<uintptr_t>(secret_base));
         *secret={};secret->magic=sosos::desktop::kLoginSecretMagic;
         secret->version=sosos::desktop::kLoginSecretVersion;secret->password_bytes=password_length;
         for(uint32_t i=0U;i<sizeof(secret->username);++i)secret->username[i]=username[i];
         for(uint32_t i=0U;i<password_length;++i)secret->password[i]=password[i];
         const uint64_t secret_handle=static_cast<uint64_t>(secret_object.value);
         diagnostic("SOSOS: DEBUG: graphical login secret created\\n");
         const sosos::desktop::LoginSubmitPayload payload{static_cast<uint32_t>(secret_handle),static_cast<uint32_t>(secret_handle>>32U),
          static_cast<uint32_t>(response_endpoint),static_cast<uint32_t>(response_endpoint>>32U)};
         const sosos::service::MessageHeader request_header{
          sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Shell),
          static_cast<uint16_t>(create_mode?sosos::service::Operation::AccountCreate:sosos::service::Operation::LoginSubmit),login_request_id,
          static_cast<uint32_t>(sizeof(payload)),0};
         struct Request {sosos::service::MessageHeader header;sosos::desktop::LoginSubmitPayload payload;} request{request_header,payload};
         diagnostic("SOSOS: DEBUG: granting graphical login secret to Init\\n");
         if(sosos::user::shared_grant(secret_handle,init_pid).ok()&&
            sosos::user::ipc_send(login_endpoint,&request,static_cast<uint32_t>(sizeof(request))).ok()){
          diagnostic("SOSOS: DEBUG: graphical login request sent to Init\\n");
          pending_secret_handle=secret_handle;login_pending=true;login_status="AUTHENTICATING";
          for(auto& byte:password)byte=0U;password_length=0U;
         }else{
          (void)sosos::user::shared_revoke(secret_handle);login_status="LOGIN REQUEST FAILED";
         }
        }else login_status="SECURE MEMORY UNAVAILABLE";
       }
       (void)request_redraw();
      }else if(key>=32U&&key<=126U&&!session_pending){
       if((password_focus||session_locked)&&password_length<sizeof(password))password[password_length++]=key;
       else if(!session_locked&&!password_focus&&username_length+1U<sizeof(username)){
        const char value=static_cast<char>(key);
        username[username_length++]=value;username[username_length]='\0';
       }
       (void)request_redraw();
      }
     }
    }
   }
  }
  (void)sosos::user::yield();
 }
}
}

extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
#ifdef SOSOS_WINDOW_MANAGER_IMAGE
 if(argc==10U&&argv!=nullptr&&equal_text(argv[0],"window-manager"))return desktop_client(argc,argv);
 return 127;
#else
 if(argc==8U&&argv!=nullptr&&equal_text(argv[0],"desktop-app"))
  return independent_desktop_app(argc,argv);
 if(argc==1U&&argv!=nullptr&&equal_text(argv[0],"terminate-probe")){for(;;)sosos::user::yield();}
 if(argc==8U&&argv!=nullptr&&equal_text(argv[0],"desktop-client"))return desktop_client(argc,argv);
 if(argc==1U&&argv!=nullptr&&equal_text(argv[0],"display-denied")){
  sosos::user_abi::DisplayInfo info{};
  const auto query=sosos::user::display_info(&info);
  const auto grant=sosos::user::display_grant(0U);
  const auto present=sosos::user::display_present(nullptr,0U,0U,0U);
  return query.ok()&&grant.value==-2&&present.value==-2?0:4;
 }
 if(argc==3U&&argv!=nullptr&&equal_text(argv[0],"service-denied")){
  const uint64_t display_endpoint=parse_decimal(argv[1]);
  const uint64_t input_endpoint=parse_decimal(argv[2]);
  if(display_endpoint==0U||input_endpoint==0U)return 5;
  const sosos::service::MessageHeader display_probe{sosos::service::kProtocolVersion,
   static_cast<uint16_t>(sosos::service::Service::Display),
   static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
  const sosos::service::MessageHeader input_probe{sosos::service::kProtocolVersion,
   static_cast<uint16_t>(sosos::service::Service::Input),
   static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
  const auto display_send=sosos::user::ipc_send(display_endpoint,&display_probe,
   static_cast<uint32_t>(sizeof(display_probe)));
  const auto input_send=sosos::user::ipc_send(input_endpoint,&input_probe,
   static_cast<uint32_t>(sizeof(input_probe)));
  if(display_send.value!=-2||input_send.value!=-2)return 6;
  diagnostic("SOSOS: PASS: untrusted process denied Display/Input service endpoint sends\n");
  return 0;
 }
 if(argc==3U&&argv!=nullptr&&equal_text(argv[0],"shared-test")){
  const uint64_t address=parse_decimal(argv[1]),handle=parse_decimal(argv[2]);
  if(address==0U||handle==0U)return 2;
  constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
  // The recipient consumes its one-shot grant while mapping its own address
  // space, then pins the already-authorized mapping for the lifetime test.
  if(!sosos::user::shared_map(handle,0U,address,permissions).ok())return 3;
  auto* shared=reinterpret_cast<volatile uint32_t*>(static_cast<uintptr_t>(address));
  shared[0]=0x534F534FU;shared[1]=0x4D323153U;
  if(!sosos::user::shared_pin(handle).ok())return 4;
  shared[2]=0x50494E4EU;
  for(uint32_t attempt=0U;attempt<1000000U&&shared[3]!=0x52454C53U;++attempt)
   (void)sosos::user::yield();
  if(shared[3]!=0x52454C53U)return 5;
  if(!sosos::user::shared_unpin(handle).ok())return 6;
  shared[4]=0x554E504EU;
  return 0;
 }
 static constexpr char message[]="SOSOS: PASS: disk-loaded sample application executed\n";
 (void)sosos::user::console_write(message,static_cast<uint32_t>(sizeof(message)-1U));
 return 0;
#endif
}
