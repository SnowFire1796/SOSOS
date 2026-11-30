#ifndef SOSOS_VFS_HPP
#define SOSOS_VFS_HPP
#include <stdint.h>
namespace sosos::storage {
inline constexpr uint32_t kVfsMountCapacity=8U,kVfsPathBytes=128U;
struct FileInfo { uint32_t type;uint32_t size;uint64_t opaque; };
struct FileSystemOps {
 bool(*stat)(void*,const char*,FileInfo*) noexcept;
 bool(*read)(void*,const char*,uint32_t,void*,uint32_t,uint32_t*) noexcept;
 bool(*write)(void*,const char*,uint32_t,const void*,uint32_t) noexcept;
 bool(*list)(void*,const char*,uint32_t,char*,uint32_t,FileInfo*) noexcept;
 bool(*create)(void*,const char*,uint32_t) noexcept;
 bool(*remove)(void*,const char*) noexcept;
};
struct Mount { bool used;uint16_t generation;char prefix[kVfsPathBytes];void* context;FileSystemOps ops; };
class Vfs {
public:
 Vfs() noexcept { for(auto& m:mounts_){m.used=false;m.generation=1U;m.prefix[0]='\0';m.context=nullptr;m.ops={};} }
 bool mount(const char* prefix,void* context,const FileSystemOps& ops) noexcept {
  if(prefix==nullptr||prefix[0]!='/'||context==nullptr||ops.stat==nullptr||ops.read==nullptr)return false;
  uint32_t n=0U;while(prefix[n]!='\0'){if(n>=kVfsPathBytes-1U)return false;++n;}
  if(n>1U&&prefix[n-1U]=='/')return false;
  for(const auto& m:mounts_)if(m.used&&equal(m.prefix,prefix))return false;
  for(auto& m:mounts_)if(!m.used){m.used=true;m.context=context;m.ops=ops;for(uint32_t i=0;i<=n;++i)m.prefix[i]=prefix[i];return true;}return false;
 }
 bool unmount(const char* prefix) noexcept {if(prefix==nullptr)return false;for(auto& m:mounts_)if(m.used&&equal(m.prefix,prefix)){m.used=false;m.context=nullptr;m.ops={};m.prefix[0]='\0';++m.generation;if(m.generation==0U)m.generation=1U;return true;}return false;}
 bool stat(const char* path,FileInfo* out) const noexcept {const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.stat(m->context,rel,out);}
 bool read(const char* path,uint32_t off,void* out,uint32_t cap,uint32_t* n) const noexcept {const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.read(m->context,rel,off,out,cap,n);}
 bool write(const char* path,uint32_t off,const void* data,uint32_t n) const noexcept {const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.write!=nullptr&&m->ops.write(m->context,rel,off,data,n);}
 bool list(const char* path,uint32_t index,char* name,uint32_t cap,FileInfo* info) const noexcept {const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.list!=nullptr&&m->ops.list(m->context,rel,index,name,cap,info);}
 bool create(const char* path,uint32_t type) const noexcept {const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.create!=nullptr&&m->ops.create(m->context,rel,type);}
 bool remove(const char* path) const noexcept {const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.remove!=nullptr&&m->ops.remove(m->context,rel);}
 uint32_t mount_count() const noexcept {uint32_t n=0U;for(const auto& m:mounts_)if(m.used)++n;return n;}
private:
 Mount mounts_[kVfsMountCapacity]{};
 static bool equal(const char* a,const char* b) noexcept {uint32_t i=0;while(a[i]!='\0'&&b[i]!='\0'){if(a[i]!=b[i])return false;++i;}return a[i]==b[i];}
 static bool prefix_match(const char* prefix,const char* path) noexcept {uint32_t i=0;while(prefix[i]!='\0'){if(path[i]!=prefix[i])return false;++i;}return i==1U||path[i]=='\0'||path[i]=='/';}
 static bool relative(const Mount& m,const char* path,const char** out) noexcept {if(path==nullptr||out==nullptr||path[0]!='/')return false;uint32_t n=0;while(m.prefix[n]!='\0')++n;if(!prefix_match(m.prefix,path))return false;*out=(n==1U&&m.prefix[0]=='/')?path:path+n;if(**out=='\0')*out="/";return true;}
 const Mount* resolve(const char* path) const noexcept {if(path==nullptr||path[0]!='/')return nullptr;const Mount* best=nullptr;uint32_t best_len=0U;for(const auto& m:mounts_)if(m.used&&prefix_match(m.prefix,path)){uint32_t n=0;while(m.prefix[n]!='\0')++n;if(n>best_len){best=&m;best_len=n;}}return best;}
};
}
#endif
