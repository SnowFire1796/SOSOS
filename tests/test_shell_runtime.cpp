#include "sosos/shell_runtime.hpp"
#include <cassert>
#include <cstring>
struct State { char last_path[128];char second_path[128];char last_text[64];char printed[128];uint32_t calls; };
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
static bool copy_fn(void* context,const char* source,const char* destination) noexcept {
 auto& s=*static_cast<State*>(context);std::strcpy(s.last_path,source);
 std::strcpy(s.second_path,destination);++s.calls;return true;
}
static bool read_text_fn(void* context,const char* path,char* output,
                           uint32_t capacity,uint32_t* length) noexcept {
 auto& s=*static_cast<State*>(context);std::strcpy(s.last_path,path);
 const char sample[]="alpha\\nBeta\\nalpha beta\\n";
 const uint32_t bytes=static_cast<uint32_t>(sizeof(sample)-1U);
 if(output==nullptr||length==nullptr||bytes>=capacity)return false;
 std::memcpy(output,sample,bytes+1U);*length=bytes;return true;
}
static bool move_fn(void* context,const char* source,const char* destination) noexcept {
 return copy_fn(context,source,destination);
}
static bool source_fn(void* context,const char* path,sosos::shell::Session* session,
                       const sosos::shell::Operations* operations) noexcept {
 auto& state=*static_cast<State*>(context);std::strcpy(state.last_path,path);
 return sosos::shell::execute_program("echo sourced",session,*operations)==sosos::shell::Error::None;
}
int main(){State state{};sosos::shell::Session session{};std::strcpy(session.cwd,"/");const sosos::shell::Operations ops{&state,dir,list,cat,mkdir_fn,write_fn,run_fn,ps,print,remove_fn,create_fn,source_fn,copy_fn,move_fn,read_text_fn};assert(sosos::shell::execute("cd /home",&session,ops)==sosos::shell::Error::None);assert(std::strcmp(session.cwd,"/home")==0);assert(sosos::shell::execute("pwd",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"/home")==0);assert(sosos::shell::execute("echo hello world",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"hello world")==0);assert(sosos::shell::execute("ls ../",&session,ops)==sosos::shell::Error::None);assert(std::strcmp(state.last_path,"/")==0);assert(sosos::shell::execute("write note.txt 'hello world'",&session,ops)==sosos::shell::Error::None);assert(std::strcmp(state.last_path,"/home/note.txt")==0);assert(std::strcmp(state.last_text,"hello world")==0);assert(sosos::shell::execute("ps",&session,ops)==sosos::shell::Error::None);assert(sosos::shell::execute("rm old.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.last_path,"/home/old.txt")==0);assert(sosos::shell::execute("touch new.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.last_path,"/home/new.txt")==0);assert(sosos::shell::execute("cp note.txt copy.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.last_path,"/home/note.txt")==0&&std::strcmp(state.second_path,"/home/copy.txt")==0);assert(sosos::shell::execute("copy copy.txt duplicate.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.last_path,"/home/copy.txt")==0&&std::strcmp(state.second_path,"/home/duplicate.txt")==0);assert(sosos::shell::execute("mv duplicate.txt moved.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.last_path,"/home/duplicate.txt")==0&&std::strcmp(state.second_path,"/home/moved.txt")==0);assert(sosos::shell::execute("grep beta sample.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.last_path,"/home/sample.txt")==0&&std::strcmp(state.printed,"alpha beta")==0);assert(sosos::shell::execute("findstr BETA sample.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"alpha beta")==0);assert(sosos::shell::execute("wc sample.txt",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"3 4 22")==0);assert(sosos::shell::execute("help",&session,ops)==sosos::shell::Error::None);assert(sosos::shell::execute("unknown",&session,ops)==sosos::shell::Error::UnknownCommand);assert(sosos::shell::execute("true",&session,ops)==sosos::shell::Error::None);assert(sosos::shell::execute("false",&session,ops)==sosos::shell::Error::NotFound);assert(sosos::shell::execute_program("echo first; echo second",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"second")==0);const uint32_t after_list=state.calls;assert(sosos::shell::execute_program("unknown && echo skipped",&session,ops)==sosos::shell::Error::UnknownCommand&&state.calls==after_list);assert(sosos::shell::execute_program("unknown || echo recovered",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"recovered")==0);assert(sosos::shell::execute_program("echo escaped\\;semi",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"escaped;semi")==0);assert(sosos::shell::execute("set NAME=world",&session,ops)==sosos::shell::Error::None);assert(sosos::shell::execute("echo hello $NAME",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"hello world")==0);assert(sosos::shell::execute("echo ${NAME}",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"world")==0);assert(sosos::shell::execute("echo %NAME%",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"world")==0);assert(sosos::shell::execute("echo '$NAME'",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"$NAME")==0);assert(sosos::shell::execute("unset NAME",&session,ops)==sosos::shell::Error::None);assert(sosos::shell::execute("echo $NAME",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.printed,"")==0);assert(sosos::shell::execute("source script.sh",&session,ops)==sosos::shell::Error::None&&std::strcmp(state.last_path,"/home/script.sh")==0&&std::strcmp(state.printed,"sourced")==0);return 0;}
