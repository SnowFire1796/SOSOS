#include "sosos/shell_runtime.hpp"
#include <cassert>
#include <cstring>
struct State { char last_path[128];char last_text[64];char printed[128];uint32_t calls; };
static bool remove_fn(void* c,const char* p) noexcept{auto& s=*static_cast<State*>(c);std::strcpy(s.last_path,p);++s.calls;return true;}
static bool create_fn(void* c,const char* p) noexcept{auto& s=*static_cast<State*>(c);std::strcpy(s.last_path,p);++s.calls;return true;}
static bool dir(void*,const char* p) noexcept{return std::strcmp(p,"/home")==0;}
static bool list(void* c,const char* p) noexcept{auto& s=*static_cast<State*>(c);std::strcpy(s.last_path,p);++s.calls;return true;}
static bool cat(void* c,const char* p) noexcept{return list(c,p);}
static bool mkdir_fn(void* c,const char* p) noexcept{return list(c,p);}
static bool write_fn(void* c,const char* p,const char* t) noexcept{auto& s=*static_cast<State*>(c);std::strcpy(s.last_path,p);std::strcpy(s.last_text,t);++s.calls;return true;}
static bool run_fn(void* c,const char* p) noexcept{return list(c,p);}
static bool ps(void* c) noexcept{++static_cast<State*>(c)->calls;return true;}
static bool print(void* c,const char* t) noexcept{auto& s=*static_cast<State*>(c);std::strcpy(s.printed,t);++s.calls;return true;}
int main(){State state{};sosos::shell::Session session{};std::strcpy(session.cwd,"/");const sosos::shell::Operations ops{&state,dir,list,cat,mkdir_fn,write_fn,run_fn,ps,print,remove_fn,create_fn};assert(sosos::shell::execute("cd /home",&session,ops)==sosos::shell::Error::None);assert(std::strcmp(session.cwd,"/home")==0);assert(sosos::shell::execute("pwd",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"/home")==0);assert(sosos::shell::execute("echo hello world",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"hello world")==0);assert(sosos::shell::execute("ls ../",&session,ops)==sosos::shell::Error::None);assert(std::strcmp(state.last_path,"/")==0);assert(sosos::shell::execute("write note.txt 'hello world'",&session,ops)==sosos::shell::Error::None);assert(std::strcmp(state.last_path,"/home/note.txt")==0);assert(std::strcmp(state.last_text,"hello world")==0);assert(sosos::shell::execute("ps",&session,ops)==sosos::shell::Error::None);assert(sosos::shell::execute("rm old.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.last_path,"/home/old.txt")==0);assert(sosos::shell::execute("touch new.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.last_path,"/home/new.txt")==0);assert(sosos::shell::execute("help",&session,ops)==sosos::shell::Error::None);assert(sosos::shell::execute("unknown",&session,ops)==sosos::shell::Error::UnknownCommand);return 0;}
