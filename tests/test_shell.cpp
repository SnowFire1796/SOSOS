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
 assert(c.argc==3U&&c.argv[1][0]=='\0'&&c.argv[2][0]=='\0');
 assert(sosos::shell::parse("echo escaped\\ space",&c)==Error::None);
 assert(std::strcmp(c.argv[1],"escaped space")==0);
 assert(sosos::shell::parse("echo \"a\\\"b\"",&c)==Error::None);
 assert(std::strcmp(c.argv[1],"a\"b")==0);
 assert(sosos::shell::parse("unterminated '",&c)==Error::UnterminatedQuote);
 assert(sosos::shell::parse(nullptr,&c)==Error::Empty);
 sosos::shell::Program program{};
 assert(sosos::shell::parse_program("echo one; echo two",&program)==Error::None);
 assert(program.count==2U&&program.commands[0].connector==sosos::shell::Connector::Always&&
        program.commands[1].connector==sosos::shell::Connector::Always);
 assert(sosos::shell::parse_program("false && echo no || echo yes",&program)==Error::None);
 assert(program.count==3U&&program.commands[1].connector==sosos::shell::Connector::OnSuccess&&
        program.commands[2].connector==sosos::shell::Connector::OnFailure);
 assert(sosos::shell::parse_program("echo 'a;b'",&program)==Error::None&&program.count==1U);
 assert(sosos::shell::parse_program("echo a\\;b",&program)==Error::None&&program.count==1U);
 assert(sosos::shell::parse_program("echo a | cat",&program)==Error::None&&program.count==1U);
 assert(sosos::shell::parse_program("echo a > file",&program)==Error::None&&program.count==1U);
 assert(sosos::shell::parse_program("cat < file | wc",&program)==Error::None&&program.count==1U);
 assert(sosos::shell::parse_program("echo a >> file",&program)==Error::None&&program.count==1U);
 assert(sosos::shell::parse_program("echo a &&",&program)==Error::Empty);
 return 0;
}
