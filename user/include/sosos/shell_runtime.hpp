#ifndef SOSOS_SHELL_RUNTIME_HPP
#define SOSOS_SHELL_RUNTIME_HPP
#include "sosos/shell.hpp"
namespace sosos::shell {
inline constexpr uint32_t kMaxPathBytes=128U;
enum class Builtin:uint8_t { Help,Ls,Cd,Cat,Mkdir,Write,Run,Ps,Unknown };
struct Operations {
 void* context;
 bool(*is_directory)(void*,const char*) noexcept;
 bool(*list)(void*,const char*) noexcept;
 bool(*cat)(void*,const char*) noexcept;
 bool(*mkdir)(void*,const char*) noexcept;
 bool(*write)(void*,const char*,const char*) noexcept;
 bool(*run)(void*,const char*) noexcept;
 bool(*process_list)(void*) noexcept;
 bool(*print)(void*,const char*) noexcept;
};
struct Session { char cwd[kMaxPathBytes]; };
inline bool equal_name(const char* a,const char* b) noexcept {
 if(a==nullptr||b==nullptr)return false;uint32_t i=0U;while(a[i]!='\0'&&b[i]!='\0'){if(a[i]!=b[i])return false;++i;}return a[i]==b[i];
}
inline Builtin identify(const char* name) noexcept {
 if(equal_name(name,"help"))return Builtin::Help;
 if(equal_name(name,"ls"))return Builtin::Ls;
 if(equal_name(name,"cd"))return Builtin::Cd;
 if(equal_name(name,"cat"))return Builtin::Cat;
 if(equal_name(name,"mkdir"))return Builtin::Mkdir;
 if(equal_name(name,"write"))return Builtin::Write;
 if(equal_name(name,"run"))return Builtin::Run;
 if(equal_name(name,"ps"))return Builtin::Ps;
 return Builtin::Unknown;
}
inline Error execute(const char* line,Session* session,const Operations& ops) noexcept {
 if(session==nullptr||ops.context==nullptr)return Error::InvalidPath;
 Command command;const Error parsed=parse(line,&command);if(parsed!=Error::None)return parsed;
 const Builtin command_id=identify(command.argv[0]);char path[kMaxPathBytes];
 switch(command_id){
 case Builtin::Help:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return ops.print(ops.context,"help ls cd cat mkdir write run ps")?Error::None:Error::InvalidPath;
 case Builtin::Ps:
  if(command.argc!=1U||ops.process_list==nullptr)return Error::InvalidPath;
  return ops.process_list(ops.context)?Error::None:Error::NotFound;
 case Builtin::Ls:
  if(command.argc>2U||ops.list==nullptr)return Error::InvalidPath;
  if(command.argc==1U){for(uint32_t i=0U;i<kMaxPathBytes;++i)path[i]=session->cwd[i];}
  else if(normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.list(ops.context,path)?Error::None:Error::NotFound;
 case Builtin::Cd:{
  if(command.argc!=2U||ops.is_directory==nullptr)return Error::InvalidPath;
  if(normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  if(!ops.is_directory(ops.context,path))return Error::NotFound;
  uint32_t i=0U;while(i<kMaxPathBytes-1U&&path[i]!='\0'){session->cwd[i]=path[i];++i;}session->cwd[i]='\0';for(++i;i<kMaxPathBytes;++i)session->cwd[i]='\0';return Error::None;
 }
 case Builtin::Cat:
  if(command.argc!=2U||ops.cat==nullptr||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.cat(ops.context,path)?Error::None:Error::NotFound;
 case Builtin::Mkdir:
  if(command.argc!=2U||ops.mkdir==nullptr||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.mkdir(ops.context,path)?Error::None:Error::NotFound;
 case Builtin::Write:
  if(command.argc!=3U||ops.write==nullptr||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.write(ops.context,path,command.argv[2])?Error::None:Error::NotFound;
 case Builtin::Run:
  if(command.argc!=2U||ops.run==nullptr||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.run(ops.context,path)?Error::None:Error::NotFound;
 case Builtin::Unknown:return Error::UnknownCommand;
 }
 return Error::Empty;
}
}
#endif
