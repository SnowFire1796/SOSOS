#include "sosos/vfs.hpp"
#include "sosos/ramfs_vfs.hpp"
#include <cassert>
#include <cstring>
struct Context { int value; };
static bool stat_fn(void*,const char* p,sosos::storage::FileInfo* f) noexcept {if(std::strcmp(p,"/x")!=0)return false;f->type=1U;f->size=7U;f->opaque=0U;return true;}
static bool read_fn(void*,const char*,uint32_t,void*,uint32_t,uint32_t*) noexcept{return true;}
int main(){Context c{};sosos::storage::Vfs v;const sosos::storage::FileSystemOps ops{stat_fn,read_fn,nullptr,nullptr,nullptr,nullptr};assert(v.mount("/",&c,ops));assert(v.mount("/dev",&c,ops));assert(v.mount_count()==2U);sosos::storage::FileInfo f{};assert(v.stat("/x",&f)&&f.size==7U);assert(v.stat("/dev/x",&f));assert(v.unmount("/dev"));assert(!v.stat("/dev/x",&f));sosos::storage::RamFs<8U,64U,31U> ram; sosos::storage::Vfs mounted;auto ram_ops=sosos::storage::ramfs_operations<8U,64U,31U>();assert(mounted.mount("/ram",&ram,ram_ops));assert(mounted.create("/ram/etc",0U));assert(mounted.create("/ram/etc/boot.cfg",1U));const char cfg[]="mode=test";assert(mounted.write("/ram/etc/boot.cfg",0U,cfg,sizeof(cfg)));char data[32]{};uint32_t count=0U;assert(mounted.read("/ram/etc/boot.cfg",0U,data,sizeof(data),&count));assert(count==sizeof(cfg)&&std::memcmp(data,cfg,count)==0);assert(mounted.stat("/ram/etc/boot.cfg",&f)&&f.size==sizeof(cfg));assert(mounted.remove("/ram/etc/boot.cfg"));assert(mounted.remove("/ram/etc"));return 0;}
