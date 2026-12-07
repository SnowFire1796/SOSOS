#ifndef SOSOS_SHELL_RUNTIME_HPP
#define SOSOS_SHELL_RUNTIME_HPP
#include "sosos/shell.hpp"
namespace sosos::shell {
inline constexpr uint32_t kMaxPathBytes=128U;
enum class Builtin:uint8_t { Help,Ls,Cd,Cat,Mkdir,Write,Run,Ps,Pwd,Echo,Remove,Touch,Copy,Move,Grep,Wc,Clear,Version,True,False,Set,Unset,Environment,Source,Unknown };
struct Session;struct Operations;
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
 bool(*source)(void*,const char*,Session*,const Operations*) noexcept;
 bool(*copy)(void*,const char*,const char*) noexcept;
 bool(*move)(void*,const char*,const char*) noexcept;
 bool(*read_text)(void*,const char*,char*,uint32_t,uint32_t*) noexcept;
 bool(*append_text)(void*,const char*,const char*) noexcept;
};
inline constexpr uint32_t kMaxVariables=8U,kVariableNameBytes=16U,kVariableValueBytes=48U;
struct Variable { char name[kVariableNameBytes];char value[kVariableValueBytes]; };
struct Session { char cwd[kMaxPathBytes];Variable variables[kMaxVariables];uint32_t script_depth;char input[2049U];uint32_t input_size;char output[2049U];uint32_t output_size;uint8_t capture_output; };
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
 if(equal_name(name,"cp")||equal_name(name,"copy"))return Builtin::Copy;
 if(equal_name(name,"mv")||equal_name(name,"move"))return Builtin::Move;
 if(equal_name(name,"grep")||equal_name(name,"findstr"))return Builtin::Grep;
 if(equal_name(name,"wc"))return Builtin::Wc;
 if(equal_name(name,"clear")||equal_name(name,"cls"))return Builtin::Clear;
 if(equal_name(name,"ver")||equal_name(name,"version"))return Builtin::Version;
 if(equal_name(name,"true"))return Builtin::True;
 if(equal_name(name,"false"))return Builtin::False;
 if(equal_name(name,"set"))return Builtin::Set;
 if(equal_name(name,"unset"))return Builtin::Unset;
 if(equal_name(name,"env")||equal_name(name,"export"))return Builtin::Environment;
 if(equal_name(name,"source")||equal_name(name,"."))return Builtin::Source;
 return Builtin::Unknown;
}
inline bool emit_raw(Session* session,const Operations& ops,const char* bytes,uint32_t length) noexcept {
 if(session==nullptr||bytes==nullptr||length>=sizeof(session->output))return false;
 if(session->capture_output==0U){
  char temporary[2049U]{};for(uint32_t i=0U;i<length;++i)temporary[i]=bytes[i];
  return ops.print!=nullptr&&ops.print(ops.context,temporary);
 }
 if(session->output_size>=sizeof(session->output)||length>sizeof(session->output)-1U-session->output_size)return false;
 for(uint32_t i=0U;i<length;++i)session->output[session->output_size+i]=bytes[i];
 session->output_size+=length;session->output[session->output_size]='\0';return true;
}
inline bool emit_line(Session* session,const Operations& ops,const char* text) noexcept {
 if(session==nullptr||text==nullptr)return false;
 if(session->capture_output==0U)return ops.print!=nullptr&&ops.print(ops.context,text);
 uint32_t length=0U;while(text[length]!='\0')++length;
 return emit_raw(session,ops,text,length)&&emit_raw(session,ops,"\n",1U);
}
inline bool valid_session(const Session& session) noexcept {
 if(session.cwd[0]!='/')return false;
 for(uint32_t i=0U;i<kMaxPathBytes;++i)if(session.cwd[i]=='\0')return i!=0U;
 return false;
}
inline bool valid_variable_name(const char* name,uint32_t* length) noexcept {
 if(name==nullptr||length==nullptr)return false;
 uint32_t n=0U;
 for(;name[n]!='\0';++n){
  const char ch=name[n];
  const bool first=(ch>='A'&&ch<='Z')||(ch>='a'&&ch<='z')||ch=='_';
  const bool rest=first||(ch>='0'&&ch<='9');
  if((n==0U&&!first)||(n!=0U&&!rest)||n+1U>=kVariableNameBytes)return false;
 }
 if(n==0U)return false;
 *length=n;return true;
}
inline int32_t variable_index(const Session& session,const char* name,uint32_t length) noexcept {
 for(uint32_t i=0U;i<kMaxVariables;++i){
  uint32_t n=0U;
  while(n<kVariableNameBytes&&session.variables[i].name[n]!='\0')++n;
  if(n!=length)continue;
  uint32_t j=0U;while(j<n&&session.variables[i].name[j]==name[j])++j;
  if(j==n)return static_cast<int32_t>(i);
 }
 return -1;
}
inline bool set_variable(Session* session,const char* name,const char* value) noexcept {
 if(session==nullptr||value==nullptr)return false;
 uint32_t name_length=0U;
 if(!valid_variable_name(name,&name_length))return false;
 uint32_t value_length=0U;
 while(value_length<kVariableValueBytes&&value[value_length]!='\0')++value_length;
 if(value_length>=kVariableValueBytes)return false;
 int32_t slot=variable_index(*session,name,name_length);
 if(slot<0){
  for(uint32_t i=0U;i<kMaxVariables;++i)
   if(session->variables[i].name[0]=='\0'){slot=static_cast<int32_t>(i);break;}
 }
 if(slot<0)return false;
 Variable& target=session->variables[static_cast<uint32_t>(slot)];
 for(uint32_t i=0U;i<kVariableNameBytes;++i)target.name[i]='\0';
 for(uint32_t i=0U;i<kVariableValueBytes;++i)target.value[i]='\0';
 for(uint32_t i=0U;i<name_length;++i)target.name[i]=name[i];
 for(uint32_t i=0U;i<value_length;++i)target.value[i]=value[i];
 return true;
}
inline bool unset_variable(Session* session,const char* name) noexcept {
 if(session==nullptr||name==nullptr)return false;
 uint32_t length=0U;
 if(!valid_variable_name(name,&length))return false;
 const int32_t index=variable_index(*session,name,length);
 if(index<0)return false;
 session->variables[static_cast<uint32_t>(index)]={};
 return true;
}
inline Error expand_variables(const char* input,const Session& session,char* output,uint32_t capacity) noexcept {
 if(input==nullptr||output==nullptr||capacity==0U)return Error::Empty;
 uint32_t out=0U;char quote='\0';
 for(uint32_t i=0U;input[i]!='\0';){
  const char ch=input[i];
  if(ch=='\\'&&input[i+1U]!='\0'){
   if(out+2U>=capacity)return Error::LineTooLong;
   output[out++]=ch;output[out++]=input[i+1U];i+=2U;continue;
  }
  if(ch=='\''||ch=='"'){
   if(quote=='\0')quote=ch;else if(quote==ch)quote='\0';
   if(out+1U>=capacity)return Error::LineTooLong;
   output[out++]=ch;++i;continue;
  }
  uint32_t first=0U,last=0U;
  if(quote!='\''&&ch=='$'){
   if(input[i+1U]=='{'){
    first=i+2U;last=first;
    while(input[last]!='\0'&&input[last]!='}')++last;
    if(input[last]!='}')return Error::InvalidPath;
    i=last+1U;
   }else{
    first=i+1U;last=first;
    while((input[last]>='A'&&input[last]<='Z')||(input[last]>='a'&&input[last]<='z')||
          (input[last]>='0'&&input[last]<='9')||input[last]=='_')++last;
    if(last==first){if(out+1U>=capacity)return Error::LineTooLong;output[out++]=input[i++];continue;}
    i=last;
   }
  }else if(quote!='\''&&ch=='%'){
   first=i+1U;last=first;
   while(input[last]!='\0'&&input[last]!='%')++last;
   if(input[last]!='%'){if(out+1U>=capacity)return Error::LineTooLong;output[out++]=input[i++];continue;}
   i=last+1U;
  }else{
   if(out+1U>=capacity)return Error::LineTooLong;
   output[out++]=input[i++];continue;
  }
  const int32_t index=variable_index(session,input+first,last-first);
  if(index>=0){
   const char* value=session.variables[static_cast<uint32_t>(index)].value;
   for(uint32_t j=0U;value[j]!='\0';++j){
    if(out+1U>=capacity)return Error::LineTooLong;
    output[out++]=value[j];
   }
  }
 }
 output[out]='\0';return Error::None;
}
inline Error execute(const char* line,Session* session,const Operations& ops) noexcept {
 if(session==nullptr||ops.context==nullptr||!valid_session(*session))return Error::InvalidPath;
 char expanded[kMaxLine+1U]{};const Error expansion=expand_variables(line,*session,expanded,sizeof(expanded));if(expansion!=Error::None)return expansion;
 Command command;const Error parsed=parse(expanded,&command);if(parsed!=Error::None)return parsed;
 const Builtin command_id=identify(command.argv[0]);char path[kMaxPathBytes];
 switch(command_id){
 case Builtin::Help:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  if(!emit_line(session,ops,"help ls cd cat mkdir write run ps pwd echo rm rmdir touch cp/copy mv/move"))return Error::InvalidPath;
  return emit_line(session,ops,"grep/findstr wc clear ver true false set unset env export source | ; && || < > >>")?Error::None:Error::InvalidPath;
 case Builtin::Ps:
  if(command.argc!=1U||ops.process_list==nullptr)return Error::InvalidPath;
  if(session->capture_output!=0U)return Error::UnsupportedOperator;
  return ops.process_list(ops.context)?Error::None:Error::NotFound;
 case Builtin::Pwd:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return emit_line(session,ops,session->cwd)?Error::None:Error::NotFound;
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
  return emit_line(session,ops,output)?Error::None:Error::NotFound;
 }
 case Builtin::Ls:
  if(command.argc>2U||ops.list==nullptr)return Error::InvalidPath;
  if(session->capture_output!=0U)return Error::UnsupportedOperator;
  if(command.argc==1U){uint32_t i=0U;while(i<kMaxPathBytes-1U&&session->cwd[i]!='\0'){path[i]=session->cwd[i];++i;}path[i]='\0';}
  else if(normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  return ops.list(ops.context,path)?Error::None:Error::NotFound;
 case Builtin::Cd:{
  if(command.argc!=2U||ops.is_directory==nullptr)return Error::InvalidPath;
  if(normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  if(!ops.is_directory(ops.context,path))return Error::NotFound;
  uint32_t i=0U;while(i<kMaxPathBytes-1U&&path[i]!='\0'){session->cwd[i]=path[i];++i;}session->cwd[i]='\0';for(++i;i<kMaxPathBytes;++i)session->cwd[i]='\0';return Error::None;
 }
 case Builtin::Cat:{
  if(command.argc==1U||(command.argc==2U&&equal_name(command.argv[1],"-")))
   return emit_raw(session,ops,session->input,session->input_size)?Error::None:Error::NotFound;
  if(command.argc!=2U)return Error::InvalidPath;
  if(normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  if(ops.read_text!=nullptr){
   char contents[2049U]{};uint32_t length=0U;
   if(ops.read_text(ops.context,path,contents,sizeof(contents),&length)&&length<sizeof(contents))
    return emit_raw(session,ops,contents,length)?Error::None:Error::NotFound;
   if(session->capture_output!=0U)return Error::ArgumentTooLong;
  }
  return ops.cat!=nullptr&&ops.cat(ops.context,path)?Error::None:Error::NotFound;
 }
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

 case Builtin::Grep:{
  if((command.argc!=2U&&command.argc!=3U)||ops.print==nullptr)return Error::InvalidPath;
  char contents[2049U]{};uint32_t length=0U;
  if(command.argc==3U){
   if(ops.read_text==nullptr||normalize_path(command.argv[2],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
   if(!ops.read_text(ops.context,path,contents,sizeof(contents),&length)||length>=sizeof(contents))return Error::NotFound;
  }else{
   if(session->input_size>=sizeof(session->input))return Error::InvalidPath;
   length=session->input_size;for(uint32_t i=0U;i<length;++i)contents[i]=session->input[i];
  }
  const bool insensitive=equal_name(command.argv[0],"findstr");
  const char* pattern=command.argv[1];uint32_t pattern_length=0U;
  while(pattern[pattern_length]!='\0')++pattern_length;
  if(pattern_length==0U)return Error::InvalidPath;
  bool matched=false;uint32_t start=0U;
  for(uint32_t i=0U;i<=length;++i){
   if(i!=length&&contents[i]!='\n'&&contents[i]!='\r')continue;
   const uint32_t line_length=i-start;
   if(line_length>=kMaxLine)return Error::LineTooLong;
   bool found=false;
   if(pattern_length<=line_length){
    for(uint32_t at=0U;at+pattern_length<=line_length&&!found;++at){
     uint32_t j=0U;
     for(;j<pattern_length;++j){
      char a=contents[start+at+j],b=pattern[j];
      if(insensitive){if(a>='A'&&a<='Z')a=static_cast<char>(a-'A'+'a');if(b>='A'&&b<='Z')b=static_cast<char>(b-'A'+'a');}
      if(a!=b)break;
     }
     found=j==pattern_length;
    }
   }
   if(found){
    char matched_line[kMaxLine]{};for(uint32_t j=0U;j<line_length;++j)matched_line[j]=contents[start+j];
    if(!emit_line(session,ops,matched_line))return Error::NotFound;
    matched=true;
   }
   start=i+1U;
  }
  return matched?Error::None:Error::NotFound;
 }
 case Builtin::Wc:{
  if((command.argc!=1U&&command.argc!=2U)||ops.print==nullptr)return Error::InvalidPath;
  char contents[2049U]{};uint32_t length=0U;
  if(command.argc==2U){
   if(ops.read_text==nullptr||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
   if(!ops.read_text(ops.context,path,contents,sizeof(contents),&length)||length>=sizeof(contents))return Error::NotFound;
  }else{
   if(session->input_size>=sizeof(session->input))return Error::InvalidPath;
   length=session->input_size;for(uint32_t i=0U;i<length;++i)contents[i]=session->input[i];
  }
  uint32_t lines=0U,words=0U;bool in_word=false;
  for(uint32_t i=0U;i<length;++i){
   const char ch=contents[i];if(ch=='\n')++lines;
   const bool whitespace=ch==' '||ch=='\t'||ch=='\r'||ch=='\n';
   if(!whitespace&&!in_word){++words;in_word=true;}else if(whitespace)in_word=false;
  }
  if(length!=0U&&contents[length-1U]!='\n')++lines;
  char output[40U]{};uint32_t used=0U;
  const uint32_t values[3U]={lines,words,length};
  for(uint32_t value_index=0U;value_index<3U;++value_index){
   if(value_index!=0U)output[used++]=' ';
   char digits[10U]{};uint32_t count=0U,value=values[value_index];
   do{digits[count++]=static_cast<char>('0'+(value%10U));value/=10U;}while(value!=0U&&count<sizeof(digits));
   while(count!=0U)output[used++]=digits[--count];
  }
  output[used]='\0';return emit_line(session,ops,output)?Error::None:Error::NotFound;
 }
 case Builtin::Copy:case Builtin::Move:{
  if(command.argc!=3U||normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  char destination[kMaxPathBytes]{};
  if(normalize_path(command.argv[2],session->cwd,destination,sizeof(destination))!=Error::None)return Error::InvalidPath;
  const auto operation=command_id==Builtin::Copy?ops.copy:ops.move;
  return operation!=nullptr&&operation(ops.context,path,destination)?Error::None:Error::NotFound;
 }
 case Builtin::Clear:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return emit_line(session,ops,"CLEAR")?Error::None:Error::NotFound;
 case Builtin::Version:
  if(command.argc!=1U||ops.print==nullptr)return Error::InvalidPath;
  return emit_line(session,ops,"SOSOS CSH/STU 0.2")?Error::None:Error::NotFound;
 case Builtin::True:return command.argc==1U?Error::None:Error::InvalidPath;
 case Builtin::False:return command.argc==1U?Error::NotFound:Error::InvalidPath;
 case Builtin::Set:case Builtin::Environment:{
  if(command.argc==1U){
   if(ops.print==nullptr)return Error::InvalidPath;
   for(uint32_t i=0U;i<kMaxVariables;++i)if(session->variables[i].name[0]!='\0'){
    char entry[kVariableNameBytes+kVariableValueBytes+2U]{};uint32_t n=0U;
    for(uint32_t j=0U;session->variables[i].name[j]!='\0';++j)entry[n++]=session->variables[i].name[j];
    entry[n++]='=';
    for(uint32_t j=0U;session->variables[i].value[j]!='\0';++j)entry[n++]=session->variables[i].value[j];
    entry[n]='\0';if(!emit_line(session,ops,entry))return Error::NotFound;
   }
   return Error::None;
  }
  if(command.argc==2U){
   char name[kVariableNameBytes]{},value[kVariableValueBytes]{};uint32_t split=0U;
   while(command.argv[1][split]!='\0'&&command.argv[1][split]!='=')++split;
   if(command.argv[1][split]!='='||split==0U||split>=sizeof(name))return Error::InvalidPath;
   for(uint32_t i=0U;i<split;++i)name[i]=command.argv[1][i];
   uint32_t n=0U;
   for(uint32_t i=split+1U;command.argv[1][i]!='\0';++i){
    if(n+1U>=sizeof(value))return Error::ArgumentTooLong;
    value[n++]=command.argv[1][i];
   }
   return set_variable(session,name,value)?Error::None:Error::InvalidPath;
  }
  if(command.argc==3U)return set_variable(session,command.argv[1],command.argv[2])?Error::None:Error::InvalidPath;
  return Error::InvalidPath;
 }
 case Builtin::Unset:
  return command.argc==2U&&unset_variable(session,command.argv[1])?Error::None:Error::InvalidPath;
 case Builtin::Source:{
  if(command.argc!=2U||ops.source==nullptr||
     normalize_path(command.argv[1],session->cwd,path,sizeof(path))!=Error::None)
   return Error::InvalidPath;
  return ops.source(ops.context,path,session,&ops)?Error::None:Error::NotFound;
 }
 case Builtin::Unknown:return Error::UnknownCommand;
 }
 return Error::Empty;
}

struct CompoundStage { char line[kMaxLine+1U]; };
struct CompoundSyntax {
 uint32_t count;CompoundStage stages[4U];
 char input_path[kMaxPathBytes];char output_path[kMaxPathBytes];
 uint32_t output_stage;uint8_t has_input;uint8_t has_output;uint8_t append_output;uint8_t has_operator;
};
inline Error parse_compound(const char* line,CompoundSyntax* syntax) noexcept {
 if(line==nullptr||syntax==nullptr)return Error::Empty;
 uint32_t length=0U;while(line[length]!='\0'&&length<=kMaxLine)++length;
 if(length>kMaxLine)return Error::LineTooLong;
 *syntax={};char quote='\0';uint32_t used=0U;
 auto finish_stage=[&]() noexcept -> Error {
  if(syntax->count>=4U)return Error::TooManyCommands;
  while(used!=0U&&(syntax->stages[syntax->count].line[used-1U]==' '||
        syntax->stages[syntax->count].line[used-1U]=='\t'))--used;
  uint32_t first=0U;while(first<used&&(syntax->stages[syntax->count].line[first]==' '||
        syntax->stages[syntax->count].line[first]=='\t'))++first;
  if(first==used||syntax->count>=4U)return Error::Empty;
  if(first!=0U){for(uint32_t i=first;i<used;++i)syntax->stages[syntax->count].line[i-first]=syntax->stages[syntax->count].line[i];used-=first;}
  syntax->stages[syntax->count].line[used]='\0';
  Command parsed{};const Error status=parse(syntax->stages[syntax->count].line,&parsed);
  if(status!=Error::None)return status;
  ++syntax->count;used=0U;return Error::None;
 };
 for(uint32_t pos=0U;pos<length;){
  if(syntax->count>=4U)return Error::TooManyCommands;
  const char current=line[pos];
  if(current=='\\'&&pos+1U<length){
   if(used+2U>=sizeof(syntax->stages[0].line))return Error::LineTooLong;
   syntax->stages[syntax->count].line[used++]=current;
   syntax->stages[syntax->count].line[used++]=line[pos+1U];pos+=2U;continue;
  }
  if(quote!='\0'){
   if(used+1U>=sizeof(syntax->stages[0].line))return Error::LineTooLong;
   syntax->stages[syntax->count].line[used++]=current;
   if(current==quote)quote='\0';++pos;continue;
  }
  if(current=='\''||current=='"'){
   quote=current;if(used+1U>=sizeof(syntax->stages[0].line))return Error::LineTooLong;
   syntax->stages[syntax->count].line[used++]=current;++pos;continue;
  }
  if(current=='|'){
   syntax->has_operator=1U;
   const Error status=finish_stage();if(status!=Error::None)return status;
   ++pos;if(pos<length&&line[pos]=='|')return Error::UnsupportedOperator;
   continue;
  }
  if(current=='<'||current=='>'){
   syntax->has_operator=1U;
   const bool input=current=='<';
   if((input&&syntax->has_input!=0U)||(!input&&syntax->has_output!=0U))return Error::UnsupportedOperator;
   bool append=false;if(!input&&pos+1U<length&&line[pos+1U]=='>'){append=true;++pos;}
   ++pos;while(pos<length&&(line[pos]==' '||line[pos]=='\t'))++pos;
   if(pos>=length)return Error::Empty;
   char target[kMaxPathBytes]{};uint32_t target_size=0U;char target_quote='\0';
   if(line[pos]=='\''||line[pos]=='"')target_quote=line[pos++];
   while(pos<length){
    const char ch=line[pos];
    if(target_quote!='\0'){if(ch==target_quote){++pos;target_quote='\0';break;}}
    else if(ch==' '||ch=='\t'||ch=='|'||ch=='<'||ch=='>')break;
    if(target_size+1U>=sizeof(target))return Error::InvalidPath;
    target[target_size++]=ch;++pos;
   }
   if(target_quote!='\0'||target_size==0U)return Error::InvalidPath;
   target[target_size]='\0';
   if(input){if(syntax->count!=0U)return Error::UnsupportedOperator;syntax->has_input=1U;for(uint32_t i=0U;i<=target_size;++i)syntax->input_path[i]=target[i];}
   else{syntax->has_output=1U;syntax->append_output=append?1U:0U;syntax->output_stage=syntax->count;for(uint32_t i=0U;i<=target_size;++i)syntax->output_path[i]=target[i];}
   continue;
  }
  if(used+1U>=sizeof(syntax->stages[0].line))return Error::LineTooLong;
  syntax->stages[syntax->count].line[used++]=current;++pos;
 }
 if(quote!='\0')return Error::UnterminatedQuote;
 const Error final_status=finish_stage();if(final_status!=Error::None)return final_status;
 if(syntax->has_output!=0U&&(syntax->count==0U||syntax->output_stage!=syntax->count-1U))return Error::UnsupportedOperator;
 return Error::None;
}
inline Error execute_compound(const char* line,Session* session,const Operations& ops) noexcept {
 CompoundSyntax syntax{};const Error parsed=parse_compound(line,&syntax);
 if(parsed!=Error::None)return parsed;
 if(syntax.has_operator==0U){if(session!=nullptr){session->input_size=0U;session->input[0]='\0';}return execute(line,session,ops);}
 if(session==nullptr||!valid_session(*session))return Error::InvalidPath;
 if(syntax.has_input!=0U){
  char expanded[kMaxPathBytes]{};const Error expansion=expand_variables(syntax.input_path,*session,expanded,sizeof(expanded));
  if(expansion!=Error::None)return expansion;
  char path[kMaxPathBytes]{};if(normalize_path(expanded,session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  if(ops.read_text==nullptr||!ops.read_text(ops.context,path,session->input,sizeof(session->input),&session->input_size)||
     session->input_size>=sizeof(session->input))return Error::NotFound;
 }else session->input_size=0U;
 const uint8_t previous_capture=session->capture_output;
 for(uint32_t stage=0U;stage<syntax.count;++stage){
  session->output_size=0U;session->output[0]='\0';session->capture_output=1U;
  const Error status=execute(syntax.stages[stage].line,session,ops);
  session->capture_output=previous_capture;
  if(status!=Error::None&&!(stage+1U<syntax.count&&status==Error::NotFound))return status;
  if(stage+1U<syntax.count){
   if(session->output_size>=sizeof(session->input))return Error::ArgumentTooLong;
   session->input_size=session->output_size;
   for(uint32_t i=0U;i<session->output_size;++i)session->input[i]=session->output[i];
   session->input[session->input_size]='\0';
  }
 }
 session->capture_output=previous_capture;
 if(syntax.has_output!=0U){
  char expanded[kMaxPathBytes]{};const Error expansion=expand_variables(syntax.output_path,*session,expanded,sizeof(expanded));
  if(expansion!=Error::None)return expansion;
  char path[kMaxPathBytes]{};if(normalize_path(expanded,session->cwd,path,sizeof(path))!=Error::None)return Error::InvalidPath;
  session->output[session->output_size]='\0';
  const bool saved=syntax.append_output!=0U?
   (ops.append_text!=nullptr&&ops.append_text(ops.context,path,session->output)):
   (ops.write!=nullptr&&ops.write(ops.context,path,session->output));
  return saved?Error::None:Error::NotFound;
 }
 if(ops.print==nullptr)return Error::InvalidPath;
 uint32_t start=0U;
 for(uint32_t i=0U;i<=session->output_size;++i){
  if(i!=session->output_size&&session->output[i]!='\n')continue;
  char output_line[kMaxLine+1U]{};const uint32_t bytes=i-start;
  if(bytes>kMaxLine)return Error::LineTooLong;
  for(uint32_t j=0U;j<bytes;++j)output_line[j]=session->output[start+j];
  if(bytes!=0U&&!ops.print(ops.context,output_line))return Error::NotFound;
  start=i+1U;
 }
 return Error::None;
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
  previous=execute_compound(command.line,session,ops);
 }
 return previous;
}
}
#endif
