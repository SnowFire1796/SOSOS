#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/file_client.hpp"
#include "sosos/shell_runtime.hpp"
#include "sosos/terminal_profiles.hpp"
#include "sosos/vfs.hpp"
#include "sosos/sos_image.hpp"
#include "sosos/input_protocol.hpp"
#include "sosos/vmm_paging.hpp"
#include <stdint.h>
namespace {
void diagnostic(const char* text) noexcept {
 uint32_t n=0U;while(text[n]!='\0')++n;
 (void)sosos::user::console_write(text,n);
}
uint64_t parse_handle(const char* text) noexcept {
 if(text==nullptr||text[0]=='\0')return 0U;
 uint64_t value=0U;
 for(uint32_t i=0U;text[i]!='\0';++i){
  const char c=text[i];if(c<'0'||c>'9')return 0U;
  const uint64_t digit=static_cast<uint64_t>(c-'0');
  if(value>(UINT64_MAX-digit)/10U)return 0U;
  value=value*10U+digit;
 }
 return value;
}
struct Context { sosos::user::FileClient* files;uint32_t filesystem_pid; };
constexpr uint64_t kRunImageBase=64ULL*1024ULL*1024ULL*1024ULL+832ULL*1024ULL*1024ULL;
constexpr uint64_t kRunImagePermissions=sosos::vmm::kUser|sosos::vmm::kWritable|
                                         sosos::vmm::kNoExecute;
bool print_text(void*,const char* text) noexcept {
 if(text==nullptr)return false;
 if(text[0]=='C'&&text[1]=='L'&&text[2]=='E'&&text[3]=='A'&&text[4]=='R'&&text[5]=='\0')
  return sosos::user::console_write("\x1B[2J\x1B[H",7U).ok();
 uint32_t n=0U;while(text[n]!='\0')++n;
 for(uint32_t offset=0U;offset<n;){
  uint32_t amount=n-offset;if(amount>128U)amount=128U;
  if(!sosos::user::console_write(text+offset,amount).ok())return false;
  offset+=amount;
 }
 return sosos::user::console_write("\n",1U).ok();
}
bool is_directory(void* context,const char* path) noexcept {
 auto& c=*static_cast<Context*>(context);
 sosos::service::filesystem::InfoPayload info;
 return c.files->stat(path,&info)&&info.type==static_cast<uint32_t>(sosos::storage::FileType::Directory);
}
bool list_directory(void* context,const char* path) noexcept {
 auto& c=*static_cast<Context*>(context);
 sosos::service::filesystem::InfoPayload directory_info;
 if(!c.files->stat(path,&directory_info)||directory_info.type!=static_cast<uint32_t>(sosos::storage::FileType::Directory))return false;
 for(uint32_t index=0U;index<32U;++index){
  sosos::service::filesystem::InfoPayload info;
  if(!c.files->list(path,index,&info))break;
  char name[20U];uint32_t n=0U;
  while(n<sizeof(info.name)&&info.name[n]!='\0'){name[n]=info.name[n];++n;}
  if(info.type==static_cast<uint32_t>(sosos::storage::FileType::Directory)&&n<sizeof(name)-1U)name[n++]='/';
  name[n]='\n';++n;name[n]='\0';
  if(!sosos::user::console_write(name,n).ok())return false;
 }
 return true;
}
bool cat_file(void* context,const char* path) noexcept {
 auto& c=*static_cast<Context*>(context);uint32_t handle=0U;
 if(!c.files->open(path,sosos::storage::ReadAccess,&handle))return false;
 uint32_t offset=0U;bool ok=true;
 for(;;){
  uint8_t bytes[24U];uint32_t count=0U;
  if(!c.files->read(handle,offset,bytes,sizeof(bytes),&count)){ok=false;break;}
  if(count==0U)break;
  if(!sosos::user::console_write(reinterpret_cast<const char*>(bytes),count).ok()){ok=false;break;}
  offset+=count;
 }
 (void)c.files->close(handle);
 (void)sosos::user::console_write("\n",1U);
 return ok;
}
bool make_directory(void* context,const char* path) noexcept {
 return static_cast<Context*>(context)->files->create(path,0U);
}
bool remove_path(void* context,const char* path) noexcept {
 return static_cast<Context*>(context)->files->remove(path);
}
bool create_empty_file(void* context,const char* path) noexcept {
 auto& files=*static_cast<Context*>(context)->files;
 sosos::service::filesystem::InfoPayload info{};
 if(files.stat(path,&info))
  return info.type==static_cast<uint32_t>(sosos::storage::FileType::File);
 return files.create(path,1U);
}
bool append_text_file(void* context,const char* path,const char* text) noexcept {
 if(context==nullptr||path==nullptr||text==nullptr)return false;
 auto& files=*static_cast<Context*>(context)->files;
 uint32_t length=0U;while(length<2049U&&text[length]!='\0')++length;
 if(length>=2049U)return false;
 sosos::service::filesystem::InfoPayload info{};uint32_t offset=0U;
 if(files.stat(path,&info)){
  if(info.type!=static_cast<uint32_t>(sosos::storage::FileType::File))return false;
  offset=info.size;
 }else if(!files.create(path,1U))return false;
 if(length==0U)return true;
 uint32_t handle=0U;if(!files.open(path,sosos::storage::WriteAccess,&handle))return false;
 bool ok=true;
 for(uint32_t written=0U;written<length;){
  uint32_t amount=length-written;
  if(amount>sosos::service::filesystem::kWriteChunkBytes)
   amount=sosos::service::filesystem::kWriteChunkBytes;
  if(!files.write(handle,offset+written,reinterpret_cast<const uint8_t*>(text+written),amount)){
   ok=false;break;
  }
  written+=amount;
 }
 const bool closed=files.close(handle);return ok&&closed;
}
bool read_text_file(void* context,const char* path,char* output,
                   uint32_t capacity,uint32_t* length) noexcept {
 if(context==nullptr||path==nullptr||output==nullptr||capacity==0U||length==nullptr)return false;
 auto& files=*static_cast<Context*>(context)->files;
 sosos::service::filesystem::InfoPayload info{};
 if(!files.stat(path,&info)||
    info.type!=static_cast<uint32_t>(sosos::storage::FileType::File)||
    info.size>=capacity)return false;
 uint32_t handle=0U;if(!files.open(path,sosos::storage::ReadAccess,&handle))return false;
 uint32_t offset=0U;bool ok=true;
 while(offset<info.size){
  uint32_t amount=info.size-offset;
  if(amount>sosos::service::filesystem::kReadChunkBytes)
   amount=sosos::service::filesystem::kReadChunkBytes;
  uint32_t count=0U;
  if(!files.read(handle,offset,reinterpret_cast<uint8_t*>(output+offset),amount,&count)||
     count!=amount){ok=false;break;}
  offset+=count;
 }
 const bool closed=files.close(handle);
 if(!ok||!closed)return false;
 output[offset]='\0';*length=offset;return true;
}
bool same_path(const char* left,const char* right) noexcept {
 if(left==nullptr||right==nullptr)return false;uint32_t i=0U;
 while(left[i]!='\0'&&left[i]==right[i])++i;return left[i]==right[i];
}
bool copy_file(void* context,const char* source,const char* destination) noexcept {
 if(context==nullptr||source==nullptr||destination==nullptr||same_path(source,destination))return false;
 auto& files=*static_cast<Context*>(context)->files;
 sosos::service::filesystem::InfoPayload source_info{},destination_info{};
 if(!files.stat(source,&source_info)||
    source_info.type!=static_cast<uint32_t>(sosos::storage::FileType::File)||
    files.stat(destination,&destination_info))return false;
 if(!files.create(destination,1U))return false;
 uint32_t input=0U,output=0U;
 if(!files.open(source,sosos::storage::ReadAccess,&input)||
    !files.open(destination,sosos::storage::WriteAccess,&output)){
  if(input!=0U)(void)files.close(input);
  if(output!=0U)(void)files.close(output);
  (void)files.remove(destination);return false;
 }
 uint32_t offset=0U;bool ok=true;
 while(offset<source_info.size){
  uint8_t bytes[sosos::service::filesystem::kReadChunkBytes]{};uint32_t count=0U;
  uint32_t amount=source_info.size-offset;
  if(amount>sizeof(bytes))amount=static_cast<uint32_t>(sizeof(bytes));
  if(!files.read(input,offset,bytes,amount,&count)||count!=amount){ok=false;break;}
  for(uint32_t written=0U;written<count;){
   uint32_t chunk=count-written;
   if(chunk>sosos::service::filesystem::kWriteChunkBytes)
    chunk=sosos::service::filesystem::kWriteChunkBytes;
   if(!files.write(output,offset+written,bytes+written,chunk)){ok=false;break;}
   written+=chunk;
  }
  if(!ok)break;
  offset+=count;
 }
 const bool input_closed=files.close(input),output_closed=files.close(output);
 if(!ok||!input_closed||!output_closed){(void)files.remove(destination);return false;}
 diagnostic("SOSOS: PASS: FileSystem copy completed\n");
 return true;
}
bool move_file(void* context,const char* source,const char* destination) noexcept {
 if(context==nullptr||source==nullptr||destination==nullptr||same_path(source,destination))return false;
 auto& files=*static_cast<Context*>(context)->files;
 if(!copy_file(context,source,destination))return false;
 if(files.remove(source)){diagnostic("SOSOS: PASS: FileSystem move completed\n");return true;}
 // Preserve the original on a failed source removal; the copied destination
 // is intentionally retained rather than risking loss of the source bytes.
 return false;
}
bool write_file(void* context,const char* path,const char* text) noexcept {
 auto& files=*static_cast<Context*>(context)->files;
 if(path==nullptr||text==nullptr)return false;
 uint32_t length=0U;while(length<8192U&&text[length]!='\0')++length;
 if(length>=8192U)return false;
 sosos::service::filesystem::InfoPayload existing{};
 if(files.stat(path,&existing)){
  if(existing.type!=static_cast<uint32_t>(sosos::storage::FileType::File)||
     !files.remove(path))return false;
 }
 if(!files.create(path,1U))return false;
 uint32_t handle=0U;
 if(!files.open(path,sosos::storage::WriteAccess,&handle))return false;
 bool written=true;
 for(uint32_t offset=0U;offset<length;){
  uint32_t amount=length-offset;
  if(amount>sosos::service::filesystem::kWriteChunkBytes)
   amount=sosos::service::filesystem::kWriteChunkBytes;
  if(!files.write(handle,offset,reinterpret_cast<const uint8_t*>(text+offset),amount)){
   written=false;break;
  }
  offset+=amount;
 }
 const bool closed=files.close(handle);
 if(!written||!closed){(void)files.remove(path);return false;}
 return true;
}
bool run_program(void* context,const char* path) noexcept {
 auto& files=*static_cast<Context*>(context)->files;
 sosos::service::filesystem::InfoPayload info;
 if(!files.stat(path,&info)||info.type!=static_cast<uint32_t>(sosos::storage::FileType::File)||
    info.size<sizeof(sosos::sos_image::Header)||info.size>sosos::sos_image::kMaxImageBytes){
  diagnostic("run: invalid executable or image exceeds SOSOS v1 limits\n");return false;
 }
 const uint32_t pages=(info.size+4095U)/4096U;
 const auto object=sosos::user::shared_create(pages);
 if(!object.ok()||object.value==0){diagnostic("run: staging allocation failed\n");return false;}
 const uint64_t image_handle=static_cast<uint64_t>(object.value);
 if(!sosos::user::shared_map(image_handle,0U,kRunImageBase,kRunImagePermissions).ok()){
  (void)sosos::user::shared_revoke(image_handle);
  diagnostic("run: staging map failed\n");return false;
 }
 uint32_t handle=0U;
 if(!files.open(path,sosos::storage::ReadAccess,&handle)){
  (void)sosos::user::shared_revoke(image_handle);return false;
 }
 uint32_t offset=0U;bool loaded=true;
 while(offset<info.size){
  uint32_t amount=info.size-offset;if(amount>24U)amount=24U;uint32_t count=0U;
  auto* destination=reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(kRunImageBase+offset));
  if(!files.read(handle,offset,destination,amount,&count)||count!=amount){loaded=false;break;}
  offset+=count;
 }
 const bool closed=files.close(handle);
 if(!loaded||!closed){
  (void)sosos::user::shared_revoke(image_handle);
  diagnostic("run: executable read failed\n");return false;
 }
 const char* arguments[1U]={path};
 const void* image=reinterpret_cast<const void*>(static_cast<uintptr_t>(kRunImageBase));
 const auto child=sosos::user::spawn_sos(image,info.size,arguments,1U,nullptr,0U);
 if(!child.ok()){
  (void)sosos::user::shared_revoke(image_handle);
  diagnostic("run: process creation failed\n");return false;
 }
 const auto waited=sosos::user::wait_process(static_cast<uint64_t>(child.value));
 const auto status=sosos::user::reap_process(static_cast<uint64_t>(child.value));
 const bool revoked=sosos::user::shared_revoke(image_handle).ok();
 if(!waited.ok()||!status.ok()||status.value!=0||!revoked){
  diagnostic("run: program exited with an error or image cleanup failed\n");return false;
 }
 return true;
}
bool source_file(void* context,const char* path,sosos::shell::Session* session,
                const sosos::shell::Operations* operations) noexcept {
 if(context==nullptr||path==nullptr||session==nullptr||operations==nullptr||
    session->script_depth>=4U)return false;
 auto& files=*static_cast<Context*>(context)->files;
 sosos::service::filesystem::InfoPayload info{};
 if(!files.stat(path,&info)||info.type!=static_cast<uint32_t>(sosos::storage::FileType::File)||
    info.size>2048U)return false;
 uint32_t handle=0U;if(!files.open(path,sosos::storage::ReadAccess,&handle))return false;
 char script[2049U]{};uint32_t offset=0U;bool loaded=true;
 while(offset<info.size){
  uint32_t amount=info.size-offset;if(amount>24U)amount=24U;uint32_t count=0U;
  if(!files.read(handle,offset,reinterpret_cast<uint8_t*>(script+offset),amount,&count)||count!=amount){loaded=false;break;}
  offset+=count;
 }
 const bool closed=files.close(handle);
 if(!loaded||!closed)return false;
 script[offset]='\0';++session->script_depth;
 char line[128U]{};uint32_t used=0U;bool success=true;
 for(uint32_t i=0U;i<=offset&&success;++i){
  const char ch=i<offset?script[i]:'\n';
  if(ch=='\r')continue;
  if(ch=='\n'){
   line[used]='\0';uint32_t first=0U;while(line[first]==' '||line[first]=='\t')++first;
   if(line[first]!='\0'&&line[first]!='#')
    success=sosos::shell::execute_program(line,session,*operations)==sosos::shell::Error::None;
   used=0U;line[0]='\0';
  }else if(used+1U<sizeof(line))line[used++]=ch;
  else success=false;
 }
 --session->script_depth;
 return success;
}
bool process_list(void*) noexcept {
 uint32_t ids[4U]{},count=0U;
 const auto listed=sosos::user::process_list(ids,4U,&count);
 if(!listed.ok())return false;
 if(count==0U)return diagnostic("no child processes\n"),true;
 for(uint32_t i=0U;i<count;++i){
  char line[24U];uint32_t digits=0U,value=ids[i];char reverse[12U];uint32_t n=0U;
  do{reverse[n++]=static_cast<char>('0'+(value%10U));value/=10U;}while(value!=0U&&n<sizeof(reverse));
  line[digits++]='P';line[digits++]='I';line[digits++]='D';line[digits++]=' ';
  while(n!=0U)line[digits++]=reverse[--n];line[digits++]='\n';
  if(!sosos::user::console_write(line,digits).ok())return false;
 }
 if(listed.value>static_cast<int64_t>(count))
  diagnostic("ps: output truncated; increase the ProcessList buffer capacity\n");
 return true;
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<8U){diagnostic("SOSOS: CONSOLE FAIL: argc\n");return 20;}
 const uint64_t manager=parse_handle(argv[1]),requests=parse_handle(argv[2]),responses=parse_handle(argv[3]),events=parse_handle(argv[4]);
 const uint64_t filesystem_pid=parse_handle(argv[7]);
 if(manager==0U||requests==0U||responses==0U||events==0U||
    filesystem_pid<=1U||filesystem_pid>UINT32_MAX){diagnostic("SOSOS: CONSOLE FAIL: endpoint parse\n");return 21;}
 sosos::user_abi::BlockInfo storage_probe{};
 if(sosos::user::block_info(&storage_probe).value!=-2){
  diagnostic("SOSOS: FAIL: Console received undelegated storage access\n");return 46;
 }
 diagnostic("SOSOS: PASS: Console denied direct storage access\n");
 uint8_t denied_scancode=0U;
 if(sosos::user::keyboard_read(&denied_scancode,1U).value!=-2){
  diagnostic("SOSOS: FAIL: Console received direct keyboard access\n");return 47;
 }
 diagnostic("SOSOS: PASS: Console denied direct keyboard access\n");
 sosos::user_abi::MouseReport denied_mouse{};
 if(sosos::user::mouse_read(&denied_mouse).value!=-2){
  diagnostic("SOSOS: FAIL: Console received direct mouse access\n");return 48;
 }
 diagnostic("SOSOS: PASS: Console denied direct mouse access\n");
 const sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::Console),
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 bool hello_sent=false;
 for(uint32_t retry=0U;retry<100000U;++retry){
  if(sosos::user::ipc_send(manager,&hello,static_cast<uint32_t>(sizeof(hello))).ok()){hello_sent=true;break;}
  (void)sosos::user::yield();
 }
 if(!hello_sent){diagnostic("SOSOS: CONSOLE FAIL: hello send\n");return 22;}
 static constexpr char started[]="SOSOS: PASS: Ring 3 console service started\n";
 if(!sosos::user::console_write(started,static_cast<uint32_t>(sizeof(started)-1U)).ok())return 23;
 sosos::user::FileClient files(requests,responses);
 Context context{&files,static_cast<uint32_t>(filesystem_pid)};
 const sosos::shell::Operations operations{&context,is_directory,list_directory,cat_file,make_directory,write_file,run_program,process_list,print_text,remove_path,create_empty_file,source_file,copy_file,move_file,read_text_file,append_text_file};
 sosos::shell::Session session{};
 for(uint32_t i=0U;i<sizeof(session.cwd);++i)session.cwd[i]='\0';
 session.cwd[0]='/';
 char line[128];uint32_t used=0U;line[0]='\0';
 sosos::terminal::Mode terminal_mode=sosos::terminal::Mode::Unix;
 auto show_prompt=[&]() noexcept {
  char text[160U]{};
  if(sosos::terminal::format_prompt(terminal_mode,session.cwd,text,sizeof(text))==sosos::terminal::Error::None){
   uint32_t length=0U;while(text[length]!='\0')++length;(void)sosos::user::console_write(text,length);
  }
 };
 show_prompt();
 for(;;){
  char input[16U];uint32_t input_count=0U;
  sosos::input::InputEvent event{};
  const auto event_result=sosos::user::ipc_receive_timed(events,&event,static_cast<uint32_t>(sizeof(event)),0U);
  if(event_result.ok()&&event_result.value==static_cast<int64_t>(sizeof(event))&&sosos::input::valid(event)){
   if(event.type==sosos::input::EventType::Key){input[0]=static_cast<char>(event.ascii);input_count=1U;}
  }else{
   const auto serial=sosos::user::console_read(input,sizeof(input));
   if(serial.ok()&&serial.value>0)input_count=static_cast<uint32_t>(serial.value);
  }
  if(input_count==0U){(void)sosos::user::yield();continue;}
  for(uint32_t i=0U;i<input_count;++i){
   const char c=input[i];
   if(c=='\r'||c=='\n'){
    diagnostic("SOSOS: PASS: Console received Enter through the Ring 3 Input Service\n");
    (void)sosos::user::console_write("\n",1U);line[used]='\0';
    sosos::terminal::Mode requested_mode=terminal_mode;
    if(used!=0U&&sosos::terminal::is_mode_command(line,&requested_mode)){
     terminal_mode=requested_mode;
     diagnostic(terminal_mode==sosos::terminal::Mode::Command?
      "Switched to Command Shell (CSH). Type 'sh' to return to STU.\n":
      "Switched to SOSOS Terminal Utility (STU). Type 'cmd' to enter CSH.\n");
    }else if(used!=0U){
     char translated[128U]{};
     const auto translated_status=sosos::terminal::translate(line,terminal_mode,translated,sizeof(translated));
     if(translated_status==sosos::terminal::Error::None){
      if(translated[0]!='\0'&&sosos::shell::execute_program(translated,&session,operations)!=sosos::shell::Error::None)
       (void)sosos::user::console_write("command failed\n",15U);
     }else{
      diagnostic(terminal_mode==sosos::terminal::Mode::Command?
       "CSH: command is not implemented or is unavailable in this SOSOS build\n":
       "STU: command is not implemented or is unavailable in this SOSOS build\n");
     }
    }
    used=0U;line[0]='\0';
    show_prompt();
   }else if(c==8||c==127){
    if(used!=0U){--used;line[used]='\0';(void)sosos::user::console_write("\b \b",3U);}
   }else if(c>=32&&c<127&&used<sizeof(line)-1U){
    line[used++]=c;line[used]='\0';(void)sosos::user::console_write(&line[used-1U],1U);
   }
  }
 }
}
