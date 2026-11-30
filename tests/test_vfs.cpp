#include "sosos/vfs.hpp"
#include <cassert>
#include <cstring>
struct Context { int value; };
static bool stat_fn(void*,const char* p,sosos::storage::FileInfo* f) noexcept {if(std::strcmp(p,"/x")!=0)return false;f->type=1U;f->size=7U;f->opaque=0U;return true;}
static bool read_fn(void*,const char*,uint32_t,void*,uint32_t,uint32_t*) noexcept{return true;}
int main(){Context c{};sosos::storage::Vfs v;const sosos::storage::FileSystemOps ops{stat_fn,read_fn,nullptr,nullptr,nullptr,nullptr};assert(v.mount("/",&c,ops));assert(v.mount("/dev",&c,ops));assert(v.mount_count()==2U);sosos::storage::FileInfo f{};assert(v.stat("/x",&f)&&f.size==7U);assert(v.stat("/dev/x",&f));assert(v.unmount("/dev"));assert(!v.stat("/dev/x",&f));return 0;}
