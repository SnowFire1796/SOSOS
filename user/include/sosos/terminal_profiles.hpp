#ifndef SOSOS_USER_TERMINAL_PROFILES_HPP
#define SOSOS_USER_TERMINAL_PROFILES_HPP
#include <stdint.h>
namespace sosos::terminal {
enum class Mode : uint8_t { Unix, Command };
enum class Error : uint8_t { None, InvalidInput, LineTooLong, UnknownCommand, OutputTooSmall };
inline bool equal(const char* a,const char* b) noexcept {
 if(a==nullptr||b==nullptr)return false;uint32_t i=0U;
 while(a[i]!='\0'&&b[i]!='\0'){char x=a[i],y=b[i];if(x>='A'&&x<='Z')x=static_cast<char>(x-'A'+'a');if(y>='A'&&y<='Z')y=static_cast<char>(y-'A'+'a');if(x!=y)return false;++i;}return a[i]==b[i];
}
inline bool is_mode_command(const char* line,Mode* selected) noexcept {
 if(line==nullptr||selected==nullptr)return false;
 while(*line==' '||*line=='\t')++line;
 char word[8]{};uint32_t n=0U;
 while(*line!='\0'&&*line!=' '&&*line!='\t'&&n<sizeof(word)-1U)word[n++]=*line++;
 while(*line==' '||*line=='\t')++line;
 if(*line!='\0')return false;
 if(equal(word,"cmd")){*selected=Mode::Command;return true;}
 if(equal(word,"sh")||equal(word,"bash")){*selected=Mode::Unix;return true;}
 return false;
}
inline const char* mode_name(Mode mode) noexcept {
 return mode==Mode::Command?"Command Shell (CSH)":"SOSOS Terminal Utility (STU)";
}
inline Error format_prompt(Mode mode,const char* cwd,char* output,uint32_t capacity) noexcept {
 if(cwd==nullptr||output==nullptr||capacity<2U)return Error::InvalidInput;
 uint32_t out=0U;const char* prefix=mode==Mode::Command?"C:\\SOSOS":"SOSOS:";
 for(uint32_t i=0U;prefix[i]!='\0';++i){if(out+1U>=capacity)return Error::OutputTooSmall;output[out++]=prefix[i];}
 if(cwd[0]!='/'&&cwd[0]!='\0'){if(out+1U>=capacity)return Error::OutputTooSmall;output[out++]='/';}
 for(uint32_t i=0U;cwd[i]!='\0';++i){if(out+2U>=capacity)return Error::OutputTooSmall;output[out++]=(mode==Mode::Command&&cwd[i]=='/')?'\\':cwd[i];}
 const char* suffix=mode==Mode::Command?"> ":" $ ";
 for(uint32_t i=0U;suffix[i]!='\0';++i){if(out+1U>=capacity)return Error::OutputTooSmall;output[out++]=suffix[i];}
 output[out]='\0';return Error::None;
}
inline Error translate_single(const char* line,Mode mode,char* output,uint32_t capacity) noexcept {
 if(line==nullptr||output==nullptr||capacity<2U)return Error::InvalidInput;
 uint32_t length=0U;while(line[length]!='\0'){if(length>=127U)return Error::LineTooLong;++length;}
 uint32_t start=0U;while(line[start]==' '||line[start]=='\t')++start;
 if(line[start]=='\0'){output[0]='\0';return Error::None;}
 uint32_t end=start;char quote='\0';
 if(line[end]==39||line[end]=='"')quote=line[end++];
 while(line[end]!='\0'){if(quote!='\0'){if(line[end]==quote)break;}else if(line[end]==' '||line[end]=='\t')break;++end;}
 const uint32_t verb_start=quote!='\0'?start+1U:start;const uint32_t verb_len=end-verb_start;
 if(verb_len==0U||verb_len>16U)return Error::UnknownCommand;
 char verb[17]{};for(uint32_t i=0U;i<verb_len;++i)verb[i]=line[verb_start+i];
 const char* replacement=nullptr;
 if(mode==Mode::Command){
  if(equal(verb,"dir")||equal(verb,"ls"))replacement="ls";
  else if(equal(verb,"type")||equal(verb,"cat"))replacement="cat";
  else if(equal(verb,"md")||equal(verb,"mkdir"))replacement="mkdir";
  else if(equal(verb,"cd"))replacement="cd";
  else if(equal(verb,"help")||equal(verb,"?"))replacement="help";
  else if(equal(verb,"ps")||equal(verb,"tasklist"))replacement="ps";
  else if(equal(verb,"run")||equal(verb,"start"))replacement="run";
  else if(equal(verb,"findstr"))replacement="findstr";
  else if(equal(verb,"grep"))replacement="grep";
  else if(equal(verb,"wc"))replacement="wc";
  else if(equal(verb,"copy")||equal(verb,"cp"))replacement="cp";
  else if(equal(verb,"move")||equal(verb,"mv"))replacement="mv";
  else if(equal(verb,"write"))replacement="write";
  else if(equal(verb,"pwd"))replacement="pwd";
  else if(equal(verb,"echo"))replacement="echo";
  else if(equal(verb,"rm")||equal(verb,"rmdir"))replacement="rm";
  else if(equal(verb,"touch"))replacement="touch";
  else if(equal(verb,"del")||equal(verb,"erase")||equal(verb,"rm")||equal(verb,"rmdir")||equal(verb,"rd"))replacement="rm";
  else if(equal(verb,"touch"))replacement="touch";
  else if(equal(verb,"cls")||equal(verb,"clear"))replacement="clear";
  else if(equal(verb,"ver")||equal(verb,"version"))replacement="ver";
  else if(equal(verb,"true"))replacement="true";
  else if(equal(verb,"false"))replacement="false";
  else if(equal(verb,"set")||equal(verb,"export"))replacement="set";
  else if(equal(verb,"env"))replacement="env";
  else if(equal(verb,"unset"))replacement="unset";
  else if(equal(verb,"source")||equal(verb,"."))replacement="source";
 }else{
  if(equal(verb,"ls"))replacement="ls";
  else if(equal(verb,"cd"))replacement="cd";
  else if(equal(verb,"cat"))replacement="cat";
  else if(equal(verb,"mkdir"))replacement="mkdir";
  else if(equal(verb,"help"))replacement="help";
  else if(equal(verb,"ps"))replacement="ps";
  else if(equal(verb,"run"))replacement="run";
  else if(equal(verb,"grep"))replacement="grep";
  else if(equal(verb,"wc"))replacement="wc";
  else if(equal(verb,"cp"))replacement="cp";
  else if(equal(verb,"mv"))replacement="mv";
  else if(equal(verb,"write"))replacement="write";
  else if(equal(verb,"pwd"))replacement="pwd";
  else if(equal(verb,"echo"))replacement="echo";
  else if(equal(verb,"rm")||equal(verb,"rmdir"))replacement="rm";
  else if(equal(verb,"touch"))replacement="touch";
  else if(equal(verb,"clear"))replacement="clear";
  else if(equal(verb,"true"))replacement="true";
  else if(equal(verb,"false"))replacement="false";
  else if(equal(verb,"set")||equal(verb,"export"))replacement="set";
  else if(equal(verb,"env"))replacement="env";
  else if(equal(verb,"unset"))replacement="unset";
  else if(equal(verb,"source")||equal(verb,"."))replacement="source";
 }
 if(replacement==nullptr)return Error::UnknownCommand;
 uint32_t out=0U;for(uint32_t i=0U;replacement[i]!='\0';++i){if(out+1U>=capacity)return Error::OutputTooSmall;output[out++]=replacement[i];}
 if(quote!='\0'&&line[end]==quote)++end;
 while(line[end]==' '||line[end]=='\t')++end;
 if(line[end]!='\0'){if(out+1U>=capacity)return Error::OutputTooSmall;output[out++]=' ';while(line[end]!='\0'){if(out+1U>=capacity)return Error::OutputTooSmall;output[out++]=line[end++];}}
 output[out]='\0';return Error::None;
}
inline Error translate(const char* line,Mode mode,char* output,uint32_t capacity) noexcept {
 if(line==nullptr||output==nullptr||capacity<2U)return Error::InvalidInput;
 uint32_t length=0U;while(line[length]!='\0'){if(length>=127U)return Error::LineTooLong;++length;}
 uint32_t start=0U,out=0U;char quote='\0';bool has_command_list=false;
 for(uint32_t pos=0U;pos<=length;){
  const char current=pos<length?line[pos]:'\0';
  if(current=='\\'&&pos+1U<length){pos+=2U;continue;}
  if(quote!='\0'){
   if(current==quote)quote='\0';
   ++pos;continue;
  }
  if(current=='\''||current=='"'){quote=current;++pos;continue;}
  uint32_t delimiter=0U;
  if(current==';')delimiter=1U;
  else if(current=='&'&&pos+1U<length&&line[pos+1U]=='&')delimiter=2U;
  else if(current=='|'&&pos+1U<length&&line[pos+1U]=='|')delimiter=2U;
  else if(current=='\0')delimiter=1U;
  if(delimiter==0U){++pos;continue;}
  if(current!='\0')has_command_list=true;
  uint32_t first=start,last=pos;
  while(first<last&&(line[first]==' '||line[first]=='\t'))++first;
  while(last>first&&(line[last-1U]==' '||line[last-1U]=='\t'))--last;
  if(first<last){
   char segment[128U]{},translated[128U]{};
   const uint32_t bytes=last-first;
   for(uint32_t i=0U;i<bytes;++i)segment[i]=line[first+i];
   segment[bytes]='\0';
   const Error status=translate_single(segment,mode,translated,sizeof(translated));
   if(status!=Error::None){
    if(status!=Error::UnknownCommand||!has_command_list)return status;
    for(uint32_t i=0U;i<bytes;++i)translated[i]=segment[i];
    translated[bytes]='\0';
   }
   for(uint32_t i=0U;translated[i]!='\0';++i){
    if(out+1U>=capacity)return Error::OutputTooSmall;
    output[out++]=translated[i];
   }
  }
  if(current!='\0'){
   for(uint32_t i=last;i<pos;++i){
    if(out+1U>=capacity)return Error::OutputTooSmall;
    output[out++]=line[i];
   }
   for(uint32_t i=0U;i<delimiter;++i){
    if(out+1U>=capacity)return Error::OutputTooSmall;
    output[out++]=line[pos+i];
   }
   pos+=delimiter;start=pos;
   while(line[pos]==' '||line[pos]=='\t'){
    if(out+1U>=capacity)return Error::OutputTooSmall;
    output[out++]=line[pos++];start=pos;
   }
  }else{
   ++pos;
  }
 }
 if(quote!='\0')return Error::InvalidInput;
 output[out]='\0';return Error::None;
}
}
#endif
