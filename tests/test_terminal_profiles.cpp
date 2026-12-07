#include "sosos/terminal_profiles.hpp"
#include <assert.h>
#include <string.h>
int main(){
 using namespace sosos::terminal;Mode mode=Mode::Unix;char output[128]{};char prompt_buffer[160]{};
 assert(is_mode_command(" cmd ",&mode)&&mode==Mode::Command);
 assert(equal(mode_name(mode),"Command Shell (CSH)"));
 assert(format_prompt(mode,"/home/user",prompt_buffer,sizeof(prompt_buffer))==Error::None&&strcmp(prompt_buffer,"C:\\SOSOS\\home\\user> ")==0);
 assert(format_prompt(mode,"/",prompt_buffer,sizeof(prompt_buffer))==Error::None&&strcmp(prompt_buffer,"C:\\SOSOS\\> ")==0);
 assert(translate("dir /a",mode,output,sizeof(output))==Error::None&&strcmp(output,"ls /a")==0);
 assert(translate("TYPE \"hello world.txt\"",mode,output,sizeof(output))==Error::None&&strcmp(output,"cat \"hello world.txt\"")==0);
 assert(translate("md logs",mode,output,sizeof(output))==Error::None&&strcmp(output,"mkdir logs")==0);
 assert(translate("tasklist",mode,output,sizeof(output))==Error::None&&strcmp(output,"ps")==0);
 assert(translate("format c:",mode,output,sizeof(output))==Error::UnknownCommand);
 assert(translate("echo hello world",mode,output,sizeof(output))==Error::None&&strcmp(output,"echo hello world")==0);
 assert(translate("findstr hello file.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"findstr hello file.txt")==0);
 assert(translate("wc file.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"wc file.txt")==0);
 assert(translate("copy source.txt target.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"cp source.txt target.txt")==0);
 assert(translate("move source.txt target.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"mv source.txt target.txt")==0);
 assert(translate("pwd",mode,output,sizeof(output))==Error::None&&strcmp(output,"pwd")==0);
 assert(translate("del old.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"rm old.txt")==0);
 assert(translate("rd empty",mode,output,sizeof(output))==Error::None&&strcmp(output,"rm empty")==0);
 assert(translate("touch new.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"touch new.txt")==0);
 assert(translate("cls",mode,output,sizeof(output))==Error::None&&strcmp(output,"clear")==0);
 assert(translate("ver",mode,output,sizeof(output))==Error::None&&strcmp(output,"ver")==0);
 assert(translate("false",mode,output,sizeof(output))==Error::None&&strcmp(output,"false")==0);
 assert(translate("set NAME=world",mode,output,sizeof(output))==Error::None&&strcmp(output,"set NAME=world")==0);
 assert(translate("export NAME=world",mode,output,sizeof(output))==Error::None&&strcmp(output,"set NAME=world")==0);
 assert(translate("env",mode,output,sizeof(output))==Error::None&&strcmp(output,"env")==0);
 assert(translate("unset NAME",mode,output,sizeof(output))==Error::None&&strcmp(output,"unset NAME")==0);
 assert(translate("source init.sh",mode,output,sizeof(output))==Error::None&&strcmp(output,"source init.sh")==0);
 assert(translate("dir; echo done",mode,output,sizeof(output))==Error::None&&strcmp(output,"ls; echo done")==0);
 assert(is_mode_command("bash",&mode)&&mode==Mode::Unix);
 assert(format_prompt(mode,"/home/user",prompt_buffer,sizeof(prompt_buffer))==Error::None&&strcmp(prompt_buffer,"SOSOS:/home/user $ ")==0);
 assert(format_prompt(mode,"/",prompt_buffer,sizeof(prompt_buffer))==Error::None&&strcmp(prompt_buffer,"SOSOS:/ $ ")==0);
 assert(translate("ls -la",mode,output,sizeof(output))==Error::None&&strcmp(output,"ls -la")==0);
 assert(translate("rm old.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"rm old.txt")==0);
 assert(translate("grep hello file.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"grep hello file.txt")==0);
 assert(translate("wc file.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"wc file.txt")==0);
 assert(translate("cp source.txt target.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"cp source.txt target.txt")==0);
 assert(translate("mv source.txt target.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"mv source.txt target.txt")==0);
 assert(translate("touch new.txt",mode,output,sizeof(output))==Error::None&&strcmp(output,"touch new.txt")==0);
 assert(translate("clear",mode,output,sizeof(output))==Error::None&&strcmp(output,"clear")==0);
 assert(translate("true",mode,output,sizeof(output))==Error::None&&strcmp(output,"true")==0);
 assert(translate("set NAME=world",mode,output,sizeof(output))==Error::None&&strcmp(output,"set NAME=world")==0);
 assert(translate("export NAME=world",mode,output,sizeof(output))==Error::None&&strcmp(output,"set NAME=world")==0);
 assert(translate("env",mode,output,sizeof(output))==Error::None&&strcmp(output,"env")==0);
 assert(translate("unset NAME",mode,output,sizeof(output))==Error::None&&strcmp(output,"unset NAME")==0);
 assert(translate(". init.sh",mode,output,sizeof(output))==Error::None&&strcmp(output,"source init.sh")==0);
 assert(translate("unknown || echo fallback",mode,output,sizeof(output))==Error::None&&strcmp(output,"unknown || echo fallback")==0);
 assert(translate("type file",mode,output,sizeof(output))==Error::UnknownCommand);
 assert(translate("cat \"a b.txt\"",mode,output,sizeof(output))==Error::None&&strcmp(output,"cat \"a b.txt\"")==0);
 assert(translate("mkdir /tmp/a",mode,output,5U)==Error::OutputTooSmall);
 assert(translate(nullptr,mode,output,sizeof(output))==Error::InvalidInput);
}
