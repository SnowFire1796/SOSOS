#include "sosos/shell.hpp"
#include <cassert>
#include <cstring>
int main(){
 sosos::shell::Command c{};
 using sosos::shell::Error;
 assert(sosos::shell::parse("  ls -la /home  ",&c)==Error::None);
 assert(c.argc==3U&&std::strcmp(c.argv[0],"ls")==0);
 assert(sosos::shell::parse("cat \"a b\"",&c)==Error::None);
 assert(std::strcmp(c.argv[1],"a b")==0);
 assert(sosos::shell::parse("write note.txt 'two words'",&c)==Error::None);
 assert(c.argc==3U&&std::strcmp(c.argv[2],"two words")==0);
 assert(sosos::shell::parse("echo pre\" middle\"post",&c)==Error::None);
 assert(std::strcmp(c.argv[1],"pre middlepost")==0);
 assert(sosos::shell::parse("echo \"\" ''",&c)==Error::None);
 assert(c.argc==3U&&c.argv[1][0]=='\\0'&&c.argv[2][0]=='\\0');
 assert(sosos::shell::parse("echo escaped\\ space",&c)==Error::None);
 assert(std::strcmp(c.argv[1],"escaped space")==0);
 assert(sosos::shell::parse("echo \"a\\\"b\"",&c)==Error::None);
 assert(std::strcmp(c.argv[1],"a\"b")==0);
 assert(sosos::shell::parse("unterminated '",&c)==Error::UnterminatedQuote);
 assert(sosos::shell::parse(nullptr,&c)==Error::Empty);
 return 0;
}
