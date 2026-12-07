#ifndef SOSOS_USER_SHELL_HPP
#define SOSOS_USER_SHELL_HPP
#include <stdint.h>
namespace sosos::shell {
inline constexpr uint32_t kMaxLine=128U,kMaxArguments=8U,kMaxArgument=48U;
enum class Error:uint8_t { None,Empty,LineTooLong,TooManyArguments,ArgumentTooLong,UnterminatedQuote,InvalidPath,NotFound,UnknownCommand };
struct Command { uint32_t argc;char argv[kMaxArguments][kMaxArgument+1U]; };
inline Error parse(const char* line,Command* out) noexcept {
 if(line==nullptr||out==nullptr)return Error::Empty;
 uint32_t length=0U;
 while(line[length]!='\\0'&&length<=kMaxLine)++length;
 if(length>kMaxLine)return Error::LineTooLong;
 out->argc=0U;
 uint32_t pos=0U;
 while(line[pos]==' '||line[pos]=='\\t')++pos;
 while(line[pos]!='\\0'&&line[pos]!='\\n'&&line[pos]!='\\r'){
  if(out->argc==kMaxArguments)return Error::TooManyArguments;
  uint32_t n=0U;
  char quote='\\0';
  bool token_started=false;
  while(line[pos]!='\\0'&&line[pos]!='\\n'&&line[pos]!='\\r'){
   const char c=line[pos];
   if(quote!='\\0'){
    if(c==quote){quote='\\0';token_started=true;++pos;continue;}
    if(c=='\\\\'&&quote=='"'&&line[pos+1U]!='\\0'&&line[pos+1U]!='\\n'&&line[pos+1U]!='\\r')++pos;
   }else{
    if(c==' '||c=='\\t')break;
    if(c=='\\''||c=='"'){quote=c;token_started=true;++pos;continue;}
    if(c=='\\\\'&&line[pos+1U]!='\\0'&&line[pos+1U]!='\\n'&&line[pos+1U]!='\\r')++pos;
   }
   if(n==kMaxArgument)return Error::ArgumentTooLong;
   out->argv[out->argc][n++]=line[pos++];
   token_started=true;
  }
  if(quote!='\\0')return Error::UnterminatedQuote;
  if(!token_started)return Error::Empty;
  out->argv[out->argc][n]='\\0';
  ++out->argc;
  while(line[pos]==' '||line[pos]=='\\t')++pos;
 }
 return out->argc==0U?Error::Empty:Error::None;
}
inline Error normalize_path(const char* input,const char* cwd,char* output,uint32_t capacity) noexcept {
 if(input==nullptr||cwd==nullptr||output==nullptr||capacity<2U)return Error::InvalidPath;
 char temp[256];uint32_t n=0U;
 const char* base=input[0]=='/'?input:cwd;
 for(uint32_t i=0;base[i]!='\0';++i){if(n>=254U)return Error::InvalidPath;temp[n++]=base[i];}
 if(input[0]!='/'){if(n==0U||temp[n-1U]!='/')temp[n++]='/';for(uint32_t i=0;input[i]!='\0';++i){if(n>=254U)return Error::InvalidPath;temp[n++]=input[i];}}
 temp[n]='\0';uint32_t starts[64],count=0U,outn=1U;output[0]='/';
 for(uint32_t i=0;i<n;){while(temp[i]=='/')++i;if(temp[i]=='\0')break;const uint32_t start=i;while(temp[i]!='\0'&&temp[i]!='/')++i;const uint32_t len=i-start;
  if(len==1U&&temp[start]=='.')continue;
  if(len==2U&&temp[start]=='.'&&temp[start+1U]=='.'){if(count>0U)outn=starts[--count];continue;}
  if(count==64U||outn+len+1U>=capacity)return Error::InvalidPath;
  if(outn>1U)output[outn++]='/';starts[count++]=outn>1U?outn-1U:1U;
  for(uint32_t j=0;j<len;++j)output[outn++]=temp[start+j];
 }
 output[outn]='\0';return Error::None;
}
}
#endif
