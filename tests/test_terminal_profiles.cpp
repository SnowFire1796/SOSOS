#include "sosos/terminal_profiles.hpp"
#include <assert.h>
#include <string.h>
int main(){
 using namespace sosos::terminal;Mode mode=Mode::Unix;char output[128]{};
 assert(is_mode_command(" cmd ",&mode)&&mode==Mode::Command);
 assert(equal(mode_name(mode),"Command Shell (CSH)"));
 assert(translate("dir /a",mode,output,sizeof(output))==Error::None&&strcmp(output,"ls /a")==0);
 assert(translate("TYPE \"hello world.txt\"",mode,output,sizeof(output))==Error::None&&strcmp(output,"cat \"hello world.txt\"")==0);
 assert(translate("md logs",mode,output,sizeof(output))==Error::None&&strcmp(output,"mkdir logs")==0);
 assert(translate("tasklist",mode,output,sizeof(output))==Error::None&&strcmp(output,"ps")==0);
 assert(translate("format c:",mode,output,sizeof(output))==Error::UnknownCommand);
 assert(translate("echo hello world",mode,output,sizeof(output))==Error::None&&strcmp(output,"echo hello world")==0);
 assert(translate("pwd",mode,output,sizeof(output))==Error::None&&strcmp(output,"pwd")==0);
 assert(is_mode_command("bash",&mode)&&mode==Mode::Unix);
 assert(translate("ls -la",mode,output,sizeof(output))==Error::None&&strcmp(output,"ls -la")==0);
 assert(translate("type file",mode,output,sizeof(output))==Error::UnknownCommand);
 assert(translate("cat \"a b.txt\"",mode,output,sizeof(output))==Error::None&&strcmp(output,"cat \"a b.txt\"")==0);
 assert(translate("mkdir /tmp/a",mode,output,5U)==Error::OutputTooSmall);
 assert(translate(nullptr,mode,output,sizeof(output))==Error::InvalidInput);
}
