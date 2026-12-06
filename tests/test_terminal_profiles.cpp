#include "sosos/terminal_profiles.hpp"
#include <assert.h>
#include <string.h>
int main(){
 using namespace sosos::terminal;
 Mode mode=Mode::Unix;
 assert(is_mode_command(" cmd ",&mode)&&mode==Mode::Command);
 assert(equal(mode_name(mode),"Command Shell (CSH)"));
 char output[128]{};
 assert(translate("dir /a",mode,output,sizeof(output))==Error::None);
 assert(strcmp(output,"ls /a")==0);
 assert(translate("TYPE \"hello world.txt\"",mode,output,sizeof(output))==Error::None);
 assert(strcmp(output,"cat \"hello world.txt\"")==0);
 assert(translate("md logs",mode,output,sizeof(output))==Error::None);
 assert(strcmp(output,"mkdir logs")==0);
 assert(translate("tasklist",mode,output,sizeof(output))==Error::None);
 assert(strcmp(output,"ps")==0);
 assert(translate("format c:",mode,output,sizeof(output))==Error::UnknownCommand);
 assert(is_mode_command("bash",&mode)&&mode==Mode::Unix);
 assert(translate("ls -la",mode,output,sizeof(output))==Error::None);
 assert(strcmp(output,"ls -la")==0);
 assert(translate("type file",mode,output,sizeof(output))==Error::UnknownCommand);
 assert(translate("cat \"a b.txt\"",mode,output,sizeof(output))==Error::None);
 assert(strcmp(output,"cat \"a b.txt\"")==0);
 assert(translate("mkdir /tmp/a",mode,output,5U)==Error::OutputTooSmall);
 assert(translate(nullptr,mode,output,sizeof(output))==Error::InvalidInput);
}
