#ifndef SOSOS_SHELL_RUNTIME_HPP
#define SOSOS_SHELL_RUNTIME_HPP
#include "sosos/shell.hpp"
namespace sosos::shell {
inline constexpr uint32_t kMaxPathBytes=128U;
enum class Builtin:uint8_t { Help,Ls,Cd,Cat,Mkdir,Write,Run,Ps,Pwd,Echo,Remove,Touch,Clear,Version,True,False,Set,Unset,Environment,Unknown };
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
 bool(*remove)(void*,const char*) noexcept;
 bool(*create_file)(void*,const char*) noexcept;
};
inline constexpr uint32_t kMaxVariables=8U,kVariableNameBytes=16U,kVariableValueBytes=48U;
struct Variable { char name[kVariableNameBytes];char value[kVariableValueBytes]; };
struct Session { char cwd[kMaxPathBytes];Variable variables[kMaxVariables]; };
inline bool equal_name(const char* a,const char* b) noexcept {
 if(a==nullptr||b==nullptr)return false;uint32_t i=0U;while(a[i]!='\0'&&b[i]!='\0'){char x=a[i],y=b[i];if(x>='A'&&x<='Z')x=static_cast<char>(x-'A'+'a');if(y>='A'&&y<='Z')y=static_cast<char>(y-'A'+'a');if(x!=y)return false;++i;}return a[i]==b[i];
}
inline Builtin identify(const char* name) noexcept {
 if(equal_name(name,"help"))return Builtin::Help;
 if(equal_name(name,"ls")||equal_name(name,"dir"))return Builtin::Ls;
 if(equal_name(name,"cd"))return Builtin::Cd;
 if(equal_name(name,"cat")||equal_name(name,"type"))return Builtin::Cat;
 if(equal_name(name,"mkdir")||equal_name(name,"md"))return Builtin::Mkdir;
 if(equal_name(name,"write"))return Builtin::Write;
 if(equal_name(name,"run")||equal_name(name,"start"))return Builtin::Run;
 if(equal_name(name,"ps")||equal_name(name,"tasklist"))return Builtin::Ps;
 if(equal_name(name,"pwd")||equal_name(name,"cd."))return Builtin::Pwd;
 if(equal_name(name,"echo"))return Builtin::Echo;
 if(equal_name(name,"rm")||equal_name(name,"del")||equal_name(name,"erase")||equal_name(name,"rmdir")||equal_name(name,"rd"))return Builtin::Remove;
 if(equal_name(name,"touch"))return Builtin::Touch;
 if(equal_name(name,"clear")||equal_name(name,"cls"))return Builtin::Clear;
 if(equal_name(name,"ver")||equal_name(name,"version"))return Builtin::Version;
 if(equal_name(name,"true"))return Builtin::True;
 if(equal_name(name,"false"))return Builtin::False;\n if(equal_name(name,"set"))return Builtin::Set;\n if(equal_name(name,"unset"))return Builtin::Unset;\n if(equal_name(name,"env"))return Builtin::Environment;
 return Builtin::Unknown;
}
inline bool valid_session(const Session& session) noexcept {
 if(session.cwd[0]!='/')return false;
 for(uint32_t i=0U;i<kMaxPathBytes;++i)if(session.cwd[i]=='\0')return i!=0U;
 return false;
}
inline bool valid_variable_name(const char* name,uint32_t* length) noexcept {
 if(name==nullptr||length==nullptr)return false;uint32_t n=0U;
 for(;name[n]!='\\0';++n){const char c=name[n];if(n==0U? !((c>='A'&&c<='Z')||(c>='a'&&c<='z')||c=='_') :
   !((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return false;
  if(n+1U>=kVariableNameBytes)return false;
 }
 if(n==0U)return false;*length=n;return true;
}
inline int32_t variable_index(const Session& session,const char* name,uint32_t length) noexcept {
 for(uint32_t i=0U;i<kMaxVariables;++i){uint32_t n=0U;while(n<kVariableNameBytes&&session.variables[i].name[n]!='\\0')++n;
  if(n!=length)continue;uint32_t j=0U;while(j<n&&session.variables[i].name[j]==name[j])++j;if(j==n)return static_cast<int32_t>(i);}
 return -1;
}
inline bool set_variable(Session* session,const char* name,const char* value) noexcept {
 if(session==nullptr||value==nullptr)return false;uint32_t name_length=0U;
 if(!valid_variable_name(name,&name_length))return false;
 uint32_t value_length=0U;while(value_length<kVariableValueBytes&&value[value_length]!='\\0')++value_length;
 if(value_length>=kVariableValueBytes)return false;
 int32_t slot=variable_index(*session,name,name_length);
 if(slot<0){for(uint32_t i=0U;i<kMaxVariables;++i)if(session->variables[i].name[0]=='\\0'){slot=static_cast<int32_t>(i);break;}}
 if(slot<0)return false;Variable& target=session->variables[static_cast<uint32_t>(slot)];
 for(uint32_t i=0U;i<kVariableNameBytes;++i)target.name[i]='\\0';
 for(uint32_t i=0U;i<kVariableValueBytes;++i)target.value[i]='\\0';
 for(uint32_t i=0U;i<name_length;++i)target.name[i]=name[i];
 for(uint32_t i=0U;i<value_length;++i)target.value[i]=value[i];
 return true;
}
inline bool unset_variable(Session* session,const char* name) noexcept {
 if(session==nullptr||name==nullptr)return false;uint32_t length=0U;
 if(!valid_variable_name(name,&length))return false;const int32_t index=variable_index(*session,name,length);
 if(index<0)return false;session->variables[static_cast<uint32_t>(index)]={};return true;
}
inline Error expand_variables(const char* input,const Session& session,char* output,uint32_t capacity) noexcept {
 if(input==nullptr||output==nullptr||capacity==0U)return Error::Empty;
 uint32_t out=0U;char quote='\\0';
 for(uint32_t i=0U;input[i]!='\\0';){
  const char c=input[i];
  if(c=='\\\\'&&input[i+1U]!='\\0'){if(out+1U>=capacity)return Error::LineTooLong;output[out++]=c;output[out++]=input[i+1U];i+=2U;continue;}
  if(c=='\\''||c=='"'){if(quote=='\\0')quote=c;else if(quote==c)quote='\\0';if(out+1U>=capacity)return Error::LineTooLong;output[out++]=c;++i;continue;}
  uint32_t start=0U,end=0U;
  if(quote!='\\''&&c=='
 if(session==nullptr||ops.context==nullptr||!valid_session(*session))return Error::InvalidPath;
 char expanded[kMaxLine+1U]{};const Error expansion=expand_variables(line,*session,expanded,sizeof(expanded));if(expansion!=Error::None)return expansion;
 Command command;const Error parsed=parse(expanded,&command);if(parsed!=Error::None)return parsed;
 const Builtin command_id=identify(command.argv[0]);char path[kMaxPathBytes];
 switch(command_id){
 case Builtin::Help:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return ops.print(ops.context,"help ls cd cat mkdir write run ps pwd echo rm rmdir touch clear ver true false set unset env")?Error::None:Error::InvalidPath;
 case Builtin::Ps:
  if(command.argc!=1U||ops.process_list==nullptr)return Error::InvalidPath;
  return ops.process_list(ops.context)?Error::None:Error::NotFound;
 case Builtin::Pwd:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return ops.print(ops.context,session->cwd)?Error::None:Error::NotFound;
 case Builtin::Echo:{
  if(ops.print==nullptr)return Error::InvalidPath;
  char output[kMaxArguments*(kMaxArgument+1U)]{};uint32_t used=0U;
  for(uint32_t arg=1U;arg<command.argc;++arg){
   if(arg>1U)output[used++]=' ';
   for(uint32_t j=0U;command.argv[arg][j]!='\0';++j){
    if(used+1U>=sizeof(output))return Error::ArgumentTooLong;
    output[used++]=command.argv[arg][j];
   }
  }
  output[used]='\0';
  return ops.print(ops.context,output)?Error::None:Error::NotFound;
 }
 case Builtin::Ls:
  if(command.argc>2U||ops.list==nullptr)return Error::InvalidPath;
  if(command.argc==1U){uint32_t i=0U;while(i<kMaxPathBytes-1U&&session->cwd[i]!='\0'){path[i]=session->cwd[i];++i;}path[i]='\0';}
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
 case Builtin::Remove:
  if(command.argc!=2U||ops.remove==nullptr||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.remove(ops.context,path)?Error::None:Error::NotFound;
 case Builtin::Touch:
  if(command.argc!=2U||ops.create_file==nullptr||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.create_file(ops.context,path)?Error::None:Error::NotFound;
 case Builtin::Clear:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return ops.print(ops.context,"CLEAR")?Error::None:Error::NotFound;
 case Builtin::Version:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return ops.print(ops.context,"SOSOS CSH/STU 0.2")?Error::None:Error::NotFound;
 case Builtin::True:return command.argc==1U?Error::None:Error::InvalidPath;
 case Builtin::False:return command.argc==1U?Error::NotFound:Error::InvalidPath;
 case Builtin::Set:case Builtin::Environment:{
  if(command.argc==1U){if(ops.print==nullptr)return Error::InvalidPath;
   for(uint32_t i=0U;i<kMaxVariables;++i)if(session->variables[i].name[0]!='\\0'){
    char entry[kVariableNameBytes+kVariableValueBytes+2U]{};uint32_t n=0U;
    for(uint32_t j=0U;session->variables[i].name[j]!='\\0';++j)entry[n++]=session->variables[i].name[j];
    entry[n++]='=';for(uint32_t j=0U;session->variables[i].value[j]!='\\0';++j)entry[n++]=session->variables[i].value[j];
    entry[n]='\\0';if(!ops.print(ops.context,entry))return Error::NotFound;
   }return Error::None;
  }
  if(command.argc==2U){char name[kVariableNameBytes]{};char value[kVariableValueBytes]{};uint32_t split=0U;
   while(command.argv[1][split]!='\\0'&&command.argv[1][split]!='=')++split;
   if(command.argv[1][split]!='='||split==0U||split>=sizeof(name))return Error::InvalidPath;
   for(uint32_t i=0U;i<split;++i)name[i]=command.argv[1][i];
   uint32_t n=0U;for(uint32_t i=split+1U;command.argv[1][i]!='\\0'&&n+1U<sizeof(value);++i)value[n++]=command.argv[1][i];
   if(command.argv[1][split+1U+n]!='\\0')return Error::ArgumentTooLong;
   return set_variable(session,name,value)?Error::None:Error::InvalidPath;
  }
  if(command.argc==3U)return set_variable(session,command.argv[1],command.argv[2])?Error::None:Error::InvalidPath;
  return Error::InvalidPath;
 }
 case Builtin::Unset:
  return command.argc==2U&&unset_variable(session,command.argv[1])?Error::None:Error::InvalidPath;
 case Builtin::Unknown:return Error::UnknownCommand;
 }
 return Error::Empty;
}
inline Error execute_program(const char* line,Session* session,
                             const Operations& ops) noexcept {
 Program program{};
 const Error parsed=parse_program(line,&program);
 if(parsed!=Error::None)return parsed;
 Error previous=Error::None;
 for(uint32_t i=0U;i<program.count;++i){
  const ProgramCommand& command=program.commands[i];
  const bool should_run=command.connector==Connector::Always||
      (command.connector==Connector::OnSuccess&&previous==Error::None)||
      (command.connector==Connector::OnFailure&&previous!=Error::None);
  if(!should_run)continue;
  previous=execute(command.line,session,ops);
 }
 return previous;
}
}
#endif
){
   if(input[i+1U]=='{'){start=i+2U;end=start;while(input[end]!='\\0'&&input[end]!='}')++end;if(input[end]!='}')return Error::InvalidPath;i=end+1U;}
   else{start=i+1U;end=start;while((input[end]>='A'&&input[end]<='Z')||(input[end]>='a'&&input[end]<='z')||(input[end]>='0'&&input[end]<='9')||input[end]=='_')++end;if(end==start){if(out+1U>=capacity)return Error::LineTooLong;output[out++]=input[i++];continue;}i=end;}
  }else if(quote!='\\''&&c=='%'){
   start=i+1U;end=start;while(input[end]!='\\0'&&input[end]!='%')++end;if(input[end]!='%'){if(out+1U>=capacity)return Error::LineTooLong;output[out++]=input[i++];continue;}i=end+1U;
  }else{if(out+1U>=capacity)return Error::LineTooLong;output[out++]=input[i++];continue;}
  const uint32_t name_length=end-start;const int32_t index=variable_index(session,input+start,name_length);
  if(index>=0){const char* value=session.variables[static_cast<uint32_t>(index)].value;for(uint32_t j=0U;value[j]!='\\0';++j){if(out+1U>=capacity)return Error::LineTooLong;output[out++]=value[j];}}
 }
 output[out]='\\0';return Error::None;
}
inline Error execute(const char* line,Session* session,const Operations& ops) noexcept {
 if(session==nullptr||ops.context==nullptr||!valid_session(*session))return Error::InvalidPath;
 Command command;const Error parsed=parse(line,&command);if(parsed!=Error::None)return parsed;
 const Builtin command_id=identify(command.argv[0]);char path[kMaxPathBytes];
 switch(command_id){
 case Builtin::Help:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return ops.print(ops.context,"help ls cd cat mkdir write run ps pwd echo rm rmdir touch clear ver true false")?Error::None:Error::InvalidPath;
 case Builtin::Ps:
  if(command.argc!=1U||ops.process_list==nullptr)return Error::InvalidPath;
  return ops.process_list(ops.context)?Error::None:Error::NotFound;
 case Builtin::Pwd:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return ops.print(ops.context,session->cwd)?Error::None:Error::NotFound;
 case Builtin::Echo:{
  if(ops.print==nullptr)return Error::InvalidPath;
  char output[kMaxArguments*(kMaxArgument+1U)]{};uint32_t used=0U;
  for(uint32_t arg=1U;arg<command.argc;++arg){
   if(arg>1U)output[used++]=' ';
   for(uint32_t j=0U;command.argv[arg][j]!='\0';++j){
    if(used+1U>=sizeof(output))return Error::ArgumentTooLong;
    output[used++]=command.argv[arg][j];
   }
  }
  output[used]='\0';
  return ops.print(ops.context,output)?Error::None:Error::NotFound;
 }
 case Builtin::Ls:
  if(command.argc>2U||ops.list==nullptr)return Error::InvalidPath;
  if(command.argc==1U){uint32_t i=0U;while(i<kMaxPathBytes-1U&&session->cwd[i]!='\0'){path[i]=session->cwd[i];++i;}path[i]='\0';}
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
 case Builtin::Remove:
  if(command.argc!=2U||ops.remove==nullptr||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.remove(ops.context,path)?Error::None:Error::NotFound;
 case Builtin::Touch:
  if(command.argc!=2U||ops.create_file==nullptr||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.create_file(ops.context,path)?Error::None:Error::NotFound;
 case Builtin::Clear:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return ops.print(ops.context,"CLEAR")?Error::None:Error::NotFound;
 case Builtin::Version:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return ops.print(ops.context,"SOSOS CSH/STU 0.2")?Error::None:Error::NotFound;
 case Builtin::True:return command.argc==1U?Error::None:Error::InvalidPath;
 case Builtin::False:return command.argc==1U?Error::NotFound:Error::InvalidPath;
 case Builtin::Unknown:return Error::UnknownCommand;
 }
 return Error::Empty;
}
inline Error execute_program(const char* line,Session* session,
                             const Operations& ops) noexcept {
 Program program{};
 const Error parsed=parse_program(line,&program);
 if(parsed!=Error::None)return parsed;
 Error previous=Error::None;
 for(uint32_t i=0U;i<program.count;++i){
  const ProgramCommand& command=program.commands[i];
  const bool should_run=command.connector==Connector::Always||
      (command.connector==Connector::OnSuccess&&previous==Error::None)||
      (command.connector==Connector::OnFailure&&previous!=Error::None);
  if(!should_run)continue;
  previous=execute(command.line,session,ops);
 }
 return previous;
}
}
#endif
