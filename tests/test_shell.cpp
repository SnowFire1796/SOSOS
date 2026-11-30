#include "sosos/shell.hpp"
#include <cassert>
#include <cstring>
int main(){sosos::shell::Command c{};assert(sosos::shell::parse("  ls -la /home  ",&c)==sosos::shell::Error::None);assert(c.argc==3U);assert(std::strcmp(c.argv[0],"ls")==0);assert(sosos::shell::parse("cat \"a b\"",&c)==sosos::shell::Error::None);assert(std::strcmp(c.argv[1],"a b")==0);assert(sosos::shell::parse("unterminated '",&c)==sosos::shell::Error::Empty);return 0;}
